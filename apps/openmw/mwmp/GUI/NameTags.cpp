#include "NameTags.hpp"

#include <algorithm>
#include <cmath>

#include <MyGUI_Gui.h>
#include <MyGUI_LayerManager.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_TextBox.h>
#include <MyGUI_TextIterator.h>

#include <osg/Camera>

#include <components/esm/loadmgef.hpp>
#include <components/esm/loadmisc.hpp>
#include <components/misc/stringops.hpp>
#include <components/sceneutil/positionattitudetransform.hpp>
#include <components/settings/settings.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/windowmanager.hpp"
#include "../../mwbase/world.hpp"

#include "../../mwmechanics/creaturestats.hpp"

#include "../../mwworld/class.hpp"
#include "../../mwworld/esmstore.hpp"

#include "../DedicatedPlayer.hpp"
#include "../PlayerList.hpp"

namespace
{
    const std::string sTitleRecordPrefix = "mt_tag_";
    const std::string sSpeakingSpell = "tesvoice_speaking"; // shows the voice chat icon above the head

    const float sCheckInterval = 0.15f;
    const float sFadeSpeed = 6.f;           // full fades per second
    const float sGapAboveHead = 24.f;       // from the head bone, in game units
    const float sSpeakingHeight = 170.f;    // just above the voice chat icon
    const int sMinFontHeight = 12;
    const int sMaxFontHeight = 20;
}

mwmp::NameTags::NameTags()
    : mEnabled(Settings::Manager::getBool("enabled", "Name Tags"))
    , mMaxDistance(std::max(1.f, Settings::Manager::getFloat("max distance", "Name Tags")))
{
}

mwmp::NameTags::~NameTags()
{
    for (auto& entry : mTags)
        destroy(entry.second);
}

MyGUI::TextBox* mwmp::NameTags::createText(bool isTitle)
{
    // Below everything else, including the loading screen
    const std::string layer = MyGUI::LayerManager::getInstance().isExist("NameTags") ? "NameTags" : "Scene";
    MyGUI::TextBox* text = MyGUI::Gui::getInstance().createWidget<MyGUI::TextBox>("SandText",
        MyGUI::IntCoord(0, 0, 16, 16), MyGUI::Align::Default, layer);
    text->setNeedMouseFocus(false);
    text->setTextAlign(MyGUI::Align::Center);
    text->setTextColour(isTitle ? MyGUI::Colour(0.79f, 0.65f, 0.38f) : MyGUI::Colour(0.96f, 0.91f, 0.78f));
    text->setTextShadow(true);
    text->setTextShadowColour(MyGUI::Colour::Black);
    text->setVisible(false);
    return text;
}

void mwmp::NameTags::destroy(Tag& tag)
{
    if (tag.mName)
        MyGUI::Gui::getInstance().destroyWidget(tag.mName);
    if (tag.mTitle)
        MyGUI::Gui::getInstance().destroyWidget(tag.mTitle);
    tag.mName = tag.mTitle = nullptr;
}

void mwmp::NameTags::hide(Tag& tag)
{
    if (tag.mName)
        tag.mName->setVisible(false);
    if (tag.mTitle)
        tag.mTitle->setVisible(false);
}

void mwmp::NameTags::update(const osg::Camera& camera, float dt)
{
    if (!mEnabled)
        return;

    const bool hudEnabled = MWBase::Environment::get().getWindowManager()->isHudEnabled();

    for (auto& entry : mTags)
        entry.second.mSeen = false;

    PlayerList::forEach([&] (const RakNet::RakNetGUID& guid, DedicatedPlayer& player)
    {
        Tag& tag = mTags[guid];
        tag.mSeen = true;
        if (hudEnabled)
            updateTag(tag, player, camera, dt);
        else
            hide(tag);
    });

    for (auto it = mTags.begin(); it != mTags.end();)
    {
        if (it->second.mSeen)
            ++it;
        else
        {
            destroy(it->second);
            it = mTags.erase(it);
        }
    }
}

void mwmp::NameTags::updateTag(Tag& tag, DedicatedPlayer& player, const osg::Camera& camera, float dt)
{
    MWBase::World* world = MWBase::Environment::get().getWorld();
    const MWWorld::Ptr ptr = player.getPtr();

    // Disguised as a creature under the creature's own name: don't give them away
    const bool disguised = !player.creatureRefId.empty() && player.displayCreatureName;

    if (ptr.isEmpty() || !ptr.getRefData().isEnabled() || !ptr.getRefData().getBaseNode() || disguised
        || player.npc.mName.empty())
    {
        tag.mAlpha = 0.f;
        tag.mTimeToCheck = 0.f;
        hide(tag);
        return;
    }

    const SceneUtil::PositionAttitudeTransform* baseNode = ptr.getRefData().getBaseNode();
    osg::Vec3f position = baseNode->getPosition();

    const osg::Matrixd& view = camera.getViewMatrix();
    const float distance = static_cast<float>((osg::Vec3d(position) * view).length());

    tag.mTimeToCheck -= dt;
    if (tag.mTimeToCheck <= 0.f)
    {
        tag.mTimeToCheck = sCheckInterval;
        tag.mInSight = distance < mMaxDistance && world->getLOS(world->getPlayerPtr(), ptr);

        const ESM::Miscellaneous* title = world->getStore().get<ESM::Miscellaneous>().search(
            sTitleRecordPrefix + Misc::StringUtils::lowerCase(player.npc.mName));
        const std::string titleText = title ? title->mName : std::string();

        if (!tag.mName)
        {
            tag.mName = createText(false);
            tag.mTitle = createText(true);
        }
        if (tag.mNameText != player.npc.mName)
        {
            tag.mNameText = player.npc.mName;
            tag.mName->setCaption(MyGUI::TextIterator::toTagsString(tag.mNameText));
        }
        if (tag.mTitleText != titleText)
        {
            tag.mTitleText = titleText;
            tag.mTitle->setCaption(MyGUI::TextIterator::toTagsString(tag.mTitleText));
        }
    }

    // Fade with distance over the last fifth of the range
    float target = tag.mInSight ? std::min(1.f, std::max(0.f, (mMaxDistance - distance) / (mMaxDistance * 0.2f))) : 0.f;

    // The name must not show where an invisible player is
    MWMechanics::CreatureStats& stats = ptr.getClass().getCreatureStats(ptr);
    const MWMechanics::MagicEffects& effects = stats.getMagicEffects();
    const float chameleon = effects.get(ESM::MagicEffect::Chameleon).getMagnitude();
    if (effects.get(ESM::MagicEffect::Invisibility).getMagnitude() > 0.f || chameleon >= 75.f)
        target = tag.mAlpha = 0.f;
    else if (chameleon > 0.f)
        target *= 1.f - chameleon / 100.f;

    const float step = sFadeSpeed * dt;
    tag.mAlpha += std::min(step, std::max(-step, target - tag.mAlpha));

    // Follow the head up and down (sneaking, swimming, lying knocked down) without every bob of the walk
    const float scale = static_cast<float>(baseNode->getScale().z());
    float height = std::max(0.f,
        static_cast<float>(world->getActorHeadTransform(ptr).getTrans().z()) - position.z());
    if (height < 1.f)
        height = 2.f * world->getHalfExtents(ptr).z(); // creatures without a head bone
    height += sGapAboveHead * scale;
    if (stats.getActiveSpells().isSpellActive(sSpeakingSpell))
        height = std::max(height, sSpeakingHeight * scale);
    if (tag.mHeight <= 0.f)
        tag.mHeight = height;
    else
        tag.mHeight += (height - tag.mHeight) * std::min(1.f, 8.f * dt);

    if (tag.mAlpha <= 0.01f || !tag.mName)
    {
        hide(tag);
        return;
    }

    position.z() += tag.mHeight;
    const osg::Vec4d clip = osg::Vec4d(osg::Vec3d(position), 1.0) * view * camera.getProjectionMatrix();
    if (clip.w() <= 1.0 || std::abs(clip.x()) > clip.w() * 1.2 || std::abs(clip.y()) > clip.w() * 1.2)
    {
        hide(tag);
        return;
    }

    const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();
    const int x = static_cast<int>(std::lround((clip.x() / clip.w() + 1.0) * 0.5 * screen.width));
    int bottom = static_cast<int>(std::lround((1.0 - clip.y() / clip.w()) * 0.5 * screen.height));

    // Smaller further away, but always readable
    const float closeness = std::min(1.f, 500.f / std::max(1.f, distance));
    const int fontHeight = sMinFontHeight + static_cast<int>(std::lround((sMaxFontHeight - sMinFontHeight) * closeness));

    // The title goes under the name
    const auto place = [&] (MyGUI::TextBox* text, int textHeight)
    {
        if (text->getFontHeight() != textHeight)
            text->setFontHeight(textHeight);
        const MyGUI::IntSize size(text->getTextSize().width + 4, textHeight + 2);
        bottom -= size.height;
        text->setCoord(x - size.width / 2, bottom, size.width, size.height);
        text->setAlpha(tag.mAlpha);
        text->setVisible(true);
    };

    if (tag.mTitleText.empty())
        tag.mTitle->setVisible(false);
    else
        place(tag.mTitle, std::max(sMinFontHeight, fontHeight - 3));
    place(tag.mName, fontHeight);
}
