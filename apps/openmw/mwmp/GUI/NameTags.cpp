#include "NameTags.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include <MyGUI_EditBox.h>
#include <MyGUI_EditText.h>
#include <MyGUI_Gui.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_ITexture.h>
#include <MyGUI_LayerManager.h>
#include <MyGUI_ProgressBar.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_TextBox.h>
#include <MyGUI_TextIterator.h>

#include <osg/Camera>

#include <components/esm/loadmgef.hpp>
#include <components/esm/loadmisc.hpp>
#include <components/esm/loadstat.hpp>
#include <components/misc/stringops.hpp>
#include <components/sceneutil/positionattitudetransform.hpp>
#include <components/settings/settings.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/mechanicsmanager.hpp"
#include "../../mwbase/windowmanager.hpp"
#include "../../mwbase/world.hpp"

#include "../../mwmechanics/creaturestats.hpp"

#include "../../mwrender/animation.hpp"

#include "../../mwworld/class.hpp"
#include "../../mwworld/esmstore.hpp"

#include "../DedicatedPlayer.hpp"
#include "../LocalPlayer.hpp"
#include "../Main.hpp"
#include "../MechanicsHelper.hpp"
#include "../PlayerList.hpp"

namespace
{
    const std::string sTitleRecordPrefix = "mt_tag_";
    const std::string sDuelRecord = "mt_duel"; // its name is the player we're dueling, or empty
    const std::string sOwnNameRecord = "mt_own_name"; // its value is above 0 if we want to see our own name
    const std::string sSpeakingSpell = "tesvoice_speaking"; // shows the voice chat icon above the head

    const float sCheckInterval = 0.15f;
    const float sFadeSpeed = 6.f;           // full fades per second
    const float sGapAboveHead = 14.f;       // from the head bone, in game units
    const float sSpeakingHeight = 170.f;    // just above the voice chat icon
    const int sMinFontHeight = 13;
    const int sMaxFontHeight = 22;
    const MyGUI::Colour sTitleColour(0.95f, 0.76f, 0.38f);

    const size_t sMaxEnemies = 12;
    const float sEnemyCheckInterval = 0.2f;
    const float sTimeAfterDeath = 1.f;
    const float sBarSpeed = 10.f;
    const int sBarRange = 1000;
    const int sBarHeight = 10;

    const size_t sMaxMessageLength = 200;   // in bytes
    const float sMessageFadeTime = 0.4f;
    const int sBubblePadding = 6;
    const int sDividerHeight = 8;
    const std::string sTailTexture = "mt_bubble_tail";
    const int sTailWidth = 16;
    const int sTailHeight = 9;
    const int sTailOverlap = 2;             // the border of the box that the tail opens

    // The tail in the colors of the thin border of the game's own menus
    void createTailTexture()
    {
        // Asking for a texture that doesn't exist makes a placeholder, so remember it here
        static bool isCreated = false;
        if (isCreated)
            return;
        isCreated = true;

        MyGUI::ITexture* texture = MyGUI::RenderManager::getInstance().createTexture(sTailTexture);
        texture->createManual(sTailWidth, sTailHeight, MyGUI::TextureUsage::Write, MyGUI::PixelFormat::R8G8B8A8);
        const float opacity = Settings::Manager::getFloat("menu transparency", "GUI");
        const unsigned char background = static_cast<unsigned char>(std::min(1.f, std::max(0.f, opacity)) * 255);

        unsigned char* pixel = static_cast<unsigned char*>(texture->lock(MyGUI::TextureUsage::Write));
        for (int y = 0; y < sTailHeight; ++y)
        {
            const int left = std::max(0, y - sTailOverlap + 1);
            const int right = sTailWidth - 1 - left;
            for (int x = 0; x < sTailWidth; ++x, pixel += 4)
            {
                const bool isBorder = (x == left || x == right) && y >= sTailOverlap - 1;
                const bool isInside = x > left && x < right;
                pixel[0] = isBorder ? 196 : 0;
                pixel[1] = isBorder ? 180 : 0;
                pixel[2] = isBorder ? 131 : 0;
                pixel[3] = isBorder ? 255 : (isInside ? (y < sTailOverlap ? 255 : background) : 0);
            }
        }
        texture->unlock();
    }

    float getMessageTime(const std::string& text)
    {
        return std::min(12.f, 4.f + 0.06f * text.size());
    }

    // Without cutting a UTF-8 character in half
    std::string shorten(const std::string& text, size_t maxLength)
    {
        if (text.size() <= maxLength)
            return text;
        size_t length = maxLength;
        while (length > 0 && (static_cast<unsigned char>(text[length]) & 0xc0) == 0x80)
            --length;
        return text.substr(0, length) + "...";
    }

    std::string withLevel(const std::string& name, const MWMechanics::CreatureStats& stats)
    {
        return name + " (level " + std::to_string(stats.getLevel()) + ")";
    }

    float getDistance(const MWWorld::Ptr& ptr, const osg::Camera& camera)
    {
        const osg::Vec3d position(ptr.getRefData().getBaseNode()->getPosition());
        return static_cast<float>((position * camera.getViewMatrix()).length());
    }

    // Not where fog hides them
    float limitRange(float range)
    {
        return std::min(range, 0.7f * Settings::Manager::getFloat("viewing distance", "Camera"));
    }
}

mwmp::NameTags::NameTags()
    : mNamesEnabled(Settings::Manager::getBool("enabled", "Name Tags"))
    , mMaxDistance(std::max(1.f, Settings::Manager::getFloat("max distance", "Name Tags")))
    , mBubblesEnabled(Settings::Manager::getBool("enabled", "Chat Bubbles"))
    , mBarsEnabled(Settings::Manager::getBool("enabled", "Health Bars"))
    , mMaxBarDistance(std::max(1.f, Settings::Manager::getFloat("max distance", "Health Bars")))
{
}

mwmp::NameTags::~NameTags()
{
    for (auto& entry : mTags)
        destroy(entry.second);
    for (auto& entry : mEnemies)
        destroy(entry.second);
    destroy(mOwn);
}

void mwmp::NameTags::create(Line& line, bool isTitle)
{
    // Below everything else, including the loading screen
    const std::string layer = MyGUI::LayerManager::getInstance().isExist("NameTags") ? "NameTags" : "Scene";
    for (MyGUI::TextBox*& box : line.mBoxes)
    {
        box = MyGUI::Gui::getInstance().createWidget<MyGUI::TextBox>("SandText",
            MyGUI::IntCoord(0, 0, 16, 16), MyGUI::Align::Default, layer);
        box->setNeedMouseFocus(false);
        box->setTextAlign(MyGUI::Align::Center);
        box->setTextColour(MyGUI::Colour::Black);
        box->setVisible(false);
    }
    line.mBoxes.back()->setTextColour(isTitle ? sTitleColour : MyGUI::Colour(1.f, 0.97f, 0.88f));
}

void mwmp::NameTags::setText(Line& line, const std::string& text)
{
    if (line.mText == text)
        return;
    line.mText = text;
    for (MyGUI::TextBox* box : line.mBoxes)
        box->setCaption(MyGUI::TextIterator::toTagsString(text));
}

void mwmp::NameTags::setTitle(Tag& tag, const std::string& playerName, bool shouldShow)
{
    const ESM::Miscellaneous* title = shouldShow
        ? MWBase::Environment::get().getWorld()->getStore().get<ESM::Miscellaneous>().search(
            sTitleRecordPrefix + Misc::StringUtils::lowerCase(playerName)) : nullptr;
    setText(tag.mTitle, title ? title->mName : std::string());
    setTitleColour(tag.mTitle, title ? title->mData.mValue : 0);
}

void mwmp::NameTags::setTitleColour(Line& line, int colour)
{
    if (line.mColour == colour)
        return;
    line.mColour = colour;
    line.mBoxes.back()->setTextColour(colour <= 0 || colour > 0xffffff ? sTitleColour
        : MyGUI::Colour(((colour >> 16) & 0xff) / 255.f, ((colour >> 8) & 0xff) / 255.f, (colour & 0xff) / 255.f));
}

void mwmp::NameTags::setVisible(Line& line, bool visible)
{
    for (MyGUI::TextBox* box : line.mBoxes)
    {
        if (box && box->getVisible() != visible)
            box->setVisible(visible);
    }
}

void mwmp::NameTags::destroy(Line& line)
{
    for (MyGUI::TextBox*& box : line.mBoxes)
    {
        if (box)
            MyGUI::Gui::getInstance().destroyWidget(box);
        box = nullptr;
    }
}

void mwmp::NameTags::create(Tag& tag)
{
    create(tag.mName, false);
    create(tag.mTitle, true);

    const std::string layer = tag.mName.mBoxes.back()->getLayer()->getName();
    tag.mBar = MyGUI::Gui::getInstance().createWidget<MyGUI::ProgressBar>("MW_EnergyBar_Red",
        MyGUI::IntCoord(0, 0, 100, sBarHeight), MyGUI::Align::Default, layer);
    tag.mBar->setNeedMouseFocus(false);
    tag.mBar->setProgressRange(sBarRange);
    tag.mBar->setVisible(false);

    createTailTexture();
    Bubble& bubble = tag.mBubble;
    bubble.mRoot = MyGUI::Gui::getInstance().createWidget<MyGUI::Widget>("",
        MyGUI::IntCoord(0, 0, 64, 32), MyGUI::Align::Default, layer);
    bubble.mRoot->setNeedMouseFocus(false);
    bubble.mRoot->setVisible(false);
    bubble.mBox = bubble.mRoot->createWidget<MyGUI::Widget>("HUD_Box",
        MyGUI::IntCoord(0, 0, 64, 32), MyGUI::Align::Default);
    bubble.mBox->setNeedMouseFocus(false);
    bubble.mTail = bubble.mRoot->createWidget<MyGUI::ImageBox>("ImageBox",
        MyGUI::IntCoord(0, 0, sTailWidth, sTailHeight), MyGUI::Align::Default);
    bubble.mTail->setNeedMouseFocus(false);
    bubble.mTail->setImageTexture(sTailTexture);
    for (MyGUI::Widget*& divider : bubble.mDividers)
    {
        divider = bubble.mBox->createWidget<MyGUI::Widget>("MW_HLine",
            MyGUI::IntCoord(0, 0, 512, 10), MyGUI::Align::Default);
        divider->setNeedMouseFocus(false);
    }
    for (MyGUI::EditBox*& text : bubble.mTexts)
    {
        text = bubble.mBox->createWidget<MyGUI::EditBox>("SandText",
            MyGUI::IntCoord(sBubblePadding, sBubblePadding, 32, 16), MyGUI::Align::Default);
        text->setNeedMouseFocus(false);
        text->setNeedKeyFocus(false);
        text->setEditStatic(true);
        text->setEditMultiLine(true);
        text->setEditWordWrap(true);
        text->setTextAlign(MyGUI::Align::HCenter | MyGUI::Align::Top);
    }
}

void mwmp::NameTags::destroy(Tag& tag)
{
    destroy(tag.mName);
    destroy(tag.mTitle);
    if (tag.mBar)
        MyGUI::Gui::getInstance().destroyWidget(tag.mBar);
    if (tag.mBubble.mRoot)
        MyGUI::Gui::getInstance().destroyWidget(tag.mBubble.mRoot);
    tag.mBar = nullptr;
    tag.mBubble = Bubble();
}

void mwmp::NameTags::hide(Tag& tag)
{
    setVisible(tag.mName, false);
    setVisible(tag.mTitle, false);
    if (tag.mBar && tag.mBar->getVisible())
        tag.mBar->setVisible(false);
    if (tag.mBubble.mRoot && tag.mBubble.mRoot->getVisible())
        tag.mBubble.mRoot->setVisible(false);
}

void mwmp::NameTags::addMessage(const std::string& speaker, const std::string& text, int colour)
{
    if (!mBubblesEnabled || text.empty())
        return;

    PlayerList::forEach([&] (const RakNet::RakNetGUID& guid, DedicatedPlayer& player)
    {
        if (!Misc::StringUtils::ciEqual(player.npc.mName, speaker))
            return;

        char colourTag[8];
        std::snprintf(colourTag, sizeof(colourTag), "#%06X", static_cast<unsigned int>(colour) & 0xffffff);

        const std::string shortened = shorten(text, sMaxMessageLength);
        Message message;
        message.mCaption = colourTag + MyGUI::TextIterator::toTagsString(shortened).asUTF8();
        message.mTimeLeft = getMessageTime(shortened);

        Tag& tag = mTags[guid];
        std::deque<Message>& messages = tag.mMessages;
        messages.push_back(message);
        if (messages.size() > tag.mBubble.mTexts.size())
            messages.pop_front();
    });
}

void mwmp::NameTags::updateMessages(Tag& tag, float dt)
{
    for (Message& message : tag.mMessages)
        message.mTimeLeft -= dt;
    tag.mMessages.erase(std::remove_if(tag.mMessages.begin(), tag.mMessages.end(),
        [] (const Message& message) { return message.mTimeLeft <= 0.f; }), tag.mMessages.end());
}

bool mwmp::NameTags::isShowing(const MWWorld::Ptr& ptr) const
{
    if (ptr.isEmpty() || !ptr.getClass().isActor())
        return false;

    const Tag* tag = nullptr;
    if (PlayerList::isDedicatedPlayer(ptr))
    {
        const auto found = mTags.find(PlayerList::getPlayer(ptr)->guid);
        tag = found != mTags.end() ? &found->second : nullptr;
    }
    else
    {
        const auto found = mEnemies.find(ptr.getClass().getCreatureStats(ptr).getActorId());
        tag = found != mEnemies.end() ? &found->second : nullptr;
    }

    return tag && tag->mAlpha > 0.5f && tag->mName.mBoxes.back() && tag->mName.mBoxes.back()->getVisible();
}

void mwmp::NameTags::update(const osg::Camera& camera, float dt)
{
    mTaken.clear();

    if (!mNamesEnabled && !mBubblesEnabled && !mBarsEnabled)
        return;

    const bool hudEnabled = MWBase::Environment::get().getWindowManager()->isHudEnabled();

    for (auto& entry : mTags)
        entry.second.mSeen = false;

    // First, so that the names of others make room for ours and it stays in place
    if (hudEnabled)
        updateOwn(camera, dt);
    else
    {
        hide(mOwn);
        showOwnSpeakingIcon(false);
    }

    PlayerList::forEach([&] (const RakNet::RakNetGUID& guid, DedicatedPlayer& player)
    {
        Tag& tag = mTags[guid];
        tag.mSeen = true;
        updateMessages(tag, dt);
        if (hudEnabled)
            updatePlayer(tag, player, camera, dt);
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

    if (!mBarsEnabled)
        return;
    if (hudEnabled)
        updateEnemies(camera, dt);
    else
    {
        for (auto& entry : mEnemies)
            hide(entry.second);
    }
}

void mwmp::NameTags::updatePlayer(Tag& tag, DedicatedPlayer& player, const osg::Camera& camera, float dt)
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

    const float distance = getDistance(ptr, camera);
    const float range = limitRange(mMaxDistance);

    tag.mTimeToCheck -= dt;
    if (tag.mTimeToCheck <= 0.f)
    {
        tag.mTimeToCheck = sCheckInterval;
        tag.mInSight = distance < range && world->getLOS(world->getPlayerPtr(), ptr);

        bool isFighting = false;
        if (mBarsEnabled)
        {
            const ESM::Miscellaneous* duel = world->getStore().get<ESM::Miscellaneous>().search(sDuelRecord);
            isFighting = (duel && Misc::StringUtils::ciEqual(duel->mName, player.npc.mName))
                || MechanicsHelper::arePlayersFighting(world->getPlayerPtr(), ptr);
        }
        if (isFighting && !tag.mFighting)
            tag.mHealth = -1.f;
        tag.mFighting = isFighting;

        if (!tag.mName.mBoxes.back())
            create(tag);

        // The health bar takes the place of the title
        setTitle(tag, player.npc.mName, mNamesEnabled && !isFighting);

        if (isFighting)
            setText(tag.mName, withLevel(player.npc.mName, ptr.getClass().getCreatureStats(ptr)));
        else
            setText(tag.mName, mNamesEnabled ? player.npc.mName : std::string());
    }

    draw(tag, ptr, camera, distance, range, dt);
}

void mwmp::NameTags::updateOwn(const osg::Camera& camera, float dt)
{
    if (!mNamesEnabled)
        return;

    MWBase::World* world = MWBase::Environment::get().getWorld();
    const MWWorld::Ptr ptr = world->getPlayerPtr();
    const LocalPlayer* localPlayer = Main::get().getLocalPlayer();
    const bool disguised = !localPlayer->creatureRefId.empty() && localPlayer->displayCreatureName;

    if (world->isFirstPerson() || ptr.isEmpty() || !ptr.getRefData().getBaseNode() || disguised)
    {
        mOwn.mAlpha = 0.f;
        mOwn.mTimeToCheck = 0.f;
        hide(mOwn);
        showOwnSpeakingIcon(false);
        return;
    }

    mOwn.mTimeToCheck -= dt;
    if (mOwn.mTimeToCheck <= 0.f)
    {
        mOwn.mTimeToCheck = sCheckInterval;

        const ESM::Miscellaneous* record = world->getStore().get<ESM::Miscellaneous>().search(sOwnNameRecord);
        mOwn.mInSight = record && record->mData.mValue > 0;

        if (mOwn.mInSight)
        {
            if (!mOwn.mName.mBoxes.back())
                create(mOwn);
            const std::string& name = ptr.get<ESM::NPC>()->mBase->mName;
            setText(mOwn.mName, name);
            setTitle(mOwn, name, true);
        }

        showOwnSpeakingIcon(mOwn.mInSight
            && ptr.getClass().getCreatureStats(ptr).getActiveSpells().isSpellActive(sSpeakingSpell));
    }

    draw(mOwn, ptr, camera, getDistance(ptr, camera), limitRange(mMaxDistance), dt);
}

void mwmp::NameTags::showOwnSpeakingIcon(bool shouldShow)
{
    if (!shouldShow && !mHasOwnSpeakingIcon)
        return;

    MWBase::World* world = MWBase::Environment::get().getWorld();
    MWRender::Animation* animation = world->getAnimation(world->getPlayerPtr());
    if (!animation)
        return;

    // Other players get the icon from the effect of the spell (MechanicsHelper::createSpellGfx), but we don't
    const int effectId = ESM::MagicEffect::ExtraSpell;
    if (shouldShow)
    {
        const ESM::MagicEffect* effect = world->getStore().get<ESM::MagicEffect>().search(effectId);
        const ESM::Static* icon = effect ? world->getStore().get<ESM::Static>().search(effect->mHit) : nullptr;
        if (!icon || icon->mModel.empty())
            return;
        // Does nothing while the icon is already there
        animation->addEffect("meshes\\" + icon->mModel, effectId, true, "", effect->mParticle);
    }
    else
        animation->removeEffect(effectId);
    mHasOwnSpeakingIcon = shouldShow;
}

void mwmp::NameTags::updateEnemies(const osg::Camera& camera, float dt)
{
    mTimeToEnemyCheck -= dt;
    const bool shouldCheck = mTimeToEnemyCheck <= 0.f;
    if (shouldCheck)
        mTimeToEnemyCheck = sEnemyCheckInterval;
    else if (mEnemies.empty())
        return;

    MWBase::World* world = MWBase::Environment::get().getWorld();
    const MWWorld::Ptr player = world->getPlayerPtr();
    const float range = limitRange(mMaxBarDistance);

    std::vector<MWWorld::Ptr> actors;
    MWBase::Environment::get().getMechanicsManager()->getActorsInRange(
        player.getRefData().getPosition().asVec3(), range, actors);

    struct Enemy
    {
        MWWorld::Ptr mPtr;
        int mActorId;
        float mDistance;
    };
    std::vector<Enemy> enemies;

    for (const MWWorld::Ptr& ptr : actors)
    {
        if (ptr == player || !ptr.getRefData().isEnabled() || !ptr.getRefData().getBaseNode()
            || PlayerList::isDedicatedPlayer(ptr))
            continue;

        const int actorId = ptr.getClass().getCreatureStats(ptr).getActorId();
        const auto known = mEnemies.find(actorId);
        const bool isKnown = known != mEnemies.end();

        if (shouldCheck)
        {
            const bool isEnemy = !ptr.getClass().getCreatureStats(ptr).isDead() && MechanicsHelper::isEnemyOfPlayers(ptr);
            if (isKnown)
                known->second.mFighting = isEnemy;
            else if (!isEnemy)
                continue;
        }
        else if (!isKnown)
            continue;

        enemies.push_back({ ptr, actorId, getDistance(ptr, camera) });
    }

    // Only the closest ones in a big fight
    std::sort(enemies.begin(), enemies.end(),
        [] (const Enemy& left, const Enemy& right) { return left.mDistance < right.mDistance; });
    if (enemies.size() > sMaxEnemies)
        enemies.resize(sMaxEnemies);

    for (auto& entry : mEnemies)
        entry.second.mSeen = false;

    for (const Enemy& enemy : enemies)
    {
        const bool isNew = mEnemies.find(enemy.mActorId) == mEnemies.end();
        Tag& tag = mEnemies[enemy.mActorId];
        if (isNew)
        {
            tag.mFighting = true;
            create(tag);
        }
        tag.mSeen = true;

        const MWMechanics::CreatureStats& stats = enemy.mPtr.getClass().getCreatureStats(enemy.mPtr);
        if (stats.isDead())
            tag.mTimeAfterDeath += dt;
        else
            tag.mTimeAfterDeath = 0.f;

        tag.mTimeToCheck -= dt;
        if (tag.mTimeToCheck <= 0.f)
        {
            tag.mTimeToCheck = sCheckInterval;
            const bool shouldShow = stats.isDead() ? tag.mInSight && tag.mTimeAfterDeath < sTimeAfterDeath : tag.mFighting;
            tag.mInSight = shouldShow && enemy.mDistance < range && world->getLOS(player, enemy.mPtr);
            setText(tag.mName, withLevel(enemy.mPtr.getClass().getName(enemy.mPtr), stats));
        }

        draw(tag, enemy.mPtr, camera, enemy.mDistance, range, dt);
    }

    for (auto it = mEnemies.begin(); it != mEnemies.end();)
    {
        const Tag& tag = it->second;
        if (tag.mSeen && (tag.mFighting || tag.mInSight || tag.mAlpha > 0.01f))
            ++it;
        else
        {
            destroy(it->second);
            it = mEnemies.erase(it);
        }
    }
}

void mwmp::NameTags::draw(Tag& tag, const MWWorld::Ptr& ptr, const osg::Camera& camera, float distance, float range,
    float dt)
{
    MWBase::World* world = MWBase::Environment::get().getWorld();
    const SceneUtil::PositionAttitudeTransform* baseNode = ptr.getRefData().getBaseNode();
    osg::Vec3f position = baseNode->getPosition();

    // Fade with distance over the last fifth of the range
    float target = tag.mInSight ? std::min(1.f, std::max(0.f, (range - distance) / (range * 0.2f))) : 0.f;

    // The name must not show where someone invisible is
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
    else if (!ptr.getClass().isNpc())
        height = std::max(height, 2.f * world->getHalfExtents(ptr).z()); // or with a lot of head above it
    height += sGapAboveHead * scale;
    if (stats.getActiveSpells().isSpellActive(sSpeakingSpell))
        height = std::max(height, sSpeakingHeight * scale);
    if (tag.mHeight <= 0.f)
        tag.mHeight = height;
    else
        tag.mHeight += (height - tag.mHeight) * std::min(1.f, 8.f * dt);

    if (tag.mAlpha <= 0.01f || !tag.mName.mBoxes.back())
    {
        hide(tag);
        return;
    }

    position.z() += tag.mHeight;
    const osg::Vec4d clip = osg::Vec4d(osg::Vec3d(position), 1.0) * camera.getViewMatrix() * camera.getProjectionMatrix();
    // The head of a big enemy right in front of us can be above the screen, but their health bar shouldn't be
    if (clip.w() <= 1.0 || std::abs(clip.x()) > clip.w() * 1.2 || clip.y() < clip.w() * -1.2
        || (clip.y() > clip.w() * 1.2 && !tag.mFighting))
    {
        hide(tag);
        return;
    }

    const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();
    const int x = static_cast<int>(std::lround((clip.x() / clip.w() + 1.0) * 0.5 * screen.width));
    int bottom = static_cast<int>(std::lround((1.0 - clip.y() / clip.w()) * 0.5 * screen.height));

    if (tag.mFighting)
        bottom = std::max(bottom, sMaxFontHeight + sBarHeight + 12);

    // Smaller further away, but always readable
    const float closeness = std::min(1.f, 500.f / std::max(1.f, distance));
    const int fontHeight = sMinFontHeight + static_cast<int>(std::lround((sMaxFontHeight - sMinFontHeight) * closeness));

    const int titleHeight = std::max(sMinFontHeight, fontHeight - 3);
    const auto setFontHeight = [] (Line& line, int textHeight)
    {
        for (MyGUI::TextBox* box : line.mBoxes)
        {
            if (box->getFontHeight() != textHeight)
                box->setFontHeight(textHeight);
        }
        return line.mText.empty() ? 0 : line.mBoxes.back()->getTextSize().width + 4;
    };
    const int barWidth = fontHeight * 5;
    const bool hasBar = tag.mFighting || (tag.mBar->getVisible() && stats.isDead());
    const int width = std::max({ setFontHeight(tag.mName, fontHeight), setFontHeight(tag.mTitle, titleHeight),
        hasBar ? barWidth : 0 });
    const int tagHeight = fontHeight + 2 + (hasBar ? sBarHeight + 1 : 0) + (tag.mTitle.mText.empty() ? 0 : titleHeight + 2);

    // Move up when it would cover the tag of someone else
    int free = bottom;
    for (size_t i = 0; i < mTaken.size(); ++i)
    {
        for (const MyGUI::IntRect& taken : mTaken)
        {
            if (x - width / 2 < taken.right && x + width / 2 > taken.left && free - tagHeight < taken.bottom && free > taken.top)
                free = taken.top - 1;
        }
    }
    tag.mPush += (bottom - free - tag.mPush) * std::min(1.f, 10.f * dt);
    bottom -= static_cast<int>(std::lround(tag.mPush));
    mTaken.emplace_back(x - width / 2, bottom - tagHeight, x + width / 2, bottom);

    // The title goes under the name
    const auto place = [&] (Line& line, int textHeight)
    {
        if (line.mText.empty())
        {
            setVisible(line, false);
            return;
        }

        static const int offsets[][2] = { {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {0, 0} };
        const MyGUI::IntSize size(line.mBoxes.back()->getTextSize().width + 4, textHeight + 2);
        bottom -= size.height;
        for (size_t i = 0; i < line.mBoxes.size(); ++i)
        {
            line.mBoxes[i]->setCoord(x - size.width / 2 + offsets[i][0], bottom + offsets[i][1], size.width, size.height);
            line.mBoxes[i]->setAlpha(tag.mAlpha);
        }
        setVisible(line, true);
    };

    if (hasBar)
    {
        const MWMechanics::DynamicStat<float>& health = stats.getHealth();
        const float actual = health.getModified() > 0.f
            ? std::min(1.f, std::max(0.f, health.getCurrent() / health.getModified())) : 0.f;
        if (tag.mHealth < 0.f)
            tag.mHealth = actual;
        tag.mHealth += (actual - tag.mHealth) * std::min(1.f, sBarSpeed * dt);
        if (std::abs(actual - tag.mHealth) < 0.002f)
            tag.mHealth = actual;

        const size_t progress = static_cast<size_t>(std::lround(tag.mHealth * sBarRange));
        if (tag.mBar->getProgressPosition() != progress)
            tag.mBar->setProgressPosition(progress);

        bottom -= sBarHeight;
        tag.mBar->setCoord(x - barWidth / 2, bottom, barWidth, sBarHeight);
        tag.mBar->setAlpha(tag.mAlpha);
        tag.mBar->setVisible(true);
        bottom -= 1;
    }
    else if (tag.mBar->getVisible())
        tag.mBar->setVisible(false);

    place(tag.mTitle, titleHeight);
    place(tag.mName, fontHeight);
    drawBubble(tag, x, bottom - 3, std::max(sMinFontHeight + 1, fontHeight - 2));
}

void mwmp::NameTags::drawBubble(Tag& tag, int x, int bottom, int fontHeight)
{
    Bubble& bubble = tag.mBubble;
    if (tag.mMessages.empty())
    {
        if (bubble.mRoot->getVisible())
            bubble.mRoot->setVisible(false);
        return;
    }

    std::string captions;
    float timeLeft = 0.f;
    for (const Message& message : tag.mMessages)
    {
        captions += message.mCaption + '\n';
        timeLeft = std::max(timeLeft, message.mTimeLeft);
    }

    if (captions != bubble.mCaptions || fontHeight != bubble.mFontHeight)
    {
        bubble.mCaptions = captions;
        bubble.mFontHeight = fontHeight;

        // Wrap at the widest size first, then shrink the box to the longest line
        int width = sTailWidth;
        for (size_t i = 0; i < bubble.mTexts.size(); ++i)
        {
            MyGUI::EditBox* text = bubble.mTexts[i];
            text->setVisible(i < tag.mMessages.size());
            if (i >= tag.mMessages.size())
                continue;
            text->setFontHeight(fontHeight);
            text->setSize(fontHeight * 16, 1024);
            text->setCaption(tag.mMessages[i].mCaption);
            for (const MyGUI::LineInfo& line : text->getSubWidgetText()->castType<MyGUI::EditText>()->getLineInfo())
                width = std::max(width, line.width + 4);
        }

        int top = sBubblePadding;
        for (size_t i = 0; i < bubble.mTexts.size(); ++i)
        {
            const bool isUsed = i < tag.mMessages.size();
            if (i > 0)
            {
                bubble.mDividers[i - 1]->setVisible(isUsed);
                if (isUsed)
                {
                    bubble.mDividers[i - 1]->setCoord(sBubblePadding, top + sDividerHeight / 2 - 1, width, 10);
                    top += sDividerHeight;
                }
            }
            if (isUsed)
            {
                const int height = bubble.mTexts[i]->getTextSize().height + 2;
                bubble.mTexts[i]->setCoord(sBubblePadding, top, width, height);
                top += height;
            }
        }

        const MyGUI::IntSize size(width + 2 * sBubblePadding, top + sBubblePadding);
        bubble.mRoot->setSize(size.width, size.height + sTailHeight - sTailOverlap);
        bubble.mBox->setSize(size);
        bubble.mTail->setPosition((size.width - sTailWidth) / 2, size.height - sTailOverlap);
    }

    const MyGUI::IntPoint position(x - bubble.mRoot->getWidth() / 2, std::max(4, bottom - bubble.mRoot->getHeight()));
    bubble.mRoot->setPosition(position);
    bubble.mRoot->setAlpha(tag.mAlpha * std::min(1.f, timeLeft / sMessageFadeTime));
    if (!bubble.mRoot->getVisible())
        bubble.mRoot->setVisible(true);
    mTaken.emplace_back(position.left, position.top, position.left + bubble.mRoot->getWidth(),
        position.top + bubble.mRoot->getHeight());
}
