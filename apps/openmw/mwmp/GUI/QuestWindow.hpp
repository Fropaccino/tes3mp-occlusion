#ifndef OPENMW_QUESTWINDOW_HPP
#define OPENMW_QUESTWINDOW_HPP

#include <string>
#include <vector>

#include <MyGUI_KeyCode.h>

#include "../../mwgui/windowbase.hpp"

#include "QuestLog.hpp"

namespace mwmp
{
    /// The quest menu: a list of quests on the left, and everything the journal says about the selected one on the
    /// right. One quest can be followed, which keeps its newest entry on the screen (QuestTracker).
    class QuestWindow : public MWGui::WindowModal
    {
    public:
        /// The server opens the menu with a list with this number
        static const int sMessageId = 77780;

        explicit QuestWindow(QuestMarks& marks);

        /// Reads the journal again and shows the window
        void show();
        void close();

        bool exit() override;
        MyGUI::Widget* getDefaultKeyFocus() override;

    private:
        enum Tab
        {
            Tab_Active,
            Tab_Finished,
            Tab_Hidden,
            Tab_Count
        };

        struct RowWidgets
        {
            MyGUI::Widget* mRoot;
            MyGUI::Widget* mHighlight;
            MyGUI::ImageBox* mIcon;
            MyGUI::TextBox* mTitle;
            MyGUI::TextBox* mGroup;
            MyGUI::TextBox* mFollowed;
        };

        Tab getTab(const QuestInfo& quest) const;
        void layoutWindow();
        void layoutTabs();
        void layoutButtons();
        /// Finds the quests for the tab and the search
        void updateList();
        void drawList();
        void createRow();
        void scrollTo(int position);
        void select(int shownQuest);
        void showQuest();
        /// Null when nothing is selected
        const QuestInfo* getSelected() const;
        void toggleFollow();

        void onTabClicked(MyGUI::Widget* sender);
        void onRowClicked(MyGUI::Widget* sender);
        void onSearchChanged(MyGUI::EditBox* sender);
        void onListKey(MyGUI::Widget* sender, MyGUI::KeyCode key, MyGUI::Char character);
        void onMouseWheel(MyGUI::Widget* sender, int distance);
        void onScrolled(MyGUI::ScrollBar* sender, size_t position);
        void onFollowClicked(MyGUI::Widget* sender);
        void onHideClicked(MyGUI::Widget* sender);
        void onJournalClicked(MyGUI::Widget* sender);
        void onCloseClicked(MyGUI::Widget* sender);

        QuestMarks& mMarks;
        std::vector<QuestInfo> mQuests;
        std::vector<size_t> mShown;     // in mQuests
        std::vector<std::string> mSearchWords;
        Tab mTab = Tab_Active;
        std::string mSelectedName;      // stays selected when the window opens again
        int mSelected = -1;             // in mShown
        int mScroll = 0;

        MyGUI::Button* mTabs[Tab_Count];
        MyGUI::Widget* mBackground;
        MyGUI::Widget* mSearchRow;
        MyGUI::EditBox* mSearch;
        MyGUI::Widget* mListBox;
        MyGUI::Widget* mList;
        MyGUI::ScrollBar* mListScroll;
        MyGUI::TextBox* mNothing;
        MyGUI::Widget* mDetails;
        MyGUI::ImageBox* mIcon;
        MyGUI::TextBox* mTitle;
        MyGUI::TextBox* mStatus;
        MyGUI::ScrollView* mEntryView;
        MyGUI::TextBox* mEntries;
        MyGUI::Button* mFollow;
        MyGUI::Button* mHide;
        MyGUI::Button* mJournal;
        MyGUI::Button* mClose;
        std::vector<RowWidgets> mRows;  // used again for other quests while scrolling
    };
}

#endif
