#include "QuestWindow.hpp"

#include <algorithm>
#include <sstream>

#include <MyGUI_Button.h>
#include <MyGUI_EditBox.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_ScrollBar.h>
#include <MyGUI_ScrollView.h>
#include <MyGUI_TextIterator.h>
#include <MyGUI_Window.h>

#include <components/misc/stringops.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/windowmanager.hpp"

#include "../GUIController.hpp"

#include "WrapText.hpp"

namespace
{
    const int sWidth = 900;
    const int sHeight = 600;
    const int sScreenMargin = 20;
    const int sMinListWidth = 330;  // the tabs above it need this

    const int sSpacing = 8;
    const int sLineHeight = 18;
    const int sButtonHeight = 24;
    const int sButtonPadding = 24;
    const int sSearchHeight = 26;
    const int sBoxBorder = 4;
    const int sScrollBarWidth = 14;

    const int sRowHeight = 44;
    const int sRowPadding = 6;
    const int sIconSize = 32;
    const int sTextPadding = 12;

    const char* const sTabNames[] = { "Active", "Finished", "Hidden" };
    const char* const sEmptyTexts[] = {
        "Nothing to do yet. Talk to people, someone always needs help.",
        "You haven't finished a quest yet.",
        "Quests that you hide go here."
    };

    const MyGUI::Colour sNormalColour(0.79f, 0.65f, 0.38f);
    const MyGUI::Colour sTitleColour(0.95f, 0.84f, 0.54f);
    const MyGUI::Colour sGroupColour(0.72f, 0.66f, 0.55f);
    const MyGUI::Colour sHighlightColour(0.79f, 0.65f, 0.38f);
    const float sSelectedAlpha = 0.22f;
    const std::string sDateTag = "#CAA560";
    const std::string sNewestTag = "#EDE6D6";
    const std::string sOlderTag = "#B8A98C";

    MyGUI::TextBox* createText(MyGUI::Widget* parent, const MyGUI::Colour& colour, MyGUI::Align align)
    {
        MyGUI::TextBox* text = parent->createWidget<MyGUI::TextBox>("SandText", MyGUI::IntCoord(), MyGUI::Align::Default);
        text->setNeedMouseFocus(false);
        text->setTextAlign(align);
        text->setTextColour(colour);
        return text;
    }

    void setIcon(MyGUI::ImageBox* widget, const std::string& icon)
    {
        widget->setImageTexture(MWBase::Environment::get().getWindowManager()->correctIconPath(icon));
    }

    /// Ends the text with dots when it's too wide
    void setShortCaption(MyGUI::TextBox* widget, const std::string& text, int width)
    {
        MyGUI::UString shown(text);
        widget->setCaption(MyGUI::TextIterator::toTagsString(shown));
        while (widget->getTextSize().width > width && shown.size() > 1)
        {
            shown.erase(shown.size() - 1, 1);
            widget->setCaption(MyGUI::TextIterator::toTagsString(shown) + "...");
        }
    }
}

mwmp::QuestWindow::QuestWindow(QuestMarks& marks)
    : WindowModal("tes3mp_quests.layout")
    , mMarks(marks)
{
    getWidget(mTabs[Tab_Active], "ActiveTab");
    getWidget(mTabs[Tab_Finished], "FinishedTab");
    getWidget(mTabs[Tab_Hidden], "HiddenTab");
    getWidget(mBackground, "Background");
    getWidget(mSearchRow, "SearchRow");
    getWidget(mSearch, "Search");
    getWidget(mListBox, "ListBox");
    getWidget(mList, "List");
    getWidget(mListScroll, "ListScroll");
    getWidget(mNothing, "Nothing");
    getWidget(mDetails, "Details");
    getWidget(mIcon, "Icon");
    getWidget(mTitle, "Title");
    getWidget(mStatus, "Status");
    getWidget(mEntryView, "EntryView");
    getWidget(mEntries, "Entries");
    getWidget(mFollow, "FollowButton");
    getWidget(mHide, "HideButton");
    getWidget(mJournal, "JournalButton");
    getWidget(mClose, "CloseButton");

    for (MyGUI::Button* tab : mTabs)
        tab->eventMouseButtonClick += MyGUI::newDelegate(this, &QuestWindow::onTabClicked);
    mSearch->eventEditTextChange += MyGUI::newDelegate(this, &QuestWindow::onSearchChanged);
    mSearch->eventKeyButtonPressed += MyGUI::newDelegate(this, &QuestWindow::onListKey);
    // The list has the keyboard focus until the search is clicked, so the key of this menu also closes it
    mList->eventKeyButtonPressed += MyGUI::newDelegate(this, &QuestWindow::onListKey);
    mList->eventMouseWheel += MyGUI::newDelegate(this, &QuestWindow::onMouseWheel);
    mListScroll->eventScrollChangePosition += MyGUI::newDelegate(this, &QuestWindow::onScrolled);
    mFollow->eventMouseButtonClick += MyGUI::newDelegate(this, &QuestWindow::onFollowClicked);
    mHide->eventMouseButtonClick += MyGUI::newDelegate(this, &QuestWindow::onHideClicked);
    mJournal->eventMouseButtonClick += MyGUI::newDelegate(this, &QuestWindow::onJournalClicked);
    mClose->eventMouseButtonClick += MyGUI::newDelegate(this, &QuestWindow::onCloseClicked);
}

void mwmp::QuestWindow::show()
{
    mQuests = readQuests();
    mTab = Tab_Active;
    mSearch->setCaption("");
    mSearchWords.clear();
    if (!mMarks.getFollowed().empty())
        mSelectedName = mMarks.getFollowed();

    layoutWindow();
    updateList();
    setVisible(true);
}

void mwmp::QuestWindow::close()
{
    setVisible(false);
    MWBase::Environment::get().getWindowManager()->removeGuiMode(
        static_cast<MWGui::GuiMode>(GUIController::GM_TES3MP_Quests));
}

bool mwmp::QuestWindow::exit()
{
    MWBase::Environment::get().getWindowManager()->playSound("book close");
    close();
    return false;   // it's closed already
}

MyGUI::Widget* mwmp::QuestWindow::getDefaultKeyFocus()
{
    return mList;
}

mwmp::QuestWindow::Tab mwmp::QuestWindow::getTab(const QuestInfo& quest) const
{
    if (mMarks.isHidden(quest.mName))
        return Tab_Hidden;
    return quest.mIsFinished ? Tab_Finished : Tab_Active;
}

void mwmp::QuestWindow::layoutWindow()
{
    const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();
    const MyGUI::IntSize size(std::min(sWidth, screen.width - sScreenMargin), std::min(sHeight, screen.height - sScreenMargin));
    MyGUI::Window* window = mMainWidget->castType<MyGUI::Window>();
    window->setMinSize(size);
    window->setMaxSize(size);
    window->setCoord((screen.width - size.width) / 2, (screen.height - size.height) / 2, size.width, size.height);

    const int width = window->getClientCoord().width;
    const int height = window->getClientCoord().height;
    mBackground->setCoord(0, 0, width, height);
    const int listWidth = std::max(sMinListWidth, width * 2 / 5);
    const int bottom = height - sButtonHeight - sSpacing;

    int top = sSpacing / 2 + sButtonHeight + sSpacing;
    mSearchRow->setCoord(0, top, listWidth, sSearchHeight);
    top += sSearchHeight + sSpacing;
    mListBox->setCoord(0, top, listWidth, bottom - sSpacing - top);

    const int detailsLeft = listWidth + sSpacing;
    mDetails->setCoord(detailsLeft, sSpacing / 2, width - detailsLeft, bottom - sSpacing - sSpacing / 2);
}

void mwmp::QuestWindow::layoutTabs()
{
    int counts[Tab_Count] = {};
    for (const QuestInfo& quest : mQuests)
        ++counts[getTab(quest)];

    int left = 0;
    for (int i = 0; i < Tab_Count; ++i)
    {
        mTabs[i]->setCaption(std::string(sTabNames[i]) + " (" + MyGUI::utility::toString(counts[i]) + ")");
        const int width = mTabs[i]->getTextSize().width + sButtonPadding;
        mTabs[i]->setCoord(left, sSpacing / 2, width, sButtonHeight);
        // A search looks through all of them
        mTabs[i]->setStateSelected(mSearchWords.empty() && mTab == i);
        left += width + sSpacing / 2;
    }
}

void mwmp::QuestWindow::layoutButtons()
{
    const QuestInfo* quest = getSelected();
    const bool canMark = quest && !quest->mName.empty();
    mFollow->setVisible(canMark && !quest->mIsFinished && !mMarks.isHidden(quest->mName));
    mFollow->setCaption(canMark && mMarks.getFollowed() == quest->mName ? "Stop following" : "Follow");
    mHide->setVisible(canMark);
    mHide->setCaption(canMark && mMarks.isHidden(quest->mName) ? "Show again" : "Hide");

    const int height = mMainWidget->getClientCoord().height;
    const int top = height - sButtonHeight - sSpacing / 2;
    const auto place = [&] (MyGUI::Button* button, int& left)
    {
        const int width = button->getTextSize().width + sButtonPadding;
        button->setCoord(left, top, width, sButtonHeight);
        if (button->getVisible())
            left += width + sSpacing;
    };
    int left = mDetails->getLeft();
    place(mFollow, left);
    place(mHide, left);
    left = mMainWidget->getClientCoord().width - mClose->getTextSize().width - sButtonPadding;
    const int closeLeft = left;
    place(mClose, left);
    left = closeLeft - sSpacing - mJournal->getTextSize().width - sButtonPadding;
    place(mJournal, left);
}

void mwmp::QuestWindow::updateList()
{
    mShown.clear();
    mSelected = -1;
    for (size_t i = 0; i < mQuests.size(); ++i)
    {
        const QuestInfo& quest = mQuests[i];
        const bool fits = mSearchWords.empty() ? getTab(quest) == mTab
            : std::all_of(mSearchWords.begin(), mSearchWords.end(),
                [&] (const std::string& word) { return quest.mSearchText.find(word) != std::string::npos; });
        if (!fits)
            continue;
        if (quest.mName == mSelectedName)
            mSelected = static_cast<int>(mShown.size());
        mShown.push_back(i);
    }

    mNothing->setVisible(mShown.empty());
    if (mShown.empty())
        mNothing->setCaption(wrapText(mNothing, mSearchWords.empty() ? sEmptyTexts[mTab] : "Nothing matches that.",
            mNothing->getWidth()));

    const int hidden = std::max(0, static_cast<int>(mShown.size()) * sRowHeight - mList->getHeight());
    mListScroll->setVisible(hidden > 0);
    mList->setSize(mListBox->getWidth() - 2 * sBoxBorder - (hidden > 0 ? sScrollBarWidth + 2 : 0), mList->getHeight());
    mListScroll->setScrollRange(hidden + 1);
    mListScroll->setScrollPage(sRowHeight);
    mListScroll->setScrollViewPage(mList->getHeight());
    if (hidden > 0)
        mListScroll->setTrackSize(std::max(sScrollBarWidth,
            mListScroll->getLineSize() * mList->getHeight() / (mList->getHeight() + hidden)));

    layoutTabs();
    mScroll = 0;
    select(mSelected < 0 && !mShown.empty() ? 0 : mSelected);
}

const mwmp::QuestInfo* mwmp::QuestWindow::getSelected() const
{
    return mSelected < 0 ? nullptr : &mQuests[mShown[mSelected]];
}

void mwmp::QuestWindow::select(int shownQuest)
{
    mSelected = shownQuest;
    if (const QuestInfo* quest = getSelected())
        mSelectedName = quest->mName;

    const int top = std::max(0, mSelected) * sRowHeight;
    if (top < mScroll)
        scrollTo(top);
    else
        scrollTo(std::max(mScroll, top + sRowHeight - mList->getHeight()));
    showQuest();
    layoutButtons();
}

void mwmp::QuestWindow::scrollTo(int position)
{
    const int hidden = std::max(0, static_cast<int>(mShown.size()) * sRowHeight - mList->getHeight());
    mScroll = std::min(hidden, std::max(0, position));
    mListScroll->setScrollPosition(mScroll);
    drawList();
}

void mwmp::QuestWindow::createRow()
{
    RowWidgets row;
    row.mRoot = mList->createWidget<MyGUI::Widget>("", MyGUI::IntCoord(), MyGUI::Align::Default);
    row.mRoot->setNeedMouseFocus(true);
    row.mRoot->eventMouseButtonClick += MyGUI::newDelegate(this, &QuestWindow::onRowClicked);
    row.mRoot->eventMouseWheel += MyGUI::newDelegate(this, &QuestWindow::onMouseWheel);
    row.mHighlight = row.mRoot->createWidget<MyGUI::Widget>("DialogBG", MyGUI::IntCoord(), MyGUI::Align::Default);
    row.mHighlight->setNeedMouseFocus(false);
    row.mHighlight->setColour(sHighlightColour);
    row.mHighlight->setAlpha(sSelectedAlpha);
    row.mIcon = row.mRoot->createWidget<MyGUI::ImageBox>("ImageBox",
        MyGUI::IntCoord(sRowPadding, (sRowHeight - sIconSize) / 2, sIconSize, sIconSize), MyGUI::Align::Default);
    row.mIcon->setNeedMouseFocus(false);
    row.mTitle = createText(row.mRoot, sTitleColour, MyGUI::Align::Left | MyGUI::Align::Top);
    row.mGroup = createText(row.mRoot, sGroupColour, MyGUI::Align::Left | MyGUI::Align::Top);
    row.mFollowed = createText(row.mRoot, sNormalColour, MyGUI::Align::Right | MyGUI::Align::Top);
    row.mFollowed->setCaption("following");
    mRows.push_back(row);
}

void mwmp::QuestWindow::drawList()
{
    const int width = mList->getWidth();
    size_t used = 0;
    for (size_t i = mScroll / sRowHeight; i < mShown.size() && static_cast<int>(i) * sRowHeight < mScroll + mList->getHeight(); ++i)
    {
        if (used == mRows.size())
            createRow();
        const RowWidgets& row = mRows[used++];
        const QuestInfo& quest = mQuests[mShown[i]];
        const bool isFollowed = !quest.mName.empty() && quest.mName == mMarks.getFollowed();

        row.mRoot->setUserData(static_cast<int>(i));
        row.mRoot->setCoord(0, static_cast<int>(i) * sRowHeight - mScroll, width, sRowHeight);
        row.mRoot->setVisible(true);
        row.mHighlight->setCoord(0, 0, width, sRowHeight);
        row.mHighlight->setVisible(static_cast<int>(i) == mSelected);
        setIcon(row.mIcon, quest.mIcon);

        const int left = 2 * sRowPadding + sIconSize;
        const int textWidth = width - left - sRowPadding;
        const int top = (sRowHeight - 2 * sLineHeight) / 2;
        row.mTitle->setCoord(left, top, textWidth, sLineHeight);
        setShortCaption(row.mTitle, quest.mTitle, textWidth);
        row.mFollowed->setVisible(isFollowed);
        const int followedWidth = isFollowed ? row.mFollowed->getTextSize().width + sRowPadding : 0;
        row.mFollowed->setCoord(width - sRowPadding - followedWidth, top + sLineHeight, followedWidth, sLineHeight);
        row.mGroup->setCoord(left, top + sLineHeight, textWidth - followedWidth, sLineHeight);
        // In a search there can be quests from every tab
        const bool showFinished = !mSearchWords.empty() && quest.mIsFinished;
        setShortCaption(row.mGroup, quest.mGroup + (showFinished ? ", finished" : ""), textWidth - followedWidth);
    }
    for (; used < mRows.size(); ++used)
        mRows[used].mRoot->setVisible(false);
}

void mwmp::QuestWindow::showQuest()
{
    const QuestInfo* quest = getSelected();
    mIcon->setVisible(quest != nullptr);
    mTitle->setVisible(quest != nullptr);
    mStatus->setVisible(quest != nullptr);
    mEntries->setVisible(quest != nullptr);

    int top = sTextPadding - 2;
    if (quest)
    {
        setIcon(mIcon, quest->mIcon);
        mIcon->setCoord(sTextPadding, sTextPadding, sIconSize, sIconSize);
        const int left = 2 * sTextPadding + sIconSize;
        const int width = mDetails->getWidth() - left - sTextPadding;
        const std::string title = wrapText(mTitle, MyGUI::TextIterator::toTagsString(quest->mTitle), width);
        mTitle->setCaption(title);
        const int titleHeight = sLineHeight * (1 + static_cast<int>(std::count(title.begin(), title.end(), '\n')));
        mTitle->setCoord(left, top, width, titleHeight);
        top += titleHeight;

        std::string status = quest->mGroup;
        if (!quest->mName.empty())
            status += quest->mIsFinished ? ", finished " + quest->mEntries.back().mDate : ", started " + quest->mEntries.front().mDate;
        setShortCaption(mStatus, status, width);
        mStatus->setCoord(left, top, width, sLineHeight);
        top = std::max(top + sLineHeight, sTextPadding + sIconSize);
    }
    top += sSpacing;
    mEntryView->setCoord(sTextPadding, top, mDetails->getWidth() - sTextPadding - sBoxBorder, mDetails->getHeight() - top - sBoxBorder);
    if (!quest)
    {
        mEntryView->setCanvasSize(mEntryView->getWidth(), mEntryView->getHeight());
        return;
    }

    // What to do next is in the newest entry, so that one comes first
    const int width = mEntryView->getWidth() - sScrollBarWidth - sTextPadding;
    std::string text;
    for (auto entry = quest->mEntries.rbegin(); entry != quest->mEntries.rend(); ++entry)
    {
        text += sDateTag + entry->mDate + "\n" + (entry == quest->mEntries.rbegin() ? sNewestTag : sOlderTag)
            + wrapText(mEntries, MyGUI::TextIterator::toTagsString(entry->mText), width) + "\n\n";
    }
    mEntries->setCaption(text);
    const int height = mEntries->getTextSize().height;
    mEntries->setCoord(0, 0, width, height);
    // Without the bar the canvas would keep its old height
    mEntryView->setVisibleVScroll(false);
    mEntryView->setCanvasSize(mEntryView->getWidth(), std::max(mEntryView->getHeight(), height));
    mEntryView->setVisibleVScroll(true);
    mEntryView->setViewOffset(MyGUI::IntPoint(0, 0));
}

void mwmp::QuestWindow::toggleFollow()
{
    if (!mFollow->getVisible())
        return;
    MWBase::Environment::get().getWindowManager()->playSound("Menu Click");
    mMarks.follow(mMarks.getFollowed() == mSelectedName ? "" : mSelectedName);
    drawList();
    layoutButtons();
}

void mwmp::QuestWindow::onTabClicked(MyGUI::Widget* sender)
{
    for (int i = 0; i < Tab_Count; ++i)
    {
        if (mTabs[i] == sender)
            mTab = static_cast<Tab>(i);
    }
    MWBase::Environment::get().getWindowManager()->playSound("Menu Click");
    MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(mList);
    mSearch->setCaption("");
    mSearchWords.clear();
    updateList();
}

void mwmp::QuestWindow::onRowClicked(MyGUI::Widget* sender)
{
    MWBase::Environment::get().getWindowManager()->playSound("Menu Click");
    MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(mList);
    select(*sender->getUserData<int>());
}

void mwmp::QuestWindow::onSearchChanged(MyGUI::EditBox* /*sender*/)
{
    mSearchWords.clear();
    std::istringstream search(Misc::StringUtils::lowerCase(mSearch->getOnlyText().asUTF8()));
    for (std::string word; search >> word;)
        mSearchWords.push_back(word);
    updateList();
}

void mwmp::QuestWindow::onListKey(MyGUI::Widget* sender, MyGUI::KeyCode key, MyGUI::Char /*character*/)
{
    const int count = static_cast<int>(mShown.size());
    const int page = std::max(1, mList->getHeight() / sRowHeight - 1);
    int distance = 0;
    if (key == MyGUI::KeyCode::ArrowDown)
        distance = 1;
    else if (key == MyGUI::KeyCode::ArrowUp)
        distance = -1;
    else if (key == MyGUI::KeyCode::PageDown)
        distance = page;
    else if (key == MyGUI::KeyCode::PageUp)
        distance = -page;
    else if (sender == mList && (key == MyGUI::KeyCode::Return || key == MyGUI::KeyCode::NumpadEnter))
        toggleFollow();

    if (distance != 0 && count > 0)
        select(std::min(count - 1, std::max(0, mSelected + distance)));
}

void mwmp::QuestWindow::onMouseWheel(MyGUI::Widget* /*sender*/, int distance)
{
    scrollTo(mScroll + (distance < 0 ? sRowHeight : -sRowHeight));
}

void mwmp::QuestWindow::onScrolled(MyGUI::ScrollBar* /*sender*/, size_t position)
{
    mScroll = static_cast<int>(position);
    drawList();
}

void mwmp::QuestWindow::onFollowClicked(MyGUI::Widget* /*sender*/)
{
    toggleFollow();
}

void mwmp::QuestWindow::onHideClicked(MyGUI::Widget* /*sender*/)
{
    MWBase::Environment::get().getWindowManager()->playSound("Menu Click");
    const int place = mSelected;
    const int scroll = mScroll;
    mMarks.setHidden(mSelectedName, !mMarks.isHidden(mSelectedName));
    updateList();
    // The next quest takes its place in the list
    if (mSearchWords.empty() && !mShown.empty())
    {
        mScroll = scroll;
        select(std::min(place, static_cast<int>(mShown.size()) - 1));
    }
}

void mwmp::QuestWindow::onJournalClicked(MyGUI::Widget* /*sender*/)
{
    close();
    MWBase::Environment::get().getWindowManager()->pushGuiMode(MWGui::GM_Journal);
}

void mwmp::QuestWindow::onCloseClicked(MyGUI::Widget* /*sender*/)
{
    exit();
}
