#ifndef OPENMW_MWRENDER_OCCLUSIONCULLING_H
#define OPENMW_MWRENDER_OCCLUSIONCULLING_H

#include <osg/BoundingBox>
#include <osg/Camera>
#include <osg/Image>
#include <osg/Matrix>
#include <osg/Object>
#include <osg/Texture2D>
#include <osg/Vec3f>
#include <osg/observer_ptr>
#include <osg/ref_ptr>

#include <unordered_map>
#include <vector>

#include <components/sceneutil/nodecallback.hpp>

namespace MWRender
{
    struct OccluderMesh
    {
        osg::BoundingBox aabb;
        std::vector<osg::Vec3f> vertices; // world-space
        std::vector<unsigned int> indices; // triangle indices from actual geometry
    };

    /// Build an occluder mesh from an OSG node's geometry.
    /// Keeps the real world-space triangles and only leaves some out, never moves or merges any: an
    /// occluder that covers even slightly more than the object itself hides things that are in plain
    /// view, such as people in a narrow stairway.
    /// @param node            Source node to collect geometry from
    /// @param minTriangleArea Triangles smaller than this are left out
    /// @param maxTriangles    Keep only this many triangles, the largest ones
    /// @return Occluder mesh (no triangles if there are none to use). The AABB covers all of the
    ///         object's geometry, or is invalid if that can't be told.
    OccluderMesh buildOccluderMesh(osg::Node* node, float minTriangleArea, unsigned int maxTriangles);

    /// Stored on paged chunk nodes (UserDataContainer) to provide sub-object
    /// occluder meshes for MOC rasterization during cull traversal.
    class PagedOccluderData : public osg::Object
    {
    public:
        PagedOccluderData() = default;
        PagedOccluderData(const PagedOccluderData& copy, const osg::CopyOp& = {})
            : osg::Object(copy)
            , mOccluderMeshes(copy.mOccluderMeshes)
        {
        }
        META_Object(MWRender, PagedOccluderData)

        std::vector<OccluderMesh> mOccluderMeshes;
    };
}

namespace osgUtil
{
    class CullVisitor;
}

namespace osg
{
    class Group;
    class Node;
}

namespace SceneUtil
{
    class OcclusionCuller;
}

namespace Terrain
{
    class TerrainOccluder;
}

namespace MWRender
{
    /// A building occluder gathered from the active cells, waiting to be rasterized.
    struct OccluderCandidate
    {
        const OccluderMesh* mesh;
        float distSq;
    };

    /// Installed on the SceneRoot (LightManager). At the start of each main-camera cull,
    /// rasterizes terrain into the software occlusion buffer, then gathers the building
    /// occluders of every active cell and rasterizes them nearest-first, before any object
    /// is tested. Skips RTT cameras (shadows, water reflection) and interiors (no terrain data).
    class SceneOcclusionCallback
        : public SceneUtil::NodeCallback<SceneOcclusionCallback, osg::Node*, osgUtil::CullVisitor*>
    {
    public:
        SceneOcclusionCallback(SceneUtil::OcclusionCuller* culler, Terrain::TerrainOccluder* occluder, int radiusCells,
            bool enableTerrainOccluder, bool enableDebugOverlay, bool enableDebugMessages, bool enableInteriors);

        void operator()(osg::Node* node, osgUtil::CullVisitor* cv);

        /// Update cell type flags. Call when the player transitions cells.
        void setCellType(bool isInterior, bool isQuasiExterior);

    private:
        void setupDebugOverlay();
        void updateDebugOverlay(osgUtil::CullVisitor* cv);
        void rasterizeCellOccluders(osg::Node* sceneRoot, osgUtil::CullVisitor* cv, unsigned int frameNumber);

        osg::ref_ptr<SceneUtil::OcclusionCuller> mCuller;
        Terrain::TerrainOccluder* mTerrainOccluder;
        int mRadiusCells;
        bool mEnableTerrainOccluder;
        bool mEnableDebugOverlay;
        bool mEnableDebugMessages;
        bool mEnableInteriors;
        bool mIsInterior = false;
        bool mIsQuasiExterior = false;
        unsigned int mLastFrameNumber = 0;

        // Scratch buffers reused across frames
        std::vector<osg::Vec3f> mPositions;
        std::vector<unsigned int> mIndices;
        std::vector<OccluderCandidate> mCandidates;

        // Debug overlay
        osg::ref_ptr<osg::Camera> mDebugCamera;
        osg::ref_ptr<osg::Image> mDebugImage;
        osg::ref_ptr<osg::Texture2D> mDebugTexture;
        std::vector<float> mDepthPixels;
    };

    /// Installed on paged chunk nodes (from ObjectPaging). Rasterizes the chunk's
    /// pre-built occluder meshes into MOC during the terrain traversal, before cell
    /// objects are tested.
    class PagedOccluderCallback
        : public SceneUtil::NodeCallback<PagedOccluderCallback, osg::Node*, osgUtil::CullVisitor*>
    {
    public:
        PagedOccluderCallback(SceneUtil::OcclusionCuller* culler, float maxDistance, unsigned int maxTriangles);

        void operator()(osg::Node* node, osgUtil::CullVisitor* cv);

    private:
        osg::ref_ptr<SceneUtil::OcclusionCuller> mCuller;
        float mMaxDistanceSq;
        unsigned int mMaxTriangles;
    };

    /// Installed on each Cell Root group.
    /// collectOccluders(): called by SceneOcclusionCallback before the scene is traversed;
    ///     adds this cell's large objects (radius >= threshold) as occluder candidates.
    /// operator(): during traversal, tests every object against the depth buffer, which by
    ///     then holds terrain and the building occluders of all active cells.
    class CellOcclusionCallback
        : public SceneUtil::NodeCallback<CellOcclusionCallback, osg::Group*, osgUtil::CullVisitor*>
    {
    public:
        CellOcclusionCallback(SceneUtil::OcclusionCuller* culler, float occluderMinRadius, float occluderMaxRadius,
            float occluderMinTriangleArea, unsigned int occluderMaxMeshTriangles,
            float occluderInsideThreshold, float occluderMaxDistance, bool enableStaticOccluders,
            unsigned int maxTriangles);

        void operator()(osg::Group* node, osgUtil::CullVisitor* cv);

        /// Add this cell's occluders (for the current camera) to the candidate list.
        void collectOccluders(osg::Group* cellNode, osgUtil::CullVisitor* cv, unsigned int frameNumber,
            std::vector<OccluderCandidate>& out);

        unsigned int getMaxTriangles() const { return mMaxTriangles; }

    private:
        struct CachedOccluder
        {
            OccluderMesh mesh;
            osg::observer_ptr<osg::Node> node; // detects deleted nodes (and reused addresses)
            osg::Matrix matrix; // object transform when the mesh was built
            float radius = 0.f; // object bound radius when the mesh was built
            bool dynamic = false; // object moved/changed after caching: never used as an occluder
            unsigned int validatedFrame = 0;
        };

        /// Get the cached occluder mesh (actual triangles + AABB) for a node, rebuilding or
        /// disabling it if the node was replaced, moved or changed since it was cached.
        const CachedOccluder& getOccluderMesh(osg::Node* node, unsigned int frameNumber);

        osg::ref_ptr<SceneUtil::OcclusionCuller> mCuller;
        float mOccluderMinRadius;
        float mOccluderMaxRadius;
        float mOccluderMinTriangleArea;
        unsigned int mOccluderMaxMeshTriangles;
        float mOccluderInsideThreshold;
        float mOccluderMaxDistanceSq;
        bool mEnableStaticOccluders;
        unsigned int mMaxTriangles;

        std::unordered_map<osg::Node*, CachedOccluder> mMeshCache;
        unsigned int mLastPruneFrame = 0;
    };
}

#endif
