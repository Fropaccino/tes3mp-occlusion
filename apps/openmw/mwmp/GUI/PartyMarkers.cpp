#include "PartyMarkers.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <sstream>

#include <MyGUI_Gui.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_LayerManager.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_TextBox.h>
#include <MyGUI_TextIterator.h>

#include <osg/Camera>
#include <osg/Image>
#include <osg/Texture2D>

#include <components/esm/loadcell.hpp>
#include <components/esm/loadmgef.hpp>
#include <components/esm/loadmisc.hpp>
#include <components/misc/stringops.hpp>
#include <components/myguiplatform/myguitexture.hpp>
#include <components/sceneutil/positionattitudetransform.hpp>
#include <components/settings/settings.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/mechanicsmanager.hpp"
#include "../../mwbase/windowmanager.hpp"
#include "../../mwbase/world.hpp"

#include "../../mwmechanics/creaturestats.hpp"

#include "../../mwworld/cellstore.hpp"
#include "../../mwworld/class.hpp"
#include "../../mwworld/esmstore.hpp"

#include "../CellController.hpp"
#include "../DedicatedPlayer.hpp"
#include "../LocalPlayer.hpp"
#include "../Main.hpp"
#include "../Networking.hpp"
#include "../PlayerList.hpp"

namespace
{
    const std::string sMembersRecord = "mt_partypos";
    const std::string sPingsRecord = "mt_ping";

    const float sUnitsPerMetre = 70.f;
    const float sCheckInterval = 0.1f;
    const float sSightInterval = 0.2f;
    const float sJump = 1000.f;                 // a member who moved further than this at once teleported
    const float sNearby = 700.f;                // members beside or behind the player get no marker at the screen's edge
    const float sGapAboveHead = 22.f;

    const float sPingRange = 20000.f;
    const float sPingCooldown = 0.5f;
    const float sAimHelp = 0.03f;               // of the screen's height: an actor this close to the middle is meant
    const float sSpotTime = 12.f;
    const float sActorTime = 20.f;
    const float sFadeTime = 1.f;
    const float sGrowTime = 0.25f;

    const int sFontHeight = 16;
    const int sMemberIconSize = 24;
    const int sPingIconSize = 34;
    const int sEdgeX = 90;                      // markers of things out of view stay this far from the screen's edges
    const int sEdgeTop = 50;
    const int sEdgeBottom = 110;

    const MyGUI::Colour sTextColour(0.875f, 0.788f, 0.624f);   // the sand color of the game's own menus
    const MyGUI::Colour sAlarmColour(0.90f, 0.42f, 0.30f);

    std::string distanceText(float distance)
    {
        return std::to_string(std::max(1, static_cast<int>(std::lround(distance / sUnitsPerMetre)))) + " m";
    }

    /// The worldspace or interior the player is in
    std::string currentSpace()
    {
        const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
        return player.isInCell() ? player.getCell()->getCell()->mCellId.mWorldspace : std::string();
    }

    bool isHidden(const MWWorld::Ptr& actor)
    {
        const MWMechanics::MagicEffects& effects = actor.getClass().getCreatureStats(actor).getMagicEffects();
        return effects.get(ESM::MagicEffect::Invisibility).getMagnitude() > 0.f
            || effects.get(ESM::MagicEffect::Chameleon).getMagnitude() >= 75.f;
    }

    osg::Vec3f getTop(const MWWorld::Ptr& actor)
    {
        osg::Vec3f position = actor.getRefData().getBaseNode()
            ? osg::Vec3f(actor.getRefData().getBaseNode()->getPosition()) : actor.getRefData().getPosition().asVec3();
        position.z() += 2.f * MWBase::Environment::get().getWorld()->getHalfExtents(actor).z();
        return position;
    }

    std::string readRecord(const std::string& id)
    {
        const ESM::Miscellaneous* record = MWBase::Environment::get().getWorld()->getStore()
            .get<ESM::Miscellaneous>().search(id);
        return record ? record->mName : std::string();
    }

    mwmp::DedicatedPlayer* findPlayer(const std::string& name)
    {
        mwmp::DedicatedPlayer* found = nullptr;
        mwmp::PlayerList::forEach([&] (const RakNet::RakNetGUID&, mwmp::DedicatedPlayer& player)
        {
            if (Misc::StringUtils::ciEqual(player.npc.mName, name))
                found = &player;
        });
        return found;
    }

    /// The other player's actor if this game shows it, otherwise an empty Ptr
    MWWorld::Ptr findActor(const std::string& name)
    {
        mwmp::DedicatedPlayer* player = findPlayer(name);
        if (!player || !mwmp::Main::get().getCellController()->isActiveWorldCell(player->cell))
            return MWWorld::Ptr();
        const MWWorld::Ptr ptr = player->getPtr();
        if (ptr.isEmpty() || !ptr.getRefData().isEnabled() || !ptr.getRefData().getBaseNode())
            return MWWorld::Ptr();
        return ptr;
    }

    /// A gem in a bronze setting, lit from the upper left. The shape is the distance to its edge, negative inside,
    /// with x and y from -1 to 1 and y pointing down the screen.
    osg::ref_ptr<osg::Texture2D> createIcon(const std::function<float(float, float)>& shape, const osg::Vec3f& gemColour)
    {
        const int size = 64;
        const float frame = 0.2f;
        const float outline = 0.1f;
        const osg::Vec3f bronze(0.70f, 0.55f, 0.32f);
        const auto clamp = [] (float value) { return std::min(1.f, std::max(0.f, value)); };

        osg::ref_ptr<osg::Image> image = new osg::Image;
        image->allocateImage(size, size, 1, GL_RGBA, GL_UNSIGNED_BYTE);
        for (int row = 0; row < size; ++row)
        {
            for (int column = 0; column < size; ++column)
            {
                const float x = (column + 0.5f) / size * 2.f - 1.f;
                const float y = (row + 0.5f) / size * 2.f - 1.f;
                const float distance = shape(x, y);
                const auto cover = [&] (float edge) { return clamp((edge - distance) * size / 2.f + 0.5f); };

                const float step = 1.f / size;
                const float slopeX = (shape(x + step, y) - shape(x - step, y)) / (2.f * step);
                const float slopeY = (shape(x, y + step) - shape(x, y - step)) / (2.f * step);
                const float light = std::min(1.f, std::max(-1.f, -(slopeX * 0.6f + slopeY * 0.8f)));

                // The frame is rounded, so its inner half faces the other way
                const osg::Vec3f metal = bronze * (1.f + 0.55f * light * (-distance < frame / 2.f ? 1.f : -0.6f));
                const osg::Vec3f gem = gemColour * (0.72f + 0.45f * light + 0.25f * clamp(-(x + y)));
                const float inside = cover(-frame);
                const float groove = clamp(1.f - std::abs(distance + frame) * size / 4.f);
                const osg::Vec3f colour = (metal * (1.f - inside) + gem * inside) * (1.f - 0.6f * groove) * cover(0.f);

                unsigned char* pixel = image->data(column, size - 1 - row); // OpenGL's first row is the bottom one
                for (int i = 0; i < 3; ++i)
                    pixel[i] = static_cast<unsigned char>(std::lround(255.f * clamp(colour[i])));
                pixel[3] = static_cast<unsigned char>(std::lround(255.f * std::max(cover(0.f), 0.8f * cover(outline))));
            }
        }
        osg::ref_ptr<osg::Texture2D> texture = new osg::Texture2D(image);
        texture->setResizeNonPowerOfTwoHint(false);
        texture->setFilter(osg::Texture::MIN_FILTER, osg::Texture::LINEAR_MIPMAP_LINEAR);
        texture->setFilter(osg::Texture::MAG_FILTER, osg::Texture::LINEAR);
        texture->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
        texture->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
        return texture;
    }
}

mwmp::PartyMarkers::PartyMarkers()
    : mEnabled(Settings::Manager::getBool("enabled", "Party Markers"))
    , mNameTagDistance(Settings::Manager::getBool("enabled", "Name Tags")
        ? Settings::Manager::getFloat("max distance", "Name Tags") : 0.f)
{
}

mwmp::PartyMarkers::~PartyMarkers()
{
    for (auto& entry : mMembers)
        destroy(entry.second.mWidgets);
    for (Ping& ping : mPings)
        destroy(ping.mWidgets);
}

void mwmp::PartyMarkers::createIcons()
{
    if (mIcons[0])
        return;
    const auto diamond = [] (float x, float y) { return (std::abs(x) * 1.25f + std::abs(y) - 0.86f) / 1.6f; };
    const auto circle = [] (float x, float y) { return std::sqrt(x * x + y * y) - 0.84f; };
    const auto arrow = [] (float x, float y) { return std::max(-0.78f - y, 0.86f * std::abs(x) + 0.5f * y - 0.42f); };
    const auto create = [&] (Icon icon, const std::function<float(float, float)>& shape, const osg::Vec3f& colour)
        { mIcons[icon].reset(new osgMyGUI::OSGTexture(createIcon(shape, colour).get())); };
    // A diamond for people, a disc for places and things, an arrow pointing down at enemies
    create(Icon_Member, diamond, osg::Vec3f(0.35f, 0.62f, 0.32f));
    create(Icon_MemberDown, diamond, osg::Vec3f(0.72f, 0.16f, 0.10f));
    create(Icon_Spot, circle, osg::Vec3f(0.90f, 0.66f, 0.22f));
    create(Icon_Thing, circle, osg::Vec3f(0.30f, 0.50f, 0.72f));
    create(Icon_Enemy, arrow, osg::Vec3f(0.72f, 0.16f, 0.10f));
}

void mwmp::PartyMarkers::createWidgets(Widgets& widgets)
{
    createIcons();

    // Below everything else, including the loading screen
    const std::string layer = MyGUI::LayerManager::getInstance().isExist("NameTags") ? "NameTags" : "Scene";
    widgets.mIcon = MyGUI::Gui::getInstance().createWidget<MyGUI::ImageBox>("ImageBox",
        MyGUI::IntCoord(0, 0, 16, 16), MyGUI::Align::Default, layer);
    widgets.mIcon->setNeedMouseFocus(false);
    widgets.mIcon->setVisible(false);
    for (MyGUI::TextBox*& box : widgets.mText)
    {
        box = MyGUI::Gui::getInstance().createWidget<MyGUI::TextBox>("SandText",
            MyGUI::IntCoord(0, 0, 16, 16), MyGUI::Align::Default, layer);
        box->setNeedMouseFocus(false);
        box->setTextAlign(MyGUI::Align::Center);
        box->setTextColour(MyGUI::Colour::Black);
        box->setFontHeight(sFontHeight);
        box->setVisible(false);
    }
}

void mwmp::PartyMarkers::hide(Widgets& widgets)
{
    if (!widgets.mIcon || !widgets.mIcon->getVisible())
        return;
    widgets.mIcon->setVisible(false);
    for (MyGUI::TextBox* box : widgets.mText)
        box->setVisible(false);
}

void mwmp::PartyMarkers::destroy(Widgets& widgets)
{
    if (!widgets.mIcon)
        return;
    widgets.mIcon->setRenderItemTexture(nullptr);
    MyGUI::Gui::getInstance().destroyWidget(widgets.mIcon);
    for (MyGUI::TextBox* box : widgets.mText)
        MyGUI::Gui::getInstance().destroyWidget(box);
    widgets = Widgets();
}

void mwmp::PartyMarkers::place(Widgets& widgets, const osg::Vec3f& position, const osg::Camera& camera, Icon icon,
    int iconSize, const MyGUI::Colour& colour, const std::string& caption, float alpha, bool atEdge)
{
    const osg::Vec4d clip = osg::Vec4d(osg::Vec3d(position), 1.0) * camera.getViewMatrix() * camera.getProjectionMatrix();
    const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();

    // From the middle of the screen, y pointing down
    const double w = std::max(1.0, std::abs(clip.w()));
    double x = clip.x() / w * 0.5 * screen.width;
    double y = -clip.y() / w * 0.5 * screen.height;

    const double left = -0.5 * screen.width + sEdgeX;
    const double right = -left;
    const double top = -0.5 * screen.height + sEdgeTop;
    const double bottom = 0.5 * screen.height - sEdgeBottom;
    const bool inView = clip.w() > 1.0 && std::abs(x) <= 0.5 * screen.width && std::abs(y) <= 0.5 * screen.height;
    if (!inView)
    {
        if (!atEdge)
        {
            hide(widgets);
            return;
        }
        // Behind the player: turning around is always quickest to the left or right
        if (clip.w() <= 1.0)
        {
            y = bottom;
            if (std::abs(x) < 1.0)
                x = 1.0;
            x = x < 0.0 ? left : right;
        }
        else
        {
            // On the line from the middle of the screen to where it is
            double scale = 1.0;
            if (x < left) scale = std::min(scale, left / x);
            if (x > right) scale = std::min(scale, right / x);
            if (y < top) scale = std::min(scale, top / y);
            if (y > bottom) scale = std::min(scale, bottom / y);
            x *= scale;
            y *= scale;
        }
    }

    if (!widgets.mIcon)
        createWidgets(widgets);

    const int centreX = static_cast<int>(std::lround(x + 0.5 * screen.width));
    const int bottomY = static_cast<int>(std::lround(y + 0.5 * screen.height));

    widgets.mIcon->setCoord(centreX - iconSize / 2, bottomY - iconSize, iconSize, iconSize);
    if (!widgets.mIcon->getVisible())
    {
        widgets.mIcon->setVisible(true);
        for (MyGUI::TextBox* box : widgets.mText)
            box->setVisible(true);
    }
    if (widgets.mShownIcon != icon)
    {
        widgets.mShownIcon = icon;
        widgets.mIcon->setRenderItemTexture(mIcons[icon].get());
        widgets.mIcon->getSubWidgetMain()->_setUVSet(MyGUI::FloatRect(0.f, 0.f, 1.f, 1.f));
    }
    widgets.mIcon->setAlpha(alpha);

    if (widgets.mCaption != caption)
    {
        widgets.mCaption = caption;
        for (MyGUI::TextBox* box : widgets.mText)
            box->setCaption(MyGUI::TextIterator::toTagsString(caption));
    }
    static const int offsets[][2] = { {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {0, 0} };
    const MyGUI::IntSize size(widgets.mText.back()->getTextSize().width + 4, sFontHeight + 2);
    // Long names stay on the screen
    const int textX = std::max(4, std::min(screen.width - size.width - 4, centreX - size.width / 2));
    for (size_t i = 0; i < widgets.mText.size(); ++i)
    {
        widgets.mText[i]->setCoord(textX + offsets[i][0], bottomY - iconSize - size.height + offsets[i][1], size.width, size.height);
        widgets.mText[i]->setAlpha(alpha);
    }
    widgets.mText.back()->setTextColour(colour);
}

void mwmp::PartyMarkers::readMembers()
{
    const std::string text = readRecord(sMembersRecord);
    if (text == mMembersText)
        return;
    mMembersText = text;

    std::map<std::string, Member> members;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line))
    {
        int x, y, z, inside, down, nameStart = 0;
        if (std::sscanf(line.c_str(), "%d,%d,%d,%d,%d,%n", &x, &y, &z, &inside, &down, &nameStart) != 5
            || nameStart <= 0 || static_cast<size_t>(nameStart) >= line.size())
            continue;

        const std::string name = line.substr(nameStart);
        const auto known = mMembers.find(name);
        Member& member = members[name];
        const bool isNew = known == mMembers.end();
        if (!isNew)
        {
            member = known->second;
            mMembers.erase(known);
        }
        member.mName = name;
        member.mTarget = osg::Vec3f(x, y, z);
        member.mInside = inside != 0;
        member.mDown = down != 0;
        if (isNew || (member.mTarget - member.mShown).length() > sJump)
            member.mShown = member.mTarget;
    }
    for (auto& entry : mMembers)
        destroy(entry.second.mWidgets);
    mMembers.swap(members);
}

void mwmp::PartyMarkers::readPings()
{
    const std::string text = readRecord(sPingsRecord);
    if (text == mPingsText)
        return;
    mPingsText = text;

    int highest = mLastPing;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line))
    {
        Ping ping;
        int x, y, z, textStart = 0;
        if (std::sscanf(line.c_str(), "%d,%d,%d,%d,%d,%d,%d,%n", &ping.mNumber, &x, &y, &z, &ping.mKind,
                &ping.mRefNum, &ping.mMpNum, &textStart) != 7 || textStart <= 0)
            continue;
        const size_t separator = line.find('|', textStart);
        if (ping.mNumber <= mLastPing || separator == std::string::npos || ping.mKind < 0 || ping.mKind >= Kind_Count)
            continue;
        ping.mPosition = osg::Vec3f(x, y, z);
        ping.mFrom = line.substr(textStart, separator - textStart);
        ping.mLabel = line.substr(separator + 1);
        ping.mSpace = currentSpace();
        highest = std::max(highest, ping.mNumber);

        // Everyone has one ping at a time
        for (auto it = mPings.begin(); it != mPings.end();)
        {
            if (it->mFrom == ping.mFrom)
            {
                destroy(it->mWidgets);
                it = mPings.erase(it);
            }
            else
                ++it;
        }
        mPings.push_back(ping);

        MWBase::Environment::get().getWindowManager()->playSound("Menu Click", 1.f, 1.2f);
        mTimeToSecondSound = 0.12f;
    }
    mLastPing = highest;
}

void mwmp::PartyMarkers::sendPing(const osg::Camera& camera)
{
    MWBase::World* world = MWBase::Environment::get().getWorld();
    const MWWorld::Ptr player = world->getPlayerPtr();

    MWWorld::Ptr object;
    osg::Vec3f point;
    const bool hit = world->castCameraRay(sPingRange, object, point);
    const osg::Vec3d eye = osg::Matrixd::inverse(camera.getViewMatrix()).getTrans();
    const float hitDistance = hit ? static_cast<float>((osg::Vec3d(point) - eye).length()) : sPingRange;

    if (!object.isEmpty() && object.getClass().isActor() && isHidden(object))
        object = MWWorld::Ptr();

    // Actors are hard to hit from afar, so take the one closest to the middle of the screen if it's in plain view
    if (object.isEmpty() || !object.getClass().isActor())
    {
        const osg::Matrixd viewProjection = camera.getViewMatrix() * camera.getProjectionMatrix();
        const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();
        const double aspect = static_cast<double>(screen.width) / std::max(1, screen.height);
        std::vector<MWWorld::Ptr> actors;
        MWBase::Environment::get().getMechanicsManager()->getActorsInRange(
            player.getRefData().getPosition().asVec3(), sPingRange, actors);

        double best = 2.0 * sAimHelp;
        for (const MWWorld::Ptr& actor : actors)
        {
            if (actor == player || !actor.getRefData().isEnabled() || !actor.getRefData().getBaseNode()
                || actor.getClass().getCreatureStats(actor).isDead() || isHidden(actor))
                continue;
            const osg::Vec3f top = getTop(actor);
            osg::Vec3f middle = top;
            middle.z() = (top.z() + static_cast<float>(actor.getRefData().getBaseNode()->getPosition().z())) * 0.5f;
            if ((osg::Vec3d(middle) - eye).length() > hitDistance + 200.0)
                continue;
            const osg::Vec4d clip = osg::Vec4d(osg::Vec3d(middle), 1.0) * viewProjection;
            if (clip.w() <= 1.0)
                continue;
            const double offX = clip.x() / clip.w() * aspect;
            const double offY = clip.y() / clip.w();
            const double off = std::sqrt(offX * offX + offY * offY);
            if (off < best && world->getLOS(player, actor))
            {
                best = off;
                object = actor;
            }
        }
    }

    if (!hit && object.isEmpty())
        return; // the sky

    int kind = Kind_Spot;
    int refNum = 0;
    int mpNum = 0;
    std::string label;
    if (!object.isEmpty())
    {
        label = object.getClass().getName(object);
        if (object.getClass().isActor())
        {
            const DedicatedPlayer* other = PlayerList::getPlayer(object);
            const MWMechanics::CreatureStats& stats = object.getClass().getCreatureStats(object);
            point = getTop(object);
            if (stats.isDead())
                kind = Kind_Object;
            else if (other)
            {
                // A player disguised as a creature under its name isn't given away
                kind = !other->creatureRefId.empty() && other->displayCreatureName ? Kind_Spot : Kind_Player;
            }
            else
            {
                kind = stats.getAiSequence().isInCombat()
                    || MWBase::Environment::get().getMechanicsManager()->isAggressive(object, player) ? Kind_Enemy : Kind_Actor;
                refNum = object.getCellRef().getRefNum().mIndex;
                mpNum = object.getCellRef().getMpNum();
            }
        }
        else if (!label.empty())
            kind = Kind_Object;
    }

    std::ostringstream data;
    data << std::lround(point.x()) << ',' << std::lround(point.y()) << ',' << std::lround(point.z()) << ','
        << kind << ',' << refNum << ',' << mpNum << ',' << label;

    // The server gets it like the answer to a dialog. A real dialog may still be waiting for its answer, so put it back.
    LocalPlayer* localPlayer = Main::get().getLocalPlayer();
    const BasePlayer::GUIMessageBox before = localPlayer->guiMessageBox;
    localPlayer->guiMessageBox = BasePlayer::GUIMessageBox();
    localPlayer->guiMessageBox.id = sPingGuiId;
    localPlayer->guiMessageBox.type = BasePlayer::GUIMessageBox::MessageBox;
    localPlayer->guiMessageBox.data = data.str();
    PlayerPacket* playerPacket = Main::get().getNetworking()->getPlayerPacket(ID_GUI_MESSAGEBOX);
    playerPacket->setPlayer(localPlayer);
    playerPacket->Send();
    localPlayer->guiMessageBox = before;
}

void mwmp::PartyMarkers::updateMember(Member& member, const osg::Camera& camera, float dt)
{
    MWBase::World* world = MWBase::Environment::get().getWorld();
    const MWWorld::Ptr player = world->getPlayerPtr();
    const MWWorld::Ptr actor = member.mInside ? MWWorld::Ptr() : findActor(member.mName);

    osg::Vec3f position;
    if (!actor.isEmpty())
    {
        // This game knows better than the server where they are
        position = getTop(actor);
        member.mShown = actor.getRefData().getPosition().asVec3();
    }
    else
    {
        member.mShown += (member.mTarget - member.mShown) * std::min(1.f, 3.f * dt);
        position = member.mShown;
        position.z() += 130.f;
    }
    position.z() += sGapAboveHead;

    const float distance = (member.mShown - player.getRefData().getPosition().asVec3()).length();

    member.mTimeToCheck -= dt;
    if (member.mTimeToCheck <= 0.f)
    {
        member.mTimeToCheck = sSightInterval;
        // Their name fades out over the last fifth of its range, see NameTags
        const float range = 0.85f * std::min(mNameTagDistance, 0.7f * Settings::Manager::getFloat("viewing distance", "Camera"));
        member.mTagVisible = !actor.isEmpty() && distance < range && !isHidden(actor) && world->getLOS(player, actor);
    }

    if (member.mTagVisible && !member.mDown)
    {
        // Only for when they are out of view
        const osg::Vec4d clip = osg::Vec4d(osg::Vec3d(position), 1.0) * camera.getViewMatrix() * camera.getProjectionMatrix();
        if (clip.w() > 1.0 && std::abs(clip.x()) <= clip.w() && std::abs(clip.y()) <= clip.w())
        {
            hide(member.mWidgets);
            return;
        }
    }

    std::string caption = member.mName + "  " + distanceText(distance);
    if (member.mDown)
        caption += "  (down)";
    else if (member.mInside)
        caption += "  (inside)";
    place(member.mWidgets, position, camera, member.mDown ? Icon_MemberDown : Icon_Member, sMemberIconSize,
        member.mDown ? sAlarmColour : sTextColour, caption, 0.9f, distance > sNearby || member.mDown);
}

bool mwmp::PartyMarkers::updatePing(Ping& ping, const osg::Camera& camera, float dt)
{
    const bool isActor = ping.mKind == Kind_Enemy || ping.mKind == Kind_Actor || ping.mKind == Kind_Player;
    const float duration = isActor ? sActorTime : sSpotTime;
    ping.mAge += dt;
    if (ping.mAge >= duration || ping.mSpace != currentSpace())
        return false;

    // Follow who was pinged as long as this game shows them
    if (ping.mKind == Kind_Player)
    {
        const MWWorld::Ptr actor = findActor(ping.mLabel);
        if (!actor.isEmpty())
            ping.mPosition = getTop(actor);
    }
    else if (isActor)
    {
        std::vector<MWWorld::Ptr> actors;
        MWBase::Environment::get().getMechanicsManager()->getActorsInRange(ping.mPosition, 3000.f, actors);
        for (const MWWorld::Ptr& actor : actors)
        {
            if (static_cast<int>(actor.getCellRef().getRefNum().mIndex) != ping.mRefNum
                || static_cast<int>(actor.getCellRef().getMpNum()) != ping.mMpNum
                || PlayerList::isDedicatedPlayer(actor) || actor == MWBase::Environment::get().getWorld()->getPlayerPtr())
                continue;
            if (actor.getClass().getCreatureStats(actor).isDead())
                return false;
            ping.mPosition = getTop(actor);
            break;
        }
    }

    osg::Vec3f position = ping.mPosition;
    if (isActor)
        position.z() += sGapAboveHead + (ping.mKind == Kind_Player ? 30.f : 0.f);

    const float distance = (ping.mPosition
        - MWBase::Environment::get().getWorld()->getPlayerPtr().getRefData().getPosition().asVec3()).length();

    std::string caption = ping.mFrom + ": ";
    if (!ping.mLabel.empty())
        caption += ping.mLabel + "  ";
    caption += distanceText(distance);

    const Icon icon = ping.mKind == Kind_Enemy ? Icon_Enemy : ping.mKind == Kind_Spot ? Icon_Spot : Icon_Thing;
    const MyGUI::Colour& colour = ping.mKind == Kind_Enemy ? sAlarmColour : sTextColour;

    // Starts big to catch the eye
    const float grow = std::max(0.f, 1.f - ping.mAge / sGrowTime);
    const int size = sPingIconSize + static_cast<int>(std::lround(sPingIconSize * 1.5f * grow));
    const float alpha = std::min(1.f, (duration - ping.mAge) / sFadeTime);
    place(ping.mWidgets, position, camera, icon, size, colour, caption, alpha, true);
    return true;
}

void mwmp::PartyMarkers::update(const osg::Camera& camera, float dt)
{
    const bool pingRequested = mPingRequested;
    mPingRequested = false;
    if (!mEnabled)
        return;

    mTimeToNextPing -= dt;
    if (pingRequested && mTimeToNextPing <= 0.f)
    {
        mTimeToNextPing = sPingCooldown;
        sendPing(camera);
    }

    if (mTimeToSecondSound > 0.f)
    {
        mTimeToSecondSound -= dt;
        if (mTimeToSecondSound <= 0.f)
            MWBase::Environment::get().getWindowManager()->playSound("Menu Click", 1.f, 1.6f);
    }

    mTimeToCheck -= dt;
    if (mTimeToCheck <= 0.f)
    {
        mTimeToCheck = sCheckInterval;
        readMembers();
        readPings();
    }

    if (mMembers.empty() && mPings.empty())
        return;

    const bool hudEnabled = MWBase::Environment::get().getWindowManager()->isHudEnabled();
    for (auto& entry : mMembers)
    {
        if (hudEnabled)
            updateMember(entry.second, camera, dt);
        else
            hide(entry.second.mWidgets);
    }
    for (auto it = mPings.begin(); it != mPings.end();)
    {
        if (!updatePing(*it, camera, dt))
        {
            destroy(it->mWidgets);
            it = mPings.erase(it);
            continue;
        }
        if (!hudEnabled)
            hide(it->mWidgets);
        ++it;
    }
}
