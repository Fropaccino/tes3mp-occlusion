#ifndef OPENMW_QUESTTRACKER_HPP
#define OPENMW_QUESTTRACKER_HPP

#include <cstddef>
#include <string>

namespace MyGUI
{
    class TextBox;
    class Widget;
}

namespace mwmp
{
    class QuestMarks;

    /// Keeps the followed quest and its newest journal entry on the right side of the screen, below the party's bars.
    /// A finished quest goes away after a moment.
    class QuestTracker
    {
    public:
        explicit QuestTracker(QuestMarks& marks);
        ~QuestTracker();

        /// top is where the free part of the right side starts
        void update(float dt, int top);

    private:
        void createWidgets();
        /// Looks the quest up in the journal
        void readQuest();

        QuestMarks& mMarks;
        std::string mShownQuest;
        size_t mJournalSize = 0;        // when the quest was looked up
        float mTimeToCheck = 0.f;
        bool mHasQuest = false;
        bool mIsFinished = false;
        float mTimeLeft = 0.f;          // for a finished quest

        MyGUI::Widget* mRoot = nullptr;
        MyGUI::Widget* mBackground = nullptr;
        MyGUI::TextBox* mTitle = nullptr;
        MyGUI::TextBox* mText = nullptr;
    };
}

#endif
