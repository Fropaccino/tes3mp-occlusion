#include "PlayerTradeWindow.hpp"

#include <algorithm>

#include <MyGUI_Button.h>
#include <MyGUI_EditBox.h>
#include <MyGUI_InputManager.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_TextIterator.h>
#include <MyGUI_Window.h>

#include <components/misc/stringops.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/windowmanager.hpp"

#include "../../mwgui/countdialog.hpp"
#include "../../mwgui/itemview.hpp"
#include "../../mwgui/sortfilteritemmodel.hpp"

#include "../../mwworld/class.hpp"
#include "../../mwworld/manualref.hpp"

#include "../GUIController.hpp"
#include "../Main.hpp"

#include "ServerItems.hpp"

namespace
{
    const int sWidth = 660;
    const int sHeight = 560;
    const int sScreenMargin = 20;
    const float sAcceptDelay = 1.f;
    const std::string sGoldId = "gold_001";

    const char* const sCategoryButtons[] = { "AllButton", "WeaponButton", "ApparelButton", "MagicButton", "MiscButton" };
    const int sCategories[] = { MWGui::SortFilterItemModel::Category_All, MWGui::SortFilterItemModel::Category_Weapon,
        MWGui::SortFilterItemModel::Category_Apparel, MWGui::SortFilterItemModel::Category_Magic,
        MWGui::SortFilterItemModel::Category_Misc };

    const MyGUI::Colour sAcceptedColour(0.95f, 0.84f, 0.54f);
    const MyGUI::Colour sWaitingColour(0.52f, 0.47f, 0.38f);

    bool isGold(const mwmp::ServerItem& item)
    {
        return item.mKey.compare(0, sGoldId.size() + 1, sGoldId + "|") == 0;
    }

    /// 12345 -> "12,345"
    std::string toAmount(int number)
    {
        std::string text = std::to_string(number);
        for (int i = static_cast<int>(text.size()) - 3; i > 0; i -= 3)
            text.insert(i, ",");
        return text;
    }

    std::vector<mwmp::ServerItem> readItems(const std::string& rows)
    {
        std::vector<mwmp::ServerItem> items;
        for (const std::string& line : mwmp::splitText(rows, '\n'))
        {
            const size_t separator = line.find('\t');
            if (separator != std::string::npos)
                items.emplace_back(line.substr(separator + 1), MyGUI::utility::parseInt(line.substr(0, separator)));
        }
        return items;
    }

    std::string getSummary(const std::vector<mwmp::ServerItem>& items)
    {
        int gold = 0, count = 0, value = 0, unknown = 0;
        for (const mwmp::ServerItem& item : items)
        {
            if (!item.mRef)
                unknown += item.mCount;
            else
            {
                (isGold(item) ? gold : count) += item.mCount;
                value += item.getValue();
            }
        }
        std::string text;
        const auto add = [&] (const std::string& part) { text += (text.empty() ? "" : ", ") + part; };
        if (count > 0)
            add(toAmount(count) + (count == 1 ? " item" : " items"));
        if (gold > 0)
            add(toAmount(gold) + " gold");
        if (unknown > 0)
            add(toAmount(unknown) + " that your game can't show");
        if (text.empty())
            return "Nothing yet";
        return count > 0 ? text + " (worth " + toAmount(value) + ")" : text;
    }
}

mwmp::PlayerTradeWindow::PlayerTradeWindow()
    : WindowModal("tes3mp_player_trade.layout")
    , mCountDialog(new MWGui::CountDialog)
{
    initPane(mMine, "Mine");
    initPane(mTheirs, "Theirs");
    mMine.mView->eventItemClicked += MyGUI::newDelegate(this, &PlayerTradeWindow::onOfferedItemClicked);

    getWidget(mOwnView, "Own");
    mOwnModel = new ServerItemModel;
    mSortModel = new MWGui::SortFilterItemModel(mOwnModel);
    mOwnView->setModel(mSortModel);
    mOwnView->eventItemClicked += MyGUI::newDelegate(this, &PlayerTradeWindow::onOwnItemClicked);

    getWidget(mTheirTitle, "TheirsTitle");
    getWidget(mNote, "Note");
    getWidget(mFilter, "FilterEdit");
    mFilter->eventEditTextChange += MyGUI::newDelegate(this, &PlayerTradeWindow::onFilterChanged);
    for (size_t i = 0; i < 5; ++i)
    {
        getWidget(mCategories[i], sCategoryButtons[i]);
        mCategories[i]->eventMouseButtonClick += MyGUI::newDelegate(this, &PlayerTradeWindow::onCategoryClicked);
    }

    getWidget(mGoldButton, "GoldButton");
    getWidget(mAcceptButton, "AcceptButton");
    MyGUI::Button* cancelButton;
    getWidget(cancelButton, "CancelButton");
    mGoldButton->eventMouseButtonClick += MyGUI::newDelegate(this, &PlayerTradeWindow::onGoldClicked);
    mAcceptButton->eventMouseButtonClick += MyGUI::newDelegate(this, &PlayerTradeWindow::onAcceptClicked);
    cancelButton->eventMouseButtonClick += MyGUI::newDelegate(this, &PlayerTradeWindow::onCancelClicked);

    mCountDialog->eventOkClicked += MyGUI::newDelegate(this, &PlayerTradeWindow::onCountChosen);
}

mwmp::PlayerTradeWindow::~PlayerTradeWindow() = default;

void mwmp::PlayerTradeWindow::initPane(Pane& pane, const std::string& name)
{
    getWidget(pane.mView, name + "View");
    getWidget(pane.mSummary, name + "Summary");
    getWidget(pane.mState, name + "State");
    pane.mModel = new ServerItemModel;
    pane.mView->setModel(pane.mModel);
}

bool mwmp::PlayerTradeWindow::show(const std::string& label, const std::string& data)
{
    std::map<std::string, std::string> values = readValues(label);
    const std::string& id = values["id"];
    if (values["closed"] == "1")
    {
        if (id == mId)
            close();
        return isVisible();
    }
    if (id == mLeftId)
        return isVisible();

    const bool isNew = id != mId || !isVisible();
    mId = id;
    mRevision = values["rev"];
    mAccepted = values["mine"] == "1";

    std::string ownRows, myRows, theirRows;
    for (const std::string& line : splitText(data, '\n'))
    {
        if (line.size() < 2)
            continue;
        std::string& rows = line[0] == 'i' ? ownRows : line[0] == 'm' ? myRows : theirRows;
        rows += line.substr(2) + "\n";
    }

    if (isNew)
    {
        mCountDialog->setVisible(false);
        mFilter->setCaption("");
        mSortModel->setNameFilter("");
        onCategoryClicked(mCategories[0]);
        mTimeToAccept = 0.f;
        const std::string name = MyGUI::TextIterator::toTagsString(values["with"]).asUTF8();
        mMainWidget->castType<MyGUI::Window>()->setCaption("Trade with " + name);
        mTheirTitle->setCaption(name + " gives");
    }

    updatePane(mMine, myRows);
    const bool theirsChanged = updatePane(mTheirs, theirRows);
    if (theirsChanged && !isNew)
    {
        mTimeToAccept = sAcceptDelay;
        MWBase::Environment::get().getWindowManager()->playSound("Menu Click");
    }
    if (ownRows != mOwnRows)
    {
        mOwnRows = ownRows;
        // The view's widgets point into the model, so they go right after it changes
        mOwnModel->setItems(readItems(ownRows));
        mOwnView->update();
        if (isNew)
            mOwnView->resetScrollBars();
    }

    const auto setState = [] (Pane& pane, bool accepted)
    {
        pane.mState->setCaption(accepted ? "Accepted" : "Not accepted yet");
        pane.mState->setTextColour(accepted ? sAcceptedColour : sWaitingColour);
    };
    setState(mMine, mAccepted);
    setState(mTheirs, values["theirs"] == "1");
    mNote->setCaption(values["note"]);
    updateButtons();

    if (!isVisible())
    {
        placeWindow();
        setVisible(true);
    }
    return true;
}

bool mwmp::PlayerTradeWindow::updatePane(Pane& pane, const std::string& rows)
{
    if (rows == pane.mRows && !pane.mSummary->getCaption().empty())
        return false;
    pane.mRows = rows;
    std::vector<ServerItem> items = readItems(rows);
    pane.mSummary->setCaption(getSummary(items));
    pane.mModel->setItems(std::move(items));
    pane.mView->update();
    return true;
}

void mwmp::PlayerTradeWindow::updateButtons()
{
    mAcceptButton->setCaption(mAccepted ? "Not yet" : "Accept");
    mAcceptButton->setEnabled((mAccepted || mTimeToAccept <= 0.f) && !(mMine.mRows.empty() && mTheirs.mRows.empty()));
    const std::vector<ServerItem>& own = mOwnModel->getItems();
    mGoldButton->setEnabled(std::any_of(own.begin(), own.end(), isGold));
}

void mwmp::PlayerTradeWindow::placeWindow()
{
    const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();
    const MyGUI::IntSize size(std::min(sWidth, screen.width - sScreenMargin), std::min(sHeight, screen.height - sScreenMargin));
    MyGUI::Window* window = mMainWidget->castType<MyGUI::Window>();
    window->setMinSize(size);
    window->setMaxSize(size);
    window->setCoord((screen.width - size.width) / 2, (screen.height - size.height) / 2, size.width, size.height);
}

void mwmp::PlayerTradeWindow::onFrame(float duration)
{
    if (mTimeToAccept <= 0.f)
        return;
    mTimeToAccept -= duration;
    if (mTimeToAccept <= 0.f)
        updateButtons();
}

bool mwmp::PlayerTradeWindow::exit()
{
    send("cancel");
    mLeftId = mId;
    close();
    return false;   // it's closed already
}

void mwmp::PlayerTradeWindow::close()
{
    if (mCountDialog->isVisible())
        mCountDialog->setVisible(false);
    if (!isVisible())
        return;
    setVisible(false);
    MWBase::Environment::get().getWindowManager()->removeGuiMode(
        static_cast<MWGui::GuiMode>(GUIController::GM_TES3MP_PlayerTrade));
}

void mwmp::PlayerTradeWindow::send(const std::string& answer)
{
    Main::get().getGUIController()->sendGuiAnswer(sMessageId, mId + "\t" + answer);
}

void mwmp::PlayerTradeWindow::move(const ServerItem& item, const std::string& action, const std::string& question)
{
    const MWWorld::Ptr& ptr = item.mRef->getPtr();
    const MyGUI::InputManager& input = MyGUI::InputManager::getInstance();
    if (item.mCount == 1 || input.isShiftPressed() || input.isControlPressed())
    {
        // Like in the inventory: Shift for the whole stack, Ctrl for one
        const int count = input.isControlPressed() ? 1 : item.mCount;
        MWBase::Environment::get().getWindowManager()->playSound(ptr.getClass().getUpSoundId(ptr));
        send(action + "\t" + std::to_string(count) + "\t" + item.mKey);
        return;
    }
    mCountAction = action;
    mCountKey = item.mKey;
    // "#" in a name typed by a player is stored as "##" already
    std::string name = MyGUI::TextIterator::toTagsString(item.getName()).asUTF8();
    Misc::StringUtils::replaceAll(name, "####", "##");
    mCountDialog->openCountDialog(name, question, item.mCount);
}

void mwmp::PlayerTradeWindow::onCountChosen(MyGUI::Widget* /*sender*/, int count)
{
    MWBase::Environment::get().getWindowManager()->playSound("Item Misc Up");
    send(mCountAction + "\t" + std::to_string(count) + "\t" + mCountKey);
}

void mwmp::PlayerTradeWindow::onOwnItemClicked(int index)
{
    const int own = mSortModel->mapToSource(index);
    if (own >= 0)
        move(mOwnModel->getItems()[own], "add", "How many do you want to give?");
}

void mwmp::PlayerTradeWindow::onOfferedItemClicked(int index)
{
    move(mMine.mModel->getItems()[index], "take", "How many do you want to keep?");
}

void mwmp::PlayerTradeWindow::onGoldClicked(MyGUI::Widget* /*sender*/)
{
    const std::vector<ServerItem>& own = mOwnModel->getItems();
    const auto gold = std::find_if(own.begin(), own.end(), isGold);
    if (gold != own.end())
        move(*gold, "add", "How much gold do you want to give?");
}

void mwmp::PlayerTradeWindow::onCategoryClicked(MyGUI::Widget* sender)
{
    for (size_t i = 0; i < 5; ++i)
    {
        mCategories[i]->setStateSelected(mCategories[i] == sender);
        if (mCategories[i] == sender)
            mSortModel->setCategory(sCategories[i]);
    }
    mOwnView->update();
    mOwnView->resetScrollBars();
}

void mwmp::PlayerTradeWindow::onFilterChanged(MyGUI::EditBox* sender)
{
    mSortModel->setNameFilter(sender->getCaption());
    mOwnView->update();
    mOwnView->resetScrollBars();
}

void mwmp::PlayerTradeWindow::onAcceptClicked(MyGUI::Widget* /*sender*/)
{
    // The number tells the server which offer was on the screen
    send(mAccepted ? "wait" : "accept\t" + mRevision);
}

void mwmp::PlayerTradeWindow::onCancelClicked(MyGUI::Widget* /*sender*/)
{
    exit();
}
