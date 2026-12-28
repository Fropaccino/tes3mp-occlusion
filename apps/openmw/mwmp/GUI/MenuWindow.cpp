#include "MenuWindow.hpp"

#include <algorithm>
#include <sstream>

#include <MyGUI_Button.h>
#include <MyGUI_EditBox.h>
#include <MyGUI_Gui.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_ProgressBar.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_ScrollBar.h>
#include <MyGUI_TextIterator.h>
#include <MyGUI_Window.h>

#include <components/misc/stringops.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/windowmanager.hpp"

#include "../GUIController.hpp"
#include "../Main.hpp"

#include "WrapText.hpp"

namespace
{
    const int sWidth = 500;
    const int sWidthWithSections = 790;
    const int sMaxHeight = 560;
    const int sScreenMargin = 20;

    const int sSpacing = 8;
    const int sLineHeight = 18;
    const int sHeaderIconSize = 40;
    const int sHeaderBarHeight = 18;
    const int sSearchHeight = 26;
    const int sButtonHeight = 24;
    const int sButtonPadding = 24;
    const int sBoxBorder = 4;
    const int sScrollBarWidth = 14;

    const int sSectionsWidth = 256;
    const int sSectionHeight = 30;
    const int sSectionIconSize = 24;

    const int sRowPadding = 4;
    const int sRowSidePadding = 6;
    const int sRowIconSize = 32;
    const int sRightWidth = 104;
    const int sRowBarHeight = 10;
    const int sActionSize = 20;
    const int sActionSpacing = 10;
    const size_t sWrapFrom = 36;        // shorter texts always fit on one line
    const size_t sRowsForSearch = 12;   // fewer rows than this don't need a search box
    const int sPageRows = 8;

    const float sWaitForNextPage = 0.7f;

    const MyGUI::Colour sNormalColour(0.79f, 0.65f, 0.38f);
    const MyGUI::Colour sNameColour(0.95f, 0.84f, 0.54f);
    const MyGUI::Colour sDescriptionColour(0.72f, 0.66f, 0.55f);
    const MyGUI::Colour sDimColour(0.52f, 0.47f, 0.38f);
    const MyGUI::Colour sHighlightColour(0.79f, 0.65f, 0.38f);
    const float sSelectedAlpha = 0.22f;
    const float sOpenSectionAlpha = 0.14f;
    const float sDimIconAlpha = 0.35f;

    MyGUI::TextBox* createText(MyGUI::Widget* parent, MyGUI::Align align)
    {
        MyGUI::TextBox* text = parent->createWidget<MyGUI::TextBox>("SandText", MyGUI::IntCoord(), MyGUI::Align::Default);
        text->setNeedMouseFocus(false);
        text->setTextAlign(align);
        return text;
    }

    int countLines(const std::string& text)
    {
        return text.empty() ? 0 : 1 + static_cast<int>(std::count(text.begin(), text.end(), '\n'));
    }

    void setIcon(MyGUI::ImageBox* widget, const std::string& icon)
    {
        widget->setVisible(!icon.empty());
        if (!icon.empty())
            widget->setImageTexture(MWBase::Environment::get().getWindowManager()->correctIconPath(icon));
    }

    /// The room that the small buttons of a row take
    int getActionsWidth(const mwmp::MenuContents::Row& row)
    {
        return static_cast<int>(row.mActions.size()) * (sActionSize + sActionSpacing);
    }

    void setProgress(MyGUI::ProgressBar* bar, int percent)
    {
        bar->setVisible(percent >= 0);
        if (percent < 0)
            return;
        bar->setProgressRange(100);
        bar->setProgressPosition(percent);
    }
}

mwmp::MenuWindow::MenuWindow()
    : WindowModal("tes3mp_menu.layout")
{
    getWidget(mIcon, "Icon");
    getWidget(mText, "Text");
    getWidget(mNote, "Note");
    getWidget(mProgress, "Progress");
    getWidget(mProgressText, "ProgressText");
    getWidget(mSearchRow, "SearchRow");
    getWidget(mSearch, "Search");
    getWidget(mSectionBox, "Sections");
    getWidget(mRowBox, "Rows");
    getWidget(mRowView, "RowView");
    getWidget(mScrollBar, "ScrollBar");
    getWidget(mNothingFound, "NothingFound");
    getWidget(mButtonRow, "Buttons");

    mSearch->eventEditTextChange += MyGUI::newDelegate(this, &MenuWindow::onSearchChanged);
    mSearch->eventEditSelectAccept += MyGUI::newDelegate(this, &MenuWindow::onSearchAccepted);
    mSearch->eventKeyButtonPressed += MyGUI::newDelegate(this, &MenuWindow::onSearchKey);
    mScrollBar->eventScrollChangePosition += MyGUI::newDelegate(this, &MenuWindow::onScrolled);
    mRowView->setNeedMouseFocus(true);
    mRowView->eventMouseWheel += MyGUI::newDelegate(this, &MenuWindow::onMouseWheel);
}

void mwmp::MenuWindow::show(int id, MenuContents contents)
{
    // The same menu again, after something was picked in it: stay at the same place
    const bool isSameMenu = isVisible() && mContents && mContents->mTitle == contents.mTitle;
    const std::string sectionName = isSameMenu && !mContents->mSections.empty() ? mContents->mSections[mSection].mName : "";
    const int scroll = isSameMenu ? mScroll : 0;

    mId = id;
    mAnswered = false;
    mContents.reset(new MenuContents(std::move(contents)));
    mSection = 0;
    for (size_t i = 0; i < mContents->mSections.size(); ++i)
    {
        if (mContents->mSections[i].mName == sectionName)
            mSection = static_cast<int>(i);
    }
    mHasSearch = mContents->mRows.size() >= sRowsForSearch;
    if (!isSameMenu || !mHasSearch)
    {
        mSearch->setCaption("");
        mSearchWords.clear();
    }

    layoutWindow();
    updateShownRows();
    scrollTo(scroll);
}

void mwmp::MenuWindow::closeIfAnswered()
{
    if (mAnswered && isVisible())
        close();
}

void mwmp::MenuWindow::onFrame(float duration)
{
    if (!mAnswered)
        return;
    mTimeToClose -= duration;
    if (mTimeToClose <= 0.f)
        close();
}

bool mwmp::MenuWindow::exit()
{
    if (!mAnswered)
        answer(MyGUI::utility::toString(MyGUI::ITEM_NONE));
    close();
    return false;   // it's closed already
}

MyGUI::Widget* mwmp::MenuWindow::getDefaultKeyFocus()
{
    // Also in menus without a search, where it's out of sight and only handles the arrow keys and Enter
    return mSearch;
}

void mwmp::MenuWindow::layoutWindow()
{
    const bool hasSections = !mContents->mSections.empty();
    const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();
    MyGUI::Window* window = mMainWidget->castType<MyGUI::Window>();
    window->setCaption(mContents->mTitle);

    const MyGUI::IntSize border(mMainWidget->getWidth() - mMainWidget->getClientCoord().width,
        mMainWidget->getHeight() - mMainWidget->getClientCoord().height);
    const int windowWidth = std::min(hasSections ? sWidthWithSections : sWidth, screen.width - sScreenMargin);
    const int width = windowWidth - border.width;
    const int maxHeight = std::min(sMaxHeight, screen.height - sScreenMargin) - border.height;

    int top = layoutHeader(width);

    // Without a search the box has to stay somewhere, because it has the keyboard focus
    mSearchRow->setCoord(0, mHasSearch ? top : -2 * sSearchHeight, width, sSearchHeight);
    mSearch->setEditReadOnly(!mHasSearch);
    if (mHasSearch)
        top += sSearchHeight + sSpacing;

    const int rowsLeft = hasSections ? sSectionsWidth + sSpacing : 0;
    mRowBox->setCoord(rowsLeft, top, width - rowsLeft, mRowBox->getHeight());
    mRowView->setSize(mRowBox->getWidth() - 2 * sBoxBorder - sScrollBarWidth - 2, mRowView->getHeight());
    measureRows();

    int rowsHeight = 0;
    for (const RowLayout& layout : mRowLayouts)
        rowsHeight += layout.mHeight;
    if (hasSections)    // so the window keeps its size when another section is opened
        rowsHeight = std::max(static_cast<int>(mContents->mSections.size()) * sSectionHeight, maxHeight);

    const int belowRows = sSpacing + sButtonHeight;
    const int bodyHeight = std::min(std::max(rowsHeight, sRowIconSize) + 2 * sBoxBorder, maxHeight - top - belowRows);
    mRowBox->setSize(mRowBox->getWidth(), bodyHeight);
    mSectionBox->setCoord(0, top, sSectionsWidth, bodyHeight);
    mSectionBox->setVisible(hasSections);
    createSections();
    layoutButtons(width, top + bodyHeight + sSpacing);

    const MyGUI::IntSize size(windowWidth, top + bodyHeight + belowRows + border.height);
    window->setMinSize(size);
    window->setMaxSize(size);
    window->setCoord((screen.width - size.width) / 2, (screen.height - size.height) / 2, size.width, size.height);
}

int mwmp::MenuWindow::layoutHeader(int width)
{
    setIcon(mIcon, mContents->mIcon);
    const int left = mContents->mIcon.empty() ? sRowSidePadding : sHeaderIconSize + 2 * sSpacing;
    const int textWidth = width - left - sRowSidePadding;
    int top = sRowPadding;

    const auto place = [&] (MyGUI::TextBox* widget, const std::string& text)
    {
        const std::string wrapped = wrapText(widget, text, textWidth);
        widget->setCaption(wrapped);
        widget->setVisible(!wrapped.empty());
        const int height = countLines(wrapped) * sLineHeight;
        widget->setCoord(left, top, textWidth, height);
        top += height;
    };
    place(mText, mContents->mText);
    place(mNote, mContents->mNote);

    setProgress(mProgress, mContents->mProgress);
    mProgressText->setVisible(mContents->mProgress >= 0);
    if (mContents->mProgress >= 0)
    {
        mProgress->setCoord(left, top + sRowPadding, textWidth, sHeaderBarHeight);
        // Not inside the bar, which would cut off the lower half of the letters
        mProgressText->setCoord(left, top + sRowPadding, textWidth, sHeaderBarHeight);
        mProgressText->setCaption(mContents->mProgressText);
        top += sHeaderBarHeight + 2 * sRowPadding;
    }

    if (!mContents->mIcon.empty())
    {
        mIcon->setPosition(sSpacing, sRowPadding);
        top = std::max(top, sHeaderIconSize + 2 * sRowPadding);
    }
    return top == sRowPadding ? 0 : top + sRowPadding;
}

void mwmp::MenuWindow::layoutButtons(int width, int top)
{
    while (mButtonRow->getChildCount() > 0)
        MyGUI::Gui::getInstance().destroyWidget(mButtonRow->getChildAt(0));
    mButtonRow->setCoord(0, top, width, sButtonHeight);

    int right = width;
    for (auto it = mContents->mButtons.rbegin(); it != mContents->mButtons.rend(); ++it)
    {
        MyGUI::Button* button = mButtonRow->createWidget<MyGUI::Button>("MW_Button", MyGUI::IntCoord(), MyGUI::Align::Default);
        button->setCaption(it->mName);
        button->setUserString("Answer", it->mAnswer);
        button->eventMouseButtonClick += MyGUI::newDelegate(this, &MenuWindow::onButtonClicked);
        const int buttonWidth = button->getTextSize().width + sButtonPadding;
        right -= buttonWidth;
        button->setCoord(right, 0, buttonWidth, sButtonHeight);
        right -= sSpacing;
    }
}

mwmp::MenuWindow::RowWidgets mwmp::MenuWindow::createRow(MyGUI::Widget* parent)
{
    RowWidgets row;
    row.mRoot = parent->createWidget<MyGUI::Widget>("", MyGUI::IntCoord(), MyGUI::Align::Default);
    row.mRoot->setNeedMouseFocus(true);
    row.mHighlight = row.mRoot->createWidget<MyGUI::Widget>("DialogBG", MyGUI::IntCoord(), MyGUI::Align::Default);
    row.mHighlight->setNeedMouseFocus(false);
    row.mHighlight->setColour(sHighlightColour);
    row.mIcon = row.mRoot->createWidget<MyGUI::ImageBox>("ImageBox", MyGUI::IntCoord(), MyGUI::Align::Default);
    row.mIcon->setNeedMouseFocus(false);
    row.mName = createText(row.mRoot, MyGUI::Align::Left | MyGUI::Align::Top);
    row.mDescription = createText(row.mRoot, MyGUI::Align::Left | MyGUI::Align::Top);
    row.mRight = createText(row.mRoot, MyGUI::Align::Right | MyGUI::Align::Top);
    row.mProgress = row.mRoot->createWidget<MyGUI::ProgressBar>("MW_Progress_Blue", MyGUI::IntCoord(), MyGUI::Align::Default);
    row.mProgress->setNeedMouseFocus(false);
    return row;
}

void mwmp::MenuWindow::createSections()
{
    for (const RowWidgets& widgets : mSectionWidgets)
        MyGUI::Gui::getInstance().destroyWidget(widgets.mRoot);
    mSectionWidgets.clear();
    if (mContents->mSections.empty())
        return;

    const int width = mSectionBox->getWidth() - 2 * sBoxBorder;
    int top = 0;
    for (const MenuContents::Section& section : mContents->mSections)
    {
        RowWidgets widgets = createRow(mSectionBox);
        widgets.mRoot->eventMouseButtonClick += MyGUI::newDelegate(this, &MenuWindow::onSectionClicked);
        setIcon(widgets.mIcon, section.mIcon);
        widgets.mDescription->setVisible(false);
        widgets.mProgress->setVisible(false);

        widgets.mRight->setCaption(section.mRight);
        const int rightWidth = widgets.mRight->getTextSize().width;
        const int left = section.mIcon.empty() ? sRowSidePadding : 2 * sRowSidePadding + sSectionIconSize;
        const int nameWidth = width - left - rightWidth - 2 * sRowSidePadding;
        const std::string name = wrapText(widgets.mName, section.mName, nameWidth);
        widgets.mName->setCaption(name);

        const int nameHeight = countLines(name) * sLineHeight;
        const int height = std::max(sSectionHeight, nameHeight + sRowPadding);
        widgets.mRoot->setCoord(sBoxBorder, sBoxBorder + top, width, height);
        widgets.mHighlight->setCoord(0, 0, width, height);
        widgets.mIcon->setCoord(sRowSidePadding, (height - sSectionIconSize) / 2, sSectionIconSize, sSectionIconSize);
        widgets.mName->setCoord(left, (height - nameHeight) / 2, nameWidth, nameHeight);
        widgets.mRight->setCoord(width - rightWidth - sRowSidePadding, (height - sLineHeight) / 2, rightWidth, sLineHeight);
        mSectionWidgets.push_back(widgets);
        top += height;
    }

    // On a small screen they move closer together
    const int available = mSectionBox->getHeight() - 2 * sBoxBorder;
    if (top > available)
    {
        for (const RowWidgets& widgets : mSectionWidgets)
            widgets.mRoot->setPosition(sBoxBorder, sBoxBorder + (widgets.mRoot->getTop() - sBoxBorder) * available / top);
    }
}

void mwmp::MenuWindow::drawSections()
{
    for (size_t i = 0; i < mSectionWidgets.size(); ++i)
    {
        // A search looks through all of them
        const bool isOpen = mSearchWords.empty() && static_cast<int>(i) == mSection;
        mSectionWidgets[i].mHighlight->setVisible(isOpen);
        mSectionWidgets[i].mHighlight->setAlpha(sOpenSectionAlpha);
        mSectionWidgets[i].mName->setTextColour(isOpen ? sNameColour : sNormalColour);
        mSectionWidgets[i].mRight->setTextColour(isOpen ? sNameColour : sDescriptionColour);
    }
}

void mwmp::MenuWindow::measureRows()
{
    const int width = mRowView->getWidth();
    mRowLayouts.clear();
    mRowLayouts.reserve(mContents->mRows.size());
    for (MenuContents::Row& row : mContents->mRows)
    {
        const int left = row.mIcon.empty() ? sRowSidePadding : 2 * sRowSidePadding + sRowIconSize;
        const int right = row.mRight.empty() && row.mProgress < 0 ? sRowSidePadding : sRightWidth + 2 * sRowSidePadding;
        const int textWidth = width - left - right - getActionsWidth(row);
        if (row.mName.size() > sWrapFrom)
            row.mName = wrapText(mNothingFound, row.mName, textWidth);
        if (row.mDescription.size() > sWrapFrom)
            row.mDescription = wrapText(mNothingFound, row.mDescription, textWidth);

        RowLayout layout;
        layout.mNameHeight = std::max(1, countLines(row.mName)) * sLineHeight;
        layout.mHeight = layout.mNameHeight + countLines(row.mDescription) * sLineHeight + 2 * sRowPadding;
        if (!row.mIcon.empty())
            layout.mHeight = std::max(layout.mHeight, sRowIconSize + 2 * sRowPadding);
        mRowLayouts.push_back(layout);
    }
    mNothingFound->setCaption("Nothing matches that.");
}

void mwmp::MenuWindow::updateShownRows()
{
    mShownRows.clear();
    int top = 0;
    for (size_t i = 0; i < mContents->mRows.size(); ++i)
    {
        const MenuContents::Row& row = mContents->mRows[i];
        if (mSearchWords.empty())
        {
            if (row.mSection >= 0 && row.mSection != mSection)
                continue;
        }
        else if (!std::all_of(mSearchWords.begin(), mSearchWords.end(),
            [&] (const std::string& word) { return row.mSearchText.find(word) != std::string::npos; }))
            continue;

        mShownRows.push_back({ i, top });
        top += mRowLayouts[i].mHeight;
    }

    mNothingFound->setVisible(mShownRows.empty() && !mSearchWords.empty());

    mSelected = -1;

    const int hidden = std::max(0, getRowsHeight() - mRowView->getHeight());
    mScrollBar->setVisible(hidden > 0);
    mRowView->setSize(mRowBox->getWidth() - 2 * sBoxBorder - (hidden > 0 ? sScrollBarWidth + 2 : 0), mRowView->getHeight());
    mScrollBar->setScrollRange(hidden + 1);
    mScrollBar->setScrollPage(sRowIconSize + 2 * sRowPadding);
    mScrollBar->setScrollViewPage(mRowView->getHeight());
    if (hidden > 0)
        mScrollBar->setTrackSize(std::max(sScrollBarWidth,
            mScrollBar->getLineSize() * mRowView->getHeight() / getRowsHeight()));

    drawSections();
    scrollTo(0);

    // While searching, Enter picks the first match
    size_t first = 0;
    while (first < mShownRows.size() && !canPick(first))
        ++first;
    if (!mSearchWords.empty() && first < mShownRows.size())
        select(static_cast<int>(first));
}

int mwmp::MenuWindow::getRowsHeight() const
{
    if (mShownRows.empty())
        return 0;
    return mShownRows.back().mTop + mRowLayouts[mShownRows.back().mIndex].mHeight;
}

void mwmp::MenuWindow::scrollTo(int position)
{
    const int hidden = std::max(0, getRowsHeight() - mRowView->getHeight());
    mScroll = std::min(hidden, std::max(0, position));
    mScrollBar->setScrollPosition(mScroll);
    drawRows();
}

void mwmp::MenuWindow::drawRows()
{
    auto shown = std::upper_bound(mShownRows.begin(), mShownRows.end(), mScroll,
        [] (int scroll, const ShownRow& row) { return scroll < row.mTop; });
    if (shown != mShownRows.begin())
        --shown;

    size_t used = 0;
    const int bottom = mScroll + mRowView->getHeight();
    for (; shown != mShownRows.end() && shown->mTop < bottom; ++shown, ++used)
    {
        if (used == mRowWidgets.size())
        {
            RowWidgets widgets = createRow(mRowView);
            widgets.mRoot->eventMouseButtonClick += MyGUI::newDelegate(this, &MenuWindow::onRowClicked);
            widgets.mRoot->eventMouseSetFocus += MyGUI::newDelegate(this, &MenuWindow::onRowFocus);
            widgets.mRoot->eventMouseWheel += MyGUI::newDelegate(this, &MenuWindow::onMouseWheel);
            mRowWidgets.push_back(widgets);
        }
        drawRow(mRowWidgets[used], *shown);
    }
    for (; used < mRowWidgets.size(); ++used)
        mRowWidgets[used].mRoot->setVisible(false);
}

void mwmp::MenuWindow::drawRow(RowWidgets& widgets, const ShownRow& shown)
{
    const MenuContents::Row& row = mContents->mRows[shown.mIndex];
    const RowLayout& layout = mRowLayouts[shown.mIndex];
    const int number = static_cast<int>(&shown - mShownRows.data());
    const int width = mRowView->getWidth();
    const bool isSelected = number == mSelected && row.mCanPick;
    const bool isDim = row.mIsDim && !isSelected;   // dark text is hard to read on the highlight

    widgets.mRoot->setUserData(number);
    widgets.mRoot->setCoord(0, shown.mTop - mScroll, width, layout.mHeight);
    widgets.mRoot->setVisible(true);

    widgets.mHighlight->setCoord(0, 0, width, layout.mHeight);
    widgets.mHighlight->setAlpha(sSelectedAlpha);
    widgets.mHighlight->setVisible(isSelected);

    setIcon(widgets.mIcon, row.mIcon);
    widgets.mIcon->setCoord(sRowSidePadding, (layout.mHeight - sRowIconSize) / 2, sRowIconSize, sRowIconSize);
    widgets.mIcon->setAlpha(isDim ? sDimIconAlpha : 1.f);

    const bool hasRight = !row.mRight.empty() || row.mProgress >= 0;
    const int left = row.mIcon.empty() ? sRowSidePadding : 2 * sRowSidePadding + sRowIconSize;
    const int textWidth = width - left - (hasRight ? sRightWidth + 2 * sRowSidePadding : sRowSidePadding)
        - getActionsWidth(row);
    const int descriptionHeight = countLines(row.mDescription) * sLineHeight;
    const int textTop = (layout.mHeight - layout.mNameHeight - descriptionHeight) / 2;

    widgets.mName->setCaption(row.mName);
    widgets.mName->setCoord(left, textTop, textWidth, layout.mNameHeight);
    widgets.mName->setTextColour(isDim ? sDimColour : row.mDescription.empty() ? sNormalColour : sNameColour);
    widgets.mDescription->setVisible(descriptionHeight > 0);
    widgets.mDescription->setCaption(row.mDescription);
    widgets.mDescription->setCoord(left, textTop + layout.mNameHeight, textWidth, descriptionHeight);
    widgets.mDescription->setTextColour(isDim ? sDimColour : sDescriptionColour);

    const int rightHeight = (row.mRight.empty() ? 0 : sLineHeight) + (row.mProgress < 0 ? 0 : sRowBarHeight);
    const int rightTop = (layout.mHeight - rightHeight) / 2;
    const int rightLeft = width - sRightWidth - sRowSidePadding - getActionsWidth(row);
    widgets.mRight->setVisible(!row.mRight.empty());
    widgets.mRight->setCaption(row.mRight);
    widgets.mRight->setCoord(rightLeft, rightTop, sRightWidth, sLineHeight);
    widgets.mRight->setTextColour(isDim ? sDimColour : sDescriptionColour);
    setProgress(widgets.mProgress, row.mProgress);
    widgets.mProgress->setCoord(rightLeft, rightTop + rightHeight - sRowBarHeight, sRightWidth, sRowBarHeight);
    drawActions(widgets, row, number, layout.mHeight);
}

void mwmp::MenuWindow::drawActions(RowWidgets& widgets, const MenuContents::Row& row, int number, int height)
{
    while (widgets.mActions.size() < row.mActions.size())
    {
        MyGUI::ImageBox* image = widgets.mRoot->createWidget<MyGUI::ImageBox>("ImageBox", MyGUI::IntCoord(), MyGUI::Align::Default);
        image->setNeedMouseFocus(true);
        image->setColour(sNormalColour);
        image->setUserString("ToolTipType", "Layout");
        image->setUserString("ToolTipLayout", "TextToolTipOneLine");
        image->eventMouseButtonClick += MyGUI::newDelegate(this, &MenuWindow::onActionClicked);
        image->eventMouseSetFocus += MyGUI::newDelegate(this, &MenuWindow::onActionFocus);
        image->eventMouseLostFocus += MyGUI::newDelegate(this, &MenuWindow::onActionLostFocus);
        image->eventMouseWheel += MyGUI::newDelegate(this, &MenuWindow::onMouseWheel);
        widgets.mActions.push_back(image);
    }

    int left = mRowView->getWidth() - getActionsWidth(row);
    for (size_t i = 0; i < widgets.mActions.size(); ++i)
    {
        MyGUI::ImageBox* image = widgets.mActions[i];
        image->setVisible(i < row.mActions.size());
        if (i >= row.mActions.size())
            continue;
        const MenuContents::Action& action = row.mActions[i];
        image->setUserData(number);
        image->setUserString("Answer", action.mAnswer);
        image->setUserString("Caption_TextOneLine", action.mToolTip);
        image->setImageTexture(action.mIcon);
        image->setCoord(left, (height - sActionSize) / 2, sActionSize, sActionSize);
        left += sActionSize + sActionSpacing;
    }
}

bool mwmp::MenuWindow::canPick(size_t shownRow) const
{
    return mContents->mRows[mShownRows[shownRow].mIndex].mCanPick;
}

void mwmp::MenuWindow::moveSelection(int distance)
{
    const int count = static_cast<int>(mShownRows.size());
    const int step = distance > 0 ? 1 : -1;
    int target = std::min(count - 1, std::max(0, mSelected < 0 && distance > 0 ? distance - 1 : mSelected + distance));
    while (target >= 0 && target < count && !canPick(target))
        target += step;
    if (target < 0 || target >= count)
    {
        // Nothing more to pick that way, but there can be more to read
        scrollTo(mScroll + distance * (sRowIconSize + 2 * sRowPadding));
        return;
    }

    select(target);
}

void mwmp::MenuWindow::select(int shownRow)
{
    mSelected = shownRow;
    const ShownRow& row = mShownRows[shownRow];
    const int bottom = row.mTop + mRowLayouts[row.mIndex].mHeight;
    if (row.mTop < mScroll)
        scrollTo(row.mTop);
    else
        scrollTo(std::max(mScroll, bottom - mRowView->getHeight()));
}

void mwmp::MenuWindow::answer(const std::string& text)
{
    // Only one answer for each page
    if (mAnswered)
        return;
    mAnswered = true;
    mTimeToClose = sWaitForNextPage;
    Main::get().getGUIController()->sendGuiAnswer(mId, text);
}

void mwmp::MenuWindow::close()
{
    setVisible(false);
    MWBase::Environment::get().getWindowManager()->removeGuiMode(
        static_cast<MWGui::GuiMode>(GUIController::GM_TES3MP_ListBox));
}

void mwmp::MenuWindow::onSearchChanged(MyGUI::EditBox* /*sender*/)
{
    mSearchWords.clear();
    std::istringstream search(Misc::StringUtils::lowerCase(mSearch->getOnlyText().asUTF8()));
    for (std::string word; search >> word;)
        mSearchWords.push_back(word);
    updateShownRows();
}

void mwmp::MenuWindow::onSearchAccepted(MyGUI::EditBox* /*sender*/)
{
    if (mSelected >= 0 && canPick(mSelected))
        answer(mContents->mRows[mShownRows[mSelected].mIndex].mAnswer);
}

void mwmp::MenuWindow::onSearchKey(MyGUI::Widget* /*sender*/, MyGUI::KeyCode key, MyGUI::Char /*character*/)
{
    if (key == MyGUI::KeyCode::ArrowDown)
        moveSelection(1);
    else if (key == MyGUI::KeyCode::ArrowUp)
        moveSelection(-1);
    else if (key == MyGUI::KeyCode::PageDown)
        moveSelection(sPageRows);
    else if (key == MyGUI::KeyCode::PageUp)
        moveSelection(-sPageRows);
    else if (!mHasSearch && (key == MyGUI::KeyCode::Return || key == MyGUI::KeyCode::NumpadEnter))
        onSearchAccepted(mSearch);  // a read-only box doesn't tell about Enter itself
}

void mwmp::MenuWindow::onScrolled(MyGUI::ScrollBar* /*sender*/, size_t position)
{
    mScroll = static_cast<int>(position);
    drawRows();
}

void mwmp::MenuWindow::onMouseWheel(MyGUI::Widget* /*sender*/, int distance)
{
    const int step = sRowIconSize + 2 * sRowPadding;
    scrollTo(mScroll + (distance < 0 ? step : -step));
}

void mwmp::MenuWindow::onRowFocus(MyGUI::Widget* sender, MyGUI::Widget* /*previous*/)
{
    mSelected = *sender->getUserData<int>();
    drawRows();
}

void mwmp::MenuWindow::onRowClicked(MyGUI::Widget* sender)
{
    MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(mSearch);
    const int row = *sender->getUserData<int>();
    if (!canPick(row))
        return;
    MWBase::Environment::get().getWindowManager()->playSound("Menu Click");
    answer(mContents->mRows[mShownRows[row].mIndex].mAnswer);
}

void mwmp::MenuWindow::onActionFocus(MyGUI::Widget* sender, MyGUI::Widget* previous)
{
    sender->setColour(MyGUI::Colour::White);
    onRowFocus(sender, previous);
}

void mwmp::MenuWindow::onActionLostFocus(MyGUI::Widget* sender, MyGUI::Widget* /*next*/)
{
    sender->setColour(sNormalColour);
}

void mwmp::MenuWindow::onActionClicked(MyGUI::Widget* sender)
{
    MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(mSearch);
    MWBase::Environment::get().getWindowManager()->playSound("Menu Click");
    answer(sender->getUserString("Answer"));
}

void mwmp::MenuWindow::onSectionClicked(MyGUI::Widget* sender)
{
    MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(mSearch);
    MWBase::Environment::get().getWindowManager()->playSound("Menu Click");
    for (size_t i = 0; i < mSectionWidgets.size(); ++i)
    {
        if (mSectionWidgets[i].mRoot == sender)
            mSection = static_cast<int>(i);
    }
    mSearch->setCaption("");
    mSearchWords.clear();
    updateShownRows();
}

void mwmp::MenuWindow::onButtonClicked(MyGUI::Widget* sender)
{
    answer(sender->getUserString("Answer"));
    // "Close" has no next page
    if (sender->castType<MyGUI::Button>()->getCaption() == "Close")
        close();
}
