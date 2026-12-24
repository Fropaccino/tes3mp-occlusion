#include "occlusionculling.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include <osg/BoundingBox>
#include <osg/BoundingSphere>
#include <osg/Camera>
#include <osg/Geometry>
#include <osg/Group>
#include <osg/NodeVisitor>
#include <osg/Transform>
#include <osgUtil/CullVisitor>

#include <components/debug/debuglog.hpp>
#include <components/misc/constants.hpp>
#include <components/sceneutil/occlusionculling.hpp>
#include <components/terrain/terrainoccluder.hpp>

namespace
{
    class CollectMeshVisitor : public osg::NodeVisitor
    {
    public:
        CollectMeshVisitor()
            : osg::NodeVisitor(TRAVERSE_ACTIVE_CHILDREN)
        {
        }

        void apply(osg::Transform& transform) override
        {
            osg::Matrix matrix;
            if (!mMatrixStack.empty())
                matrix = mMatrixStack.back();
            transform.computeLocalToWorldMatrix(matrix, this);
            mMatrixStack.push_back(matrix);
            traverse(transform);
            mMatrixStack.pop_back();
        }

        void apply(osg::Drawable& drawable) override
        {
            osg::Matrix matrix;
            if (!mMatrixStack.empty())
                matrix = mMatrixStack.back();

            const auto* geom = drawable.asGeometry();
            const auto* verts = geom ? dynamic_cast<const osg::Vec3Array*>(geom->getVertexArray()) : nullptr;
            if (!verts)
            {
                // Particles, animated geometry: the extent changes from frame to frame
                mHasUnknownExtent = true;
                return;
            }

            // Counts for the bounds even if it's no use as an occluder
            for (const auto& v : *verts)
                mBounds.expandBy(v * matrix);

            // Skip see-through drawables (tree leaves, glass, banners): they would hide what's behind them.
            // NIF loader applies the alpha state to the parent Group, not the Geometry itself,
            // so check both the drawable and its immediate parent.
            if (verts->empty() || isTransparent(drawable))
                return;

            unsigned int baseVertex = static_cast<unsigned int>(mVertices.size());
            for (const auto& v : *verts)
                mVertices.push_back(v * matrix);

            for (unsigned int p = 0; p < geom->getNumPrimitiveSets(); ++p)
                collectTriangles(geom->getPrimitiveSet(p), baseVertex);
        }

        std::vector<osg::Vec3f> mVertices;
        std::vector<unsigned int> mIndices;
        osg::BoundingBox mBounds; // of everything, including what isn't collected
        bool mHasUnknownExtent = false;

    private:
        static bool isTransparent(const osg::StateSet* ss)
        {
            return ss
                && (ss->getAttribute(osg::StateAttribute::ALPHAFUNC) || ss->getAttribute(osg::StateAttribute::BLENDFUNC));
        }

        static bool isTransparent(const osg::Node& node)
        {
            if (isTransparent(node.getStateSet()))
                return true;
            for (const auto* parent : node.getParents())
                if (isTransparent(parent->getStateSet()))
                    return true;
            return false;
        }

        void collectTriangles(const osg::PrimitiveSet* pset, unsigned int baseVertex)
        {
            unsigned int count = pset->getNumIndices();
            switch (pset->getMode())
            {
                case GL_TRIANGLES:
                    for (unsigned int i = 0; i + 2 < count; i += 3)
                    {
                        mIndices.push_back(baseVertex + pset->index(i));
                        mIndices.push_back(baseVertex + pset->index(i + 1));
                        mIndices.push_back(baseVertex + pset->index(i + 2));
                    }
                    break;
                case GL_TRIANGLE_STRIP:
                    for (unsigned int i = 0; i + 2 < count; ++i)
                    {
                        if (i % 2 == 0)
                        {
                            mIndices.push_back(baseVertex + pset->index(i));
                            mIndices.push_back(baseVertex + pset->index(i + 1));
                            mIndices.push_back(baseVertex + pset->index(i + 2));
                        }
                        else
                        {
                            mIndices.push_back(baseVertex + pset->index(i + 1));
                            mIndices.push_back(baseVertex + pset->index(i));
                            mIndices.push_back(baseVertex + pset->index(i + 2));
                        }
                    }
                    break;
                case GL_TRIANGLE_FAN:
                    for (unsigned int i = 1; i + 1 < count; ++i)
                    {
                        mIndices.push_back(baseVertex + pset->index(0));
                        mIndices.push_back(baseVertex + pset->index(i));
                        mIndices.push_back(baseVertex + pset->index(i + 1));
                    }
                    break;
                default:
                    break;
            }
        }

        std::vector<osg::Matrix> mMatrixStack;
    };
}

namespace MWRender
{
    OccluderMesh buildOccluderMesh(osg::Node* node, float minTriangleArea, unsigned int maxTriangles)
    {
        OccluderMesh mesh;

        CollectMeshVisitor cmv;
        node->accept(cmv);

        if (!cmv.mHasUnknownExtent)
            mesh.aabb = cmv.mBounds;

        struct Triangle
        {
            float area;
            std::size_t firstIndex;
        };
        std::vector<Triangle> triangles;
        for (std::size_t i = 0; i + 2 < cmv.mIndices.size(); i += 3)
        {
            const osg::Vec3f& a = cmv.mVertices[cmv.mIndices[i]];
            const osg::Vec3f& b = cmv.mVertices[cmv.mIndices[i + 1]];
            const osg::Vec3f& c = cmv.mVertices[cmv.mIndices[i + 2]];
            const float area = ((b - a) ^ (c - a)).length() / 2;
            if (std::isfinite(area) && area > 0 && area >= minTriangleArea)
                triangles.push_back({ area, i });
        }

        if (triangles.size() > maxTriangles)
        {
            std::nth_element(triangles.begin(), triangles.begin() + maxTriangles, triangles.end(),
                [](const Triangle& l, const Triangle& r) { return l.area > r.area; });
            triangles.resize(maxTriangles);
        }

        // Only the vertices that are left in use, each position once
        std::map<osg::Vec3f, unsigned int> vertexIndices;
        mesh.indices.reserve(triangles.size() * 3);
        for (const Triangle& triangle : triangles)
        {
            for (std::size_t i = triangle.firstIndex; i < triangle.firstIndex + 3; ++i)
            {
                const osg::Vec3f& vertex = cmv.mVertices[cmv.mIndices[i]];
                const auto inserted
                    = vertexIndices.emplace(vertex, static_cast<unsigned int>(mesh.vertices.size()));
                if (inserted.second)
                    mesh.vertices.push_back(vertex);
                mesh.indices.push_back(inserted.first->second);
            }
        }

        return mesh;
    }

    SceneOcclusionCallback::SceneOcclusionCallback(SceneUtil::OcclusionCuller* culler,
        Terrain::TerrainOccluder* occluder, int radiusCells, bool enableTerrainOccluder, bool enableDebugOverlay,
        bool enableDebugMessages, bool enableInteriors)
        : mCuller(culler)
        , mTerrainOccluder(occluder)
        , mRadiusCells(radiusCells)
        , mEnableTerrainOccluder(enableTerrainOccluder)
        , mEnableDebugOverlay(enableDebugOverlay)
        , mEnableDebugMessages(enableDebugMessages)
        , mEnableInteriors(enableInteriors)
    {
    }

    void SceneOcclusionCallback::setCellType(bool isInterior, bool isQuasiExterior)
    {
        mIsInterior = isInterior;
        mIsQuasiExterior = isQuasiExterior;
    }

    void SceneOcclusionCallback::setupDebugOverlay()
    {
        unsigned int w, h;
        mCuller->getResolution(w, h);
        if (w == 0 || h == 0)
            return;

        mDepthPixels.resize(w * h);

        // Create image to hold depth data (luminance float -> converted to RGBA)
        mDebugImage = new osg::Image;
        mDebugImage->allocateImage(w, h, 1, GL_LUMINANCE, GL_FLOAT);

        // Create texture from image
        mDebugTexture = new osg::Texture2D(mDebugImage);
        mDebugTexture->setFilter(osg::Texture::MIN_FILTER, osg::Texture::NEAREST);
        mDebugTexture->setFilter(osg::Texture::MAG_FILTER, osg::Texture::NEAREST);
        mDebugTexture->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
        mDebugTexture->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
        mDebugTexture->setResizeNonPowerOfTwoHint(false);

        // Create POST_RENDER camera in corner of screen
        mDebugCamera = new osg::Camera;
        mDebugCamera->setName("OcclusionDebugCamera");
        mDebugCamera->setReferenceFrame(osg::Transform::ABSOLUTE_RF);
        mDebugCamera->setRenderOrder(osg::Camera::POST_RENDER, 100);
        mDebugCamera->setAllowEventFocus(false);
        mDebugCamera->setClearMask(0);
        mDebugCamera->setProjectionMatrix(osg::Matrix::ortho2D(0, 1, 0, 1));
        mDebugCamera->setViewMatrix(osg::Matrix::identity());
        mDebugCamera->getOrCreateStateSet()->setMode(GL_DEPTH_TEST, osg::StateAttribute::OFF);
        mDebugCamera->getOrCreateStateSet()->setMode(GL_LIGHTING, osg::StateAttribute::OFF);
        mDebugCamera->setCullingActive(false);

        // Scale viewport to show in bottom-left corner (400px wide, aspect-correct height)
        float displayWidth = 400.0f;
        float displayHeight = displayWidth * static_cast<float>(h) / static_cast<float>(w);
        mDebugCamera->setViewport(0, 0, static_cast<int>(displayWidth), static_cast<int>(displayHeight));

        // Create textured quad
        osg::ref_ptr<osg::Geometry> quad
            = osg::createTexturedQuadGeometry(osg::Vec3(0, 0, 0), osg::Vec3(1, 0, 0), osg::Vec3(0, 1, 0));
        quad->setCullingActive(false);

        osg::StateSet* ss = quad->getOrCreateStateSet();
        ss->setTextureAttributeAndModes(0, mDebugTexture, osg::StateAttribute::ON);

        mDebugCamera->addChild(quad);
    }

    void SceneOcclusionCallback::updateDebugOverlay(osgUtil::CullVisitor* cv)
    {
        if (!mDebugCamera)
            return;

        unsigned int w, h;
        mCuller->getResolution(w, h);

        // Read depth buffer from MOC
        mCuller->computePixelDepthBuffer(mDepthPixels.data());

        // Copy to image (normalize: MOC stores 1/w, so closer = larger values)
        float* imageData = reinterpret_cast<float*>(mDebugImage->data());
        for (unsigned int i = 0; i < w * h; ++i)
        {
            float d = mDepthPixels[i];
            // MOC depth is 1/w (reciprocal clip-space w). 0 = far/empty, larger = closer.
            // Clamp and invert for visualization: dark = far, bright = near
            imageData[i] = std::min(d * 50.0f, 1.0f);
        }
        mDebugImage->dirty();

        // Inject debug camera into the cull visitor so it gets rendered
        unsigned int traversalMask = cv->getTraversalMask();
        cv->setTraversalMask(0xffffffff);
        mDebugCamera->accept(*cv);
        cv->setTraversalMask(traversalMask);
    }

    void SceneOcclusionCallback::operator()(osg::Node* node, osgUtil::CullVisitor* cv)
    {
        // Only run occlusion for the main scene camera.
        // Skip shadow cameras, water reflection, and any other cameras.
        osg::Camera* cam = cv->getCurrentCamera();
        if (cam->getName() != Constants::SceneCamera)
        {
            traverse(node, cv);
            return;
        }

        // The scene is traversed multiple times per frame: once for the main cull pass,
        // and again by MWShadowTechnique::cullShadowReceivingScene (same camera name).
        // Only set up MOC on the first traversal; subsequent passes just traverse normally.
        unsigned int frameNumber = cv->getFrameStamp()->getFrameNumber();
        if (frameNumber == mLastFrameNumber)
        {
            traverse(node, cv);
            return;
        }
        mLastFrameNumber = frameNumber;

        // Skip MSOC entirely in interiors (unless enabled via setting)
        if (mIsInterior && !mEnableInteriors)
        {
            traverse(node, cv);
            return;
        }

        // Begin occlusion frame with camera matrices
        mCuller->beginFrame(cam->getViewMatrix(), cam->getProjectionMatrix());

        // Build and rasterize terrain occluder mesh (skip for quasi-exteriors and interiors — no real terrain)
        if (mEnableTerrainOccluder && !mIsQuasiExterior && !mIsInterior && mTerrainOccluder->hasTerrainData())
        {
            mPositions.clear();
            mIndices.clear();
            mTerrainOccluder->build(cv->getEyePoint(), mRadiusCells, mPositions, mIndices);

            if (!mPositions.empty())
                mCuller->rasterizeOccluder(mPositions, mIndices);
        }

        // Rasterize the building occluders of all active cells, nearest first, so that every
        // object is tested against all of them regardless of which cell it belongs to.
        rasterizeCellOccluders(node, cv, frameNumber);

        // Continue normal cull traversal — CellOcclusionCallbacks will test against the buffer
        traverse(node, cv);

        // End the occlusion frame so sub-camera traversals (water reflection/refraction,
        // shadow cameras) that share this scene graph don't incorrectly cull against
        // the main camera's occlusion buffer.
        mCuller->endFrame();

        // Update debug overlay AFTER traversal (terrain + building occluders now in buffer)
        if (mEnableDebugOverlay)
        {
            if (!mDebugCamera)
                setupDebugOverlay();
            updateDebugOverlay(cv);
        }

        if (mEnableDebugMessages)
        {
            static int frameCount = 0;
            if (++frameCount % 300 == 0)
            {
                const auto terrainTris = mIndices.size() / 3;
                const auto bldgTris = mCuller->getNumBuildingTris();
                const auto terrainVerts = mPositions.size();
                const auto bldgVerts = mCuller->getNumBuildingVerts();
                Log(Debug::Info) << "OcclusionCull: terrain tris=" << terrainTris << " terrain verts=" << terrainVerts
                                 << " bldg occluders=" << mCuller->getNumBuildingOccluders()
                                 << " bldg tris=" << bldgTris << " bldg verts=" << bldgVerts
                                 << " total tris=" << (terrainTris + bldgTris)
                                 << " total verts=" << (terrainVerts + bldgVerts)
                                 << " tested=" << mCuller->getNumTested()
                                 << " occluded=" << mCuller->getNumOccluded();
            }
        }
    }

    void SceneOcclusionCallback::rasterizeCellOccluders(
        osg::Node* sceneRoot, osgUtil::CullVisitor* cv, unsigned int frameNumber)
    {
        osg::Group* root = sceneRoot->asGroup();
        if (!root)
            return;

        mCandidates.clear();
        unsigned int maxTriangles = 0;
        for (unsigned int i = 0; i < root->getNumChildren(); ++i)
        {
            osg::Node* child = root->getChild(i);
            if (!cv->validNodeMask(*child))
                continue;
            auto* cellCallback = dynamic_cast<CellOcclusionCallback*>(child->getCullCallback());
            if (!cellCallback || !child->asGroup())
                continue;
            maxTriangles = cellCallback->getMaxTriangles();
            cellCallback->collectOccluders(child->asGroup(), cv, frameNumber, mCandidates);
        }

        // Nearest first: near occluders hide the most, and get the triangle budget first
        std::sort(mCandidates.begin(), mCandidates.end(),
            [](const OccluderCandidate& a, const OccluderCandidate& b) { return a.distSq < b.distSq; });

        for (const OccluderCandidate& candidate : mCandidates)
        {
            const OccluderMesh& mesh = *candidate.mesh;
            const unsigned int newTris = static_cast<unsigned int>(mesh.indices.size() / 3);
            if (maxTriangles > 0 && mCuller->getNumBuildingTris() + newTris > maxTriangles)
                continue;

            // Already hidden behind nearer occluders (or terrain): rasterizing it adds nothing
            if (!mCuller->testVisibleAABB(mesh.aabb))
                continue;

            mCuller->rasterizeOccluder(mesh.vertices, mesh.indices);
            mCuller->incrementBuildingOccluders(newTris, static_cast<unsigned int>(mesh.vertices.size()));
        }
    }

    PagedOccluderCallback::PagedOccluderCallback(
        SceneUtil::OcclusionCuller* culler, float maxDistance, unsigned int maxTriangles)
        : mCuller(culler)
        , mMaxDistanceSq(maxDistance * maxDistance)
        , mMaxTriangles(maxTriangles)
    {
    }

    void PagedOccluderCallback::operator()(osg::Node* node, osgUtil::CullVisitor* cv)
    {
        if (!mCuller->isFrameActive())
        {
            traverse(node, cv);
            return;
        }

        // Transform chunk bounding sphere from local to world space.
        // The chunk sits under a PAT, so node->getBound() is in chunk-local space.
        const osg::BoundingSphere& bs = node->getBound();
        if (bs.valid())
        {
            osg::Matrixd viewInverse;
            viewInverse.invert(cv->getCurrentCamera()->getViewMatrix());
            const osg::Matrixd modelToWorld = *cv->getModelViewMatrix() * viewInverse;
            const osg::Vec3f worldCenter = bs.center() * modelToWorld;
            const float r = bs.radius();

            osg::BoundingBox worldBB(worldCenter.x() - r, worldCenter.y() - r, worldCenter.z() - r, worldCenter.x() + r,
                worldCenter.y() + r, worldCenter.z() + r);

            // If entire chunk is occluded, skip rasterization AND traversal
            if (!mCuller->testVisibleAABB(worldBB))
                return;

            // Rasterize nearby building occluder meshes for visible chunks
            const osg::Vec3f eyeWorld(viewInverse(3, 0), viewInverse(3, 1), viewInverse(3, 2));

            if (auto* udc = node->getUserDataContainer())
            {
                for (unsigned int i = 0; i < udc->getNumUserObjects(); ++i)
                {
                    if (auto* pod = dynamic_cast<PagedOccluderData*>(udc->getUserObject(i)))
                    {
                        for (const auto& occMesh : pod->mOccluderMeshes)
                        {
                            if (occMesh.indices.empty())
                                continue;

                            const osg::Vec3f center = occMesh.aabb.center();
                            if ((center - eyeWorld).length2() > mMaxDistanceSq)
                                continue;

                            unsigned int newTris = static_cast<unsigned int>(occMesh.indices.size() / 3);
                            if (mMaxTriangles > 0 && mCuller->getNumBuildingTris() + newTris > mMaxTriangles)
                                continue;

                            mCuller->rasterizeOccluder(occMesh.vertices, occMesh.indices);
                            mCuller->incrementBuildingOccluders(newTris,
                                static_cast<unsigned int>(occMesh.vertices.size()));
                        }
                        break;
                    }
                }
            }
        }

        traverse(node, cv);
    }

    CellOcclusionCallback::CellOcclusionCallback(SceneUtil::OcclusionCuller* culler, float occluderMinRadius,
        float occluderMaxRadius, float occluderMinTriangleArea, unsigned int occluderMaxMeshTriangles,
        float occluderInsideThreshold, float occluderMaxDistance, bool enableStaticOccluders,
        unsigned int maxTriangles)
        : mCuller(culler)
        , mOccluderMinRadius(occluderMinRadius)
        , mOccluderMaxRadius(occluderMaxRadius)
        , mOccluderMinTriangleArea(occluderMinTriangleArea)
        , mOccluderMaxMeshTriangles(occluderMaxMeshTriangles)
        , mOccluderInsideThreshold(occluderInsideThreshold)
        , mOccluderMaxDistanceSq(occluderMaxDistance * occluderMaxDistance)
        , mEnableStaticOccluders(enableStaticOccluders)
        , mMaxTriangles(maxTriangles)
    {
    }

    const CellOcclusionCallback::CachedOccluder& CellOcclusionCallback::getOccluderMesh(
        osg::Node* node, unsigned int frameNumber)
    {
        osg::Matrix matrix;
        if (osg::Transform* transform = node->asTransform())
            transform->computeLocalToWorldMatrix(matrix, nullptr);
        const float radius = node->getBound().radius();

        auto it = mMeshCache.find(node);
        if (it != mMeshCache.end() && it->second.node.get() == node)
        {
            CachedOccluder& entry = it->second;
            entry.validatedFrame = frameNumber;
            if (!entry.dynamic && (entry.matrix != matrix || entry.radius != radius))
            {
                // The object moved, rotated, was rescaled or is animated since its mesh was built.
                // Its cached world-space mesh no longer matches, so stop using it as an occluder.
                Log(Debug::Verbose) << "OccMesh disabled (object changed): \"" << node->getName() << "\"";
                entry.dynamic = true;
                entry.mesh = OccluderMesh();
            }
            return entry;
        }

        // Not cached yet, or the cached node was deleted (its address may now belong to a new node)
        OccluderMesh mesh = buildOccluderMesh(node, mOccluderMinTriangleArea, mOccluderMaxMeshTriangles);

        if (mesh.indices.empty() && !mesh.aabb.valid())
        {
            Log(Debug::Verbose) << "OccMesh cached (no triangles): \"" << node->getName() << "\"";
        }
        else
        {
            Log(Debug::Verbose) << "OccMesh cached: \"" << node->getName() << "\" verts=" << mesh.vertices.size()
                                << " tris=" << (mesh.indices.size() / 3) << " sphere=" << radius;
        }

        CachedOccluder& entry = mMeshCache[node];
        entry.mesh = std::move(mesh);
        entry.node = node;
        entry.matrix = matrix;
        entry.radius = radius;
        entry.dynamic = false;
        entry.validatedFrame = frameNumber;
        return entry;
    }

    void CellOcclusionCallback::collectOccluders(
        osg::Group* cellNode, osgUtil::CullVisitor* cv, unsigned int frameNumber, std::vector<OccluderCandidate>& out)
    {
        // Every ~10 seconds, drop cache entries of objects that no longer exist
        if (frameNumber - mLastPruneFrame > 600)
        {
            mLastPruneFrame = frameNumber;
            for (auto it = mMeshCache.begin(); it != mMeshCache.end();)
            {
                if (!it->second.node.valid())
                    it = mMeshCache.erase(it);
                else
                    ++it;
            }
        }

        // Whole cell hidden by terrain: none of its objects can occlude anything visible
        const osg::BoundingSphere& cellBS = cellNode->getBound();
        if (cellBS.valid())
        {
            osg::BoundingBox cellBB;
            cellBB.expandBy(cellBS);
            if (!mCuller->testVisibleAABB(cellBB))
                return;
        }

        const osg::Vec3f eye = cv->getEyePoint();
        const unsigned int numChildren = cellNode->getNumChildren();
        for (unsigned int i = 0; i < numChildren; ++i)
        {
            osg::Node* child = cellNode->getChild(i);
            if (!cv->validNodeMask(*child))
                continue; // hidden objects must not hide anything

            const osg::BoundingSphere& bs = child->getBound();
            if (!bs.valid() || bs.radius() < mOccluderMinRadius)
                continue;

            const float distSq = (bs.center() - eye).length2();

            // Oversized objects: use the sub-object occluder meshes stored at chunk creation time
            if (bs.radius() > mOccluderMaxRadius)
            {
                if (!mEnableStaticOccluders)
                    continue;
                if (auto* udc = child->getUserDataContainer())
                {
                    for (unsigned int j = 0; j < udc->getNumUserObjects(); ++j)
                    {
                        if (auto* pod = dynamic_cast<PagedOccluderData*>(udc->getUserObject(j)))
                        {
                            for (const auto& occMesh : pod->mOccluderMeshes)
                            {
                                if (occMesh.indices.empty())
                                    continue;
                                const float meshDistSq = (occMesh.aabb.center() - eye).length2();
                                if (meshDistSq < mOccluderMaxDistanceSq)
                                    out.push_back({ &occMesh, meshDistSq });
                            }
                            break; // Only one PagedOccluderData per chunk
                        }
                    }
                }
                continue;
            }

            // Builds/validates the cached mesh; also needed for the tighter visibility test later
            const CachedOccluder& entry = getOccluderMesh(child, frameNumber);
            if (!mEnableStaticOccluders || entry.dynamic || entry.mesh.indices.empty() || !entry.mesh.aabb.valid())
                continue;

            // Skip distant buildings — they cover few pixels and terrain handles far occlusion
            if (distSq >= mOccluderMaxDistanceSq)
                continue;

            // Don't rasterize as occluder if the camera is inside the (scaled) AABB
            const osg::BoundingBox& aabb = entry.mesh.aabb;
            const osg::Vec3f center = aabb.center();
            const osg::Vec3f halfExtent
                = (osg::Vec3f(aabb.xMax(), aabb.yMax(), aabb.zMax()) - center) * mOccluderInsideThreshold;
            osg::BoundingBox scaledBB;
            scaledBB.expandBy(center - halfExtent);
            scaledBB.expandBy(center + halfExtent);
            if (scaledBB.contains(eye))
                continue;

            out.push_back({ &entry.mesh, distSq });
        }
    }

    void CellOcclusionCallback::operator()(osg::Group* node, osgUtil::CullVisitor* cv)
    {
        // If occlusion is not active this frame (interior, shadow camera, etc.), traverse normally
        if (!mCuller->isFrameActive())
        {
            traverse(node, cv);
            return;
        }

        // Test cell bounding box first — if fully occluded, skip entire cell
        const osg::BoundingSphere& cellBS = node->getBound();
        if (cellBS.valid())
        {
            osg::BoundingBox cellBB;
            cellBB.expandBy(cellBS);

            if (!mCuller->testVisibleAABB(cellBB))
                return; // Entire cell occluded — no children traversed
        }

        // The depth buffer already holds terrain and the occluders of all active cells
        // (rasterized nearest-first by SceneOcclusionCallback), so a single test pass suffices.
        const unsigned int frameNumber = cv->getFrameStamp()->getFrameNumber();
        const unsigned int numChildren = node->getNumChildren();
        for (unsigned int i = 0; i < numChildren; ++i)
        {
            osg::Node* child = node->getChild(i);
            const osg::BoundingSphere& bs = child->getBound();

            if (!bs.valid())
            {
                child->accept(*cv);
                continue;
            }

            osg::BoundingBox testBB;
            if (bs.radius() >= mOccluderMinRadius && bs.radius() <= mOccluderMaxRadius)
            {
                // Large object: use the tighter mesh AABB if it was validated this frame
                auto it = mMeshCache.find(child);
                if (it != mMeshCache.end() && it->second.validatedFrame == frameNumber && !it->second.dynamic
                    && it->second.mesh.aabb.valid())
                    testBB = it->second.mesh.aabb;
            }
            else if (bs.radius() < mOccluderMinRadius)
            {
                // Never occlude doors — they sit flush against building surfaces
                // and are easily falsely hidden by the parent building's occluder
                bool skipOcclusion = false;
                child->getUserValue("skipOcclusion", skipOcclusion);
                if (skipOcclusion)
                {
                    child->accept(*cv);
                    continue;
                }
            }

            if (!testBB.valid())
                testBB.expandBy(bs);

            if (mCuller->testVisibleAABB(testBB))
                child->accept(*cv);
            // else: occluded — skip
        }
    }
}
