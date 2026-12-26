#include "EmoteWheel.hpp"

#include <cmath>
#include <sstream>

#include <MyGUI_Gui.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_TextBox.h>
#include <MyGUI_TextIterator.h>

#include <components/esm/loadmisc.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/windowmanager.hpp"
#include "../../mwbase/world.hpp"

#include "../../mwworld/class.hpp"
#include "../../mwworld/esmstore.hpp"

#include "../../mwmechanics/actorutil.hpp"
#include "../../mwmechanics/creaturestats.hpp"

#include "../GUIController.hpp"
#include "../Main.hpp"

namespace
{
    const std::string sEmotesRecord = "mt_emotes";
    // What this build can show: 1 = popups, the wheel and searchable lists, 2 = also menus with icons (MenuContents.hpp),
    // 3 = also the trade and inspect windows, 4 = also inspecting yourself,
    // 3 = also build 14: spell effects of party members, our own emotes, trading and inspecting players
    const std::string sFeatures = "4";
    const size_t sMaxEmotes = 12;
    const float sCheckInterval = 0.5f;
    const float sPi = 3.14159265f;

    const float sPointerRange = 100.f;  // how far the mouse can go from the middle
    const float sPointerDeadZone = 30.f;

    const int sSlotWidth = 150;
    const int sSlotHeight = 32;
    const int sCenterWidth = 230;
    const int sCenterHeight = 46;
    // Wide enough for 12 boxes that don't touch each other
    const float sRadiusX = 315.f;
    const float sRadiusY = 155.f;

    const MyGUI::Colour sNormalColour(0.79f, 0.65f, 0.38f);
    const MyGUI::Colour sSelectedColour(1.f, 0.95f, 0.75f);
    const float sNormalAlpha = 0.85f;

    MyGUI::Widget* createBox(int width, int height, MyGUI::TextBox*& text)
    {
        MyGUI::Widget* box = MyGUI::Gui::getInstance().createWidget<MyGUI::Widget>("HUD_Box_NoTransp",
            MyGUI::IntCoord(0, 0, width, height), MyGUI::Align::Default, "Notification");
        box->setNeedMouseFocus(false);
        box->setVisible(false);
        text = box->createWidget<MyGUI::TextBox>("SandText", MyGUI::IntCoord(4, 2, width - 8, height - 4), MyGUI::Align::Stretch);
        text->setNeedMouseFocus(false);
        text->setTextAlign(MyGUI::Align::Center);
        return box;
    }
}

mwmp::EmoteWheel::~EmoteWheel()
{
    destroyWidgets();
}

void mwmp::EmoteWheel::readEmotes()
{
    const ESM::Miscellaneous* record = MWBase::Environment::get().getWorld()->getStore()
        .get<ESM::Miscellaneous>().search(sEmotesRecord);
    const std::string text = record ? record->mName : std::string();
    if (text == mText)
        return;

    const bool isFirst = mText.empty();
    mText = text;
    close();
    destroyWidgets();
    mEmotes.clear();
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line) && mEmotes.size() < sMaxEmotes;)
        mEmotes.push_back(line);

    if (isFirst)
        Main::get().getGUIController()->sendGuiAnswer(sHelloId, sFeatures);
}

void mwmp::EmoteWheel::update(float dt)
{
    mTimeToCheck -= dt;
    if (mTimeToCheck <= 0.f)
    {
        mTimeToCheck = sCheckInterval;
        readEmotes();
    }

    if (mOpen)
    {
        if (MWBase::Environment::get().getWindowManager()->isGuiMode())
            close();
        else
            layout();
    }
}

void mwmp::EmoteWheel::setKeyHeld(bool held)
{
    if (held == mKeyHeld)
        return;
    mKeyHeld = held;

    if (held)
    {
        open();
        return;
    }

    if (!mOpen)
        return;
    const int picked = mSelected;
    close();
    if (picked >= 0)
        Main::get().getGUIController()->sendGuiAnswer(sEmoteId, std::to_string(picked + 1));
}

void mwmp::EmoteWheel::open()
{
    const MWBase::WindowManager* windowManager = MWBase::Environment::get().getWindowManager();
    if (mEmotes.empty() || windowManager->isGuiMode() || Main::get().getGUIController()->getChatEditState())
        return;
    const MWWorld::Ptr player = MWMechanics::getPlayer();
    if (player.getClass().getCreatureStats(player).isDead())
        return;

    if (mSlots.empty())
        createWidgets();
    mOpen = true;
    mPointerX = mPointerY = 0.f;
    select(-1);
    layout();
    mCenter->setVisible(true);
    for (const Slot& slot : mSlots)
        slot.mRoot->setVisible(true);
}

void mwmp::EmoteWheel::close()
{
    if (!mOpen)
        return;
    mOpen = false;
    mCenter->setVisible(false);
    for (const Slot& slot : mSlots)
        slot.mRoot->setVisible(false);
}

void mwmp::EmoteWheel::createWidgets()
{
    mCenter = createBox(sCenterWidth, sCenterHeight, mCenterText);
    for (const std::string& emote : mEmotes)
    {
        Slot slot;
        slot.mRoot = createBox(sSlotWidth, sSlotHeight, slot.mName);
        slot.mName->setCaption(MyGUI::TextIterator::toTagsString(emote));
        mSlots.push_back(slot);
    }
}

void mwmp::EmoteWheel::destroyWidgets()
{
    if (mCenter)
        MyGUI::Gui::getInstance().destroyWidget(mCenter);
    mCenter = nullptr;
    mCenterText = nullptr;
    for (const Slot& slot : mSlots)
        MyGUI::Gui::getInstance().destroyWidget(slot.mRoot);
    mSlots.clear();
}

void mwmp::EmoteWheel::layout()
{
    // Around the middle of the screen, which can change size while the wheel is open. The first emote is at the top.
    const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();
    mCenter->setPosition((screen.width - sCenterWidth) / 2, (screen.height - sCenterHeight) / 2);
    for (size_t i = 0; i < mSlots.size(); ++i)
    {
        const float angle = 2.f * sPi * i / mSlots.size();
        mSlots[i].mRoot->setPosition(
            static_cast<int>(screen.width / 2 + sRadiusX * std::sin(angle) - sSlotWidth / 2),
            static_cast<int>(screen.height / 2 - sRadiusY * std::cos(angle) - sSlotHeight / 2));
    }
}

void mwmp::EmoteWheel::select(int selected)
{
    mSelected = selected;
    for (size_t i = 0; i < mSlots.size(); ++i)
    {
        const bool isSelected = static_cast<int>(i) == selected;
        mSlots[i].mRoot->setAlpha(isSelected ? 1.f : sNormalAlpha);
        mSlots[i].mName->setTextColour(isSelected ? sSelectedColour : sNormalColour);
    }
    mCenterText->setCaption(selected < 0 ? std::string("Move the mouse to an emote")
        : MyGUI::TextIterator::toTagsString(mEmotes[selected]).asUTF8() + "\nLet go to play it");
}

void mwmp::EmoteWheel::mouseMoved(int x, int y)
{
    mPointerX += x;
    mPointerY += y;
    const float distance = std::hypot(mPointerX, mPointerY);
    if (distance > sPointerRange)
    {
        mPointerX *= sPointerRange / distance;
        mPointerY *= sPointerRange / distance;
    }

    int selected = -1;
    if (distance >= sPointerDeadZone)
    {
        // Compare with where the boxes are on the screen, which is wider than it is high
        float best = -2.f;
        for (size_t i = 0; i < mSlots.size(); ++i)
        {
            const float angle = 2.f * sPi * i / mSlots.size();
            const float slotX = sRadiusX * std::sin(angle);
            const float slotY = -sRadiusY * std::cos(angle);
            const float match = (slotX * mPointerX + slotY * mPointerY) / std::hypot(slotX, slotY);
            if (match > best || i == 0)
            {
                best = match;
                selected = static_cast<int>(i);
            }
        }
    }
    if (selected != mSelected)
        select(selected);
}
