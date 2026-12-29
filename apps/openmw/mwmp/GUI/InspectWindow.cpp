#include "InspectWindow.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

#include <osg/Group>
#include <osg/PositionAttitudeTransform>
#include <osg/Texture2D>

#include <MyGUI_Button.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_TextBox.h>
#include <MyGUI_TextIterator.h>
#include <MyGUI_Window.h>

#include <components/misc/stringops.hpp>
#include <components/myguiplatform/myguitexture.hpp>
#include <components/openmw-mp/TimedLog.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/windowmanager.hpp"
#include "../../mwbase/world.hpp"

#include "../../mwgui/itemview.hpp"
#include "../../mwgui/widgets.hpp"

#include "../../mwmechanics/creaturestats.hpp"

#include "../../mwrender/characterpreview.hpp"

#include "../../mwworld/class.hpp"
#include "../../mwworld/esmstore.hpp"
#include "../../mwworld/inventorystore.hpp"
#include "../../mwworld/localscripts.hpp"
#include "../../mwworld/manualref.hpp"

#include "../DedicatedPlayer.hpp"
#include "../GUIController.hpp"
#include "../LocalPlayer.hpp"
#include "../Main.hpp"
#include "../PlayerList.hpp"

#include "ServerItems.hpp"
#include "WrapText.hpp"

namespace mwmp
{
    /// The picture of the inventory window, which can also turn
    class InspectPreview : public MWRender::InventoryPreview
    {
    public:
        using InventoryPreview::InventoryPreview;

        void setAngle(float radians)
        {
            mNode->setAttitude(osg::Quat(radians, osg::Vec3f(0.f, 0.f, 1.f)));
            redraw();
        }
    };
}

namespace
{
    const int sWidth = 700;
    const int sHeight = 540;
    const int sDetailsTop = 80;
    const int sScreenMargin = 20;
    const float sUpdateInterval = 0.5f;
    const float sRadiansPerPixel = 0.012f;
    const size_t sMaxAboutLines = 4;

    /// The name of a race or class, or the ID itself when it's something else
    template <class T>
    std::string getRecordName(const std::string& id)
    {
        const T* record = MWBase::Environment::get().getWorld()->getStore().get<T>().search(id);
        return MyGUI::TextIterator::toTagsString(record ? record->mName : id).asUTF8();
    }
}

mwmp::InspectWindow::InspectWindow(osg::Group* sceneRoot)
    : WindowModal("tes3mp_inspect.layout")
    , mSceneRoot(sceneRoot)
{
    getWidget(mPicture, "Picture");
    getWidget(mNoPicture, "NoPicture");
    getWidget(mName, "Name");
    getWidget(mTitle, "Title");
    getWidget(mLine, "Line");
    getWidget(mFaction, "Faction");
    getWidget(mDetails, "Details");
    getWidget(mBars[0], "Health");
    getWidget(mBars[1], "Magicka");
    getWidget(mBars[2], "Fatigue");
    MWBase::WindowManager* windowManager = MWBase::Environment::get().getWindowManager();
    mBars[0]->setTitle(windowManager->getGameSettingString("sHealth", "Health"));
    mBars[1]->setTitle(windowManager->getGameSettingString("sMagic", "Magicka"));
    mBars[2]->setTitle(windowManager->getGameSettingString("sFatigue", "Fatigue"));
    getWidget(mGearView, "Gear");
    mGearModel = new ServerItemModel;
    mGearView->setModel(mGearModel);
    getWidget(mColumns[0], "LeftNames");
    getWidget(mValues[0], "LeftValues");
    getWidget(mColumns[1], "RightNames");
    getWidget(mValues[1], "RightValues");
    getWidget(mAbout, "About");

    mPicture->eventMouseButtonPressed += MyGUI::newDelegate(this, &InspectWindow::onPicturePressed);
    mPicture->eventMouseDrag += MyGUI::newDelegate(this, &InspectWindow::onPictureDragged);
    MyGUI::Button* closeButton;
    getWidget(closeButton, "CloseButton");
    closeButton->eventMouseButtonClick += MyGUI::newDelegate(this, &InspectWindow::onCloseClicked);
}

mwmp::InspectWindow::~InspectWindow() = default;

void mwmp::InspectWindow::show(const std::string& label, const std::string& data)
{
    std::map<std::string, std::string> values = readValues(label);
    mPlayerName = values["player"];
    mIsSelf = values["self"] == "1";
    const std::string name = MyGUI::TextIterator::toTagsString(mPlayerName).asUTF8();
    mMainWidget->castType<MyGUI::Window>()->setCaption(name);
    mName->setCaption(name);

    // Without a title or a faction the lines below move up
    int top = mName->getBottom();
    const auto place = [&] (MyGUI::TextBox* widget, const std::string& text)
    {
        widget->setVisible(!text.empty());
        widget->setCaption(text);
        widget->setPosition(widget->getLeft(), top);
        if (!text.empty())
            top += widget->getHeight();
    };
    place(mTitle, values["title"]);
    place(mLine, "Level " + values["level"] + " " + getRecordName<ESM::Race>(values["race"]) + " "
        + getRecordName<ESM::Class>(values["class"]));

    // A long list of factions gets more lines, and the window grows with it
    const int lineHeight = mFaction->getFontHeight();
    const int room = std::max(0, MyGUI::RenderManager::getInstance().getViewSize().height - sScreenMargin - sHeight);
    const size_t maxLines = std::max(1, (sDetailsTop + room - top) / lineHeight);
    std::vector<std::string> factions = splitText(wrapText(mFaction, values["faction"], mFaction->getWidth()), '\n');
    mFaction->clearUserStrings();
    if (factions.size() > maxLines)
    {
        factions.resize(maxLines);
        factions.back() += "...";
        mFaction->setUserString("ToolTipType", "Layout");
        mFaction->setUserString("ToolTipLayout", "TextToolTip");
        mFaction->setUserString("Caption_Text", values["faction"]);
    }
    std::string factionText;
    for (const std::string& line : factions)
        factionText += (factionText.empty() ? "" : "\n") + line;
    mFaction->setSize(mFaction->getWidth(), std::max(mLine->getHeight(), static_cast<int>(factions.size()) * lineHeight));
    place(mFaction, factionText);
    mExtraHeight = std::max(0, top - sDetailsTop);
    mDetails->setPosition(mDetails->getLeft(), sDetailsTop + mExtraHeight);

    std::string names[2], amounts[2];
    for (const std::string& row : splitText(data, '\n'))
    {
        std::vector<std::string> fields = splitText(row, '\t');
        fields.resize(3);
        const int column = fields[0] == "r" ? 1 : 0;
        names[column] += (fields[2].empty() ? "#F2D58A" : "#CAA560") + fields[1] + "\n";
        amounts[column] += fields[2] + "\n";
    }
    for (int i = 0; i < 2; ++i)
    {
        mColumns[i]->setCaption(names[i]);
        mValues[i]->setCaption(amounts[i]);
    }

    std::vector<std::string> about = splitText(wrapText(mAbout, values["about"], mAbout->getWidth()), '\n');
    if (about.size() > sMaxAboutLines)
    {
        about.resize(sMaxAboutLines);
        about.back() += "...";
    }
    std::string aboutText;
    for (const std::string& line : about)
        aboutText += line + "\n";
    mAbout->setCaption(aboutText);

    mGear.clear();
    mAngle = 0.f;
    mTimeToUpdate = sUpdateInterval;
    mPicture->setVisible(false);
    mNoPicture->setVisible(true);
    mGearModel->setItems({});
    mGearView->update();
    MWWorld::Ptr ptr;
    const BasePlayer* player = findPlayer(ptr);
    for (MWGui::Widgets::MWDynamicStat* bar : mBars)
        bar->setVisible(player != nullptr);

    placeWindow();
    if (player)
    {
        updateBars(ptr);
        updateGear(*player, ptr);
    }
    if (!isVisible())
        setVisible(true);
}

const mwmp::BasePlayer* mwmp::InspectWindow::findPlayer(MWWorld::Ptr& ptr) const
{
    if (mIsSelf)
    {
        ptr = MWBase::Environment::get().getWorld()->getPlayerPtr();
        return Main::get().getLocalPlayer();
    }

    const DedicatedPlayer* found = nullptr;
    PlayerList::forEach([&] (const RakNet::RakNetGUID& /*guid*/, DedicatedPlayer& player)
    {
        if (player.getRef() && Misc::StringUtils::ciEqual(player.npc.mName, mPlayerName)
            && player.getPtr().getTypeName() == typeid(ESM::NPC).name())
        {
            found = &player;
            ptr = player.getPtr();
        }
    });
    return found;
}

void mwmp::InspectWindow::updateBars(const MWWorld::Ptr& ptr)
{
    const MWMechanics::CreatureStats& stats = ptr.getClass().getCreatureStats(ptr);
    for (int i = 0; i < 3; ++i)
    {
        const MWMechanics::DynamicStat<float>& stat = stats.getDynamic(i);
        const int most = static_cast<int>(stat.getModified());
        int current = static_cast<int>(std::ceil(stat.getCurrent()));
        // Rounded up so that someone with a bit of health left doesn't show 0, but a full bar isn't 144 of 143
        if (stat.getCurrent() <= stat.getModified())
            current = std::min(current, most);
        mBars[i]->setValue(current, most);
    }
}

void mwmp::InspectWindow::updateGear(const BasePlayer& player, const MWWorld::Ptr& playerPtr)
{
    const ESM::NPC& npc = *playerPtr.get<ESM::NPC>()->mBase;
    std::string gear = npc.mRace + "|" + npc.mHead + "|" + npc.mHair;
    for (const Item& item : player.equipmentItems)
        gear += "\n" + item.refId + "|" + std::to_string(item.count);
    if (gear == mGear)
        return;
    mGear = gear;

    MWBase::World* world = MWBase::Environment::get().getWorld();
    std::unique_ptr<MWWorld::ManualRef> character(new MWWorld::ManualRef(world->getStore(), npc.mId));
    const MWWorld::Ptr ptr = character->getPtr();
    MWWorld::InventoryStore& store = ptr.getClass().getInventoryStore(ptr);
    store.clear();

    std::vector<ServerItem> items;
    for (int slot = 0; slot < MWWorld::InventoryStore::Slots; ++slot)
    {
        const Item& item = player.equipmentItems[slot];
        if (item.refId.empty())
            continue;
        ServerItem shown(item.refId + "|" + std::to_string(item.charge) + "|" + std::to_string(item.enchantmentCharge)
            + "|" + item.soul, std::max(1, item.count));
        if (!shown.mRef)
            continue;
        try
        {
            const MWWorld::ContainerStoreIterator added = store.add(shown.mRef->getPtr(), 1, ptr, false);
            // Their items do nothing here, so their scripts shouldn't run
            world->getLocalScripts().remove(*added);
            store.equip(slot, added, ptr);
        }
        catch (const std::exception& e)
        {
            LOG_MESSAGE_SIMPLE(TimedLog::LOG_WARN, "Can't show %s on %s: %s", item.refId.c_str(), mPlayerName.c_str(), e.what());
        }
        items.push_back(std::move(shown));
    }
    mGearModel->setItems(std::move(items));
    mGearView->update();

    // The old picture uses the old character
    mPreview.reset();
    mCharacter = std::move(character);
    mPreview.reset(new InspectPreview(mSceneRoot, MWBase::Environment::get().getResourceSystem(), mCharacter->getPtr()));
    mPreview->rebuild();
    mPreview->update();
    mPreview->setAngle(mAngle);
    std::unique_ptr<MyGUI::ITexture> texture(new osgMyGUI::OSGTexture(mPreview->getTexture()));
    mPicture->setRenderItemTexture(texture.get());
    mTexture = std::move(texture);

    const float scale = MWBase::Environment::get().getWindowManager()->getScalingFactor();
    const int width = std::min(mPreview->getTextureWidth(), static_cast<int>(mPicture->getWidth() * scale));
    const int height = std::min(mPreview->getTextureHeight(), static_cast<int>(mPicture->getHeight() * scale));
    mPreview->setViewport(width, height);
    mPicture->getSubWidgetMain()->_setUVSet(MyGUI::FloatRect(0.f, 0.f,
        width / static_cast<float>(mPreview->getTextureWidth()), height / static_cast<float>(mPreview->getTextureHeight())));
    mPicture->setVisible(true);
    mNoPicture->setVisible(false);
}

void mwmp::InspectWindow::placeWindow()
{
    const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();
    const MyGUI::IntSize size(std::min(sWidth, screen.width - sScreenMargin), std::min(sHeight + mExtraHeight, screen.height - sScreenMargin));
    MyGUI::Window* window = mMainWidget->castType<MyGUI::Window>();
    window->setMinSize(size);
    window->setMaxSize(size);
    window->setCoord((screen.width - size.width) / 2, (screen.height - size.height) / 2, size.width, size.height);
}

void mwmp::InspectWindow::onFrame(float duration)
{
    mTimeToUpdate -= duration;
    if (mTimeToUpdate > 0.f)
        return;
    mTimeToUpdate = sUpdateInterval;
    // When they walk away or leave, the window keeps what it showed last
    MWWorld::Ptr ptr;
    if (const BasePlayer* player = findPlayer(ptr))
    {
        updateBars(ptr);
        updateGear(*player, ptr);
    }
}

bool mwmp::InspectWindow::exit()
{
    close();
    return false;   // it's closed already
}

void mwmp::InspectWindow::close()
{
    setVisible(false);
    mPicture->setRenderItemTexture(nullptr);
    mTexture.reset();
    mPreview.reset();
    mCharacter.reset();
    MWBase::Environment::get().getWindowManager()->removeGuiMode(
        static_cast<MWGui::GuiMode>(GUIController::GM_TES3MP_Inspect));
}

void mwmp::InspectWindow::onPicturePressed(MyGUI::Widget* /*sender*/, int left, int /*top*/, MyGUI::MouseButton /*button*/)
{
    mLastMouseX = left;
}

void mwmp::InspectWindow::onPictureDragged(MyGUI::Widget* /*sender*/, int left, int /*top*/, MyGUI::MouseButton /*button*/)
{
    if (!mPreview || left == mLastMouseX)
        return;
    mAngle += (left - mLastMouseX) * sRadiansPerPixel;
    mLastMouseX = left;
    mPreview->setAngle(mAngle);
}

void mwmp::InspectWindow::onCloseClicked(MyGUI::Widget* /*sender*/)
{
    close();
}
