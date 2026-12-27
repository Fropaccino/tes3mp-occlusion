#include "QuestTracker.hpp"

#include <algorithm>
#include <sstream>

#include <MyGUI_Gui.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_TextBox.h>
#include <MyGUI_TextIterator.h>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/journal.hpp"
#include "../../mwbase/windowmanager.hpp"

#include "QuestLog.hpp"
#include "WrapText.hpp"

namespace
{
    const int sWidth = 300;
    const int sMargin = 12;         // from the edges of the screen
    const int sPadding = 8;
    const int sLineHeight = 18;
    const size_t sMaxLines = 7;     // of the journal entry; the rest is in the quest menu
    const float sBackgroundAlpha = 0.35f;

    const float sCheckInterval = 0.5f;
    const float sFinishedTime = 12.f;

    MyGUI::TextBox* createText(MyGUI::Widget* parent, const MyGUI::Colour& colour)
    {
        MyGUI::TextBox* text = parent->createWidget<MyGUI::TextBox>("SandText", MyGUI::IntCoord(), MyGUI::Align::Default);
        text->setNeedMouseFocus(false);
        text->setTextAlign(MyGUI::Align::Left | MyGUI::Align::Top);
        text->setTextColour(colour);
        text->setTextShadow(true);
        text->setTextShadowColour(MyGUI::Colour::Black);
        return text;
    }

    int countLines(const std::string& text)
    {
        return 1 + static_cast<int>(std::count(text.begin(), text.end(), '\n'));
    }
}

mwmp::QuestTracker::QuestTracker(QuestMarks& marks)
    : mMarks(marks)
{
}

mwmp::QuestTracker::~QuestTracker()
{
    if (mRoot)
        MyGUI::Gui::getInstance().destroyWidget(mRoot);
}

void mwmp::QuestTracker::createWidgets()
{
    mRoot = MyGUI::Gui::getInstance().createWidget<MyGUI::Widget>("", MyGUI::IntCoord(), MyGUI::Align::Default, "HUD");
    mRoot->setNeedMouseFocus(false);
    mRoot->setVisible(false);
    mBackground = mRoot->createWidget<MyGUI::Widget>("BlackBG", MyGUI::IntCoord(), MyGUI::Align::Default);
    mBackground->setNeedMouseFocus(false);
    mBackground->setAlpha(sBackgroundAlpha);
    mTitle = createText(mRoot, MyGUI::Colour(0.95f, 0.84f, 0.54f));
    mText = createText(mRoot, MyGUI::Colour(0.87f, 0.82f, 0.72f));
}

void mwmp::QuestTracker::readQuest()
{
    const std::vector<QuestInfo> quests = readQuests();
    const auto quest = std::find_if(quests.begin(), quests.end(),
        [&] (const QuestInfo& other) { return other.mName == mShownQuest; });
    mHasQuest = quest != quests.end();
    if (!mHasQuest)
        return;

    if (quest->mIsFinished && !mIsFinished)
        mTimeLeft = sFinishedTime;
    mIsFinished = quest->mIsFinished;

    if (!mRoot)
        createWidgets();
    const int textWidth = sWidth - 2 * sPadding;
    const std::string title = wrapText(mTitle, MyGUI::TextIterator::toTagsString(quest->mTitle), textWidth)
        + (mIsFinished ? "\n#7CD67CFinished" : "");
    mTitle->setCaption(title);

    std::istringstream lines(wrapText(mText, MyGUI::TextIterator::toTagsString(quest->mEntries.back().mText), textWidth));
    std::string text;
    size_t count = 0;
    for (std::string line; std::getline(lines, line); ++count)
    {
        if (count == sMaxLines)
        {
            text += "...";
            break;
        }
        text += (count == 0 ? "" : "\n") + line;
    }
    mText->setCaption(text);

    int top = sPadding / 2;
    const auto place = [&] (MyGUI::TextBox* widget, const std::string& caption)
    {
        const int height = countLines(caption) * sLineHeight;
        widget->setCoord(sPadding, top, textWidth, height);
        top += height;
    };
    place(mTitle, title);
    place(mText, text);
    mRoot->setSize(sWidth, top + sPadding / 2);
    mBackground->setCoord(0, 0, sWidth, top + sPadding / 2);
}

void mwmp::QuestTracker::update(float dt, int top)
{
    if (mShownQuest != mMarks.getFollowed())
    {
        mShownQuest = mMarks.getFollowed();
        mHasQuest = false;
        mIsFinished = false;
        mJournalSize = 0;
        mTimeToCheck = 0.f;
    }

    mTimeToCheck -= dt;
    if (!mShownQuest.empty() && mTimeToCheck <= 0.f)
    {
        mTimeToCheck = sCheckInterval;
        const MWBase::Journal* journal = MWBase::Environment::get().getJournal();
        const size_t size = journal->end() - journal->begin();
        if (size != mJournalSize)
        {
            mJournalSize = size;
            readQuest();
        }
    }

    if (mHasQuest && mIsFinished)
    {
        mTimeLeft -= dt;
        if (mTimeLeft <= 0.f)
        {
            mMarks.follow("");
            mHasQuest = false;
        }
    }

    if (!mRoot)
        return;
    const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();
    const bool isVisible = mHasQuest && MWBase::Environment::get().getWindowManager()->isHudEnabled();
    if (isVisible)
        mRoot->setPosition(screen.width - sWidth - sMargin, std::max(sMargin, top));
    if (mRoot->getVisible() != isVisible)
        mRoot->setVisible(isVisible);
}
