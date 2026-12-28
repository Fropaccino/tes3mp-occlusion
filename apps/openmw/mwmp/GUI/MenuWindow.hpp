#ifndef OPENMW_MENUWINDOW_HPP
#define OPENMW_MENUWINDOW_HPP

#include <memory>
#include <string>
#include <vector>

#include <MyGUI_KeyCode.h>

#include "apps/openmw/mwgui/windowbase.hpp"

#include "MenuContents.hpp"

namespace mwmp
{
    /// Every list from the server: rows with icons, sections on the left and a search box when there is a lot.
    /// One click on a row picks it. The window stays open for a moment after that, so that a menu with several
    /// pages doesn't flicker.
    class MenuWindow : public MWGui::WindowModal
    {
    public:
        MenuWindow();

        /// Shows a list, in place of the one that is open. The id is the server's number for the list.
        void show(int id, MenuContents contents);

        /// Closes the window if it only waits for the server's next page
        void closeIfAnswered();

        void onFrame(float duration) override;
        bool exit() override;
        MyGUI::Widget* getDefaultKeyFocus() override;

    private:
        /// The widgets of one row on the screen. They are used again for other rows while scrolling.
        struct RowWidgets
        {
            MyGUI::Widget* mRoot;
            MyGUI::Widget* mHighlight;
            MyGUI::ImageBox* mIcon;
            MyGUI::TextBox* mName;
            MyGUI::TextBox* mDescription;
            MyGUI::TextBox* mRight;
            MyGUI::ProgressBar* mProgress;
            std::vector<MyGUI::ImageBox*> mActions;
        };

        struct RowLayout
        {
            int mNameHeight;
            int mHeight;
        };

        struct ShownRow
        {
            size_t mIndex;  // in mContents->mRows
            int mTop;
        };

        void layoutWindow();
        int layoutHeader(int width);
        void layoutButtons(int width, int top);
        void createSections();
        void measureRows();

        /// Finds the rows for the section or the search
        void updateShownRows();
        /// Fills the widgets for the rows that are in view
        void drawRows();
        void drawRow(RowWidgets& widgets, const ShownRow& shown);
        void drawActions(RowWidgets& widgets, const MenuContents::Row& row, int number, int height);
        RowWidgets createRow(MyGUI::Widget* parent);
        void drawSections();

        int getRowsHeight() const;
        void scrollTo(int position);
        bool canPick(size_t shownRow) const;
        void moveSelection(int distance);
        /// Highlights a row and scrolls to it
        void select(int shownRow);

        void answer(const std::string& text);
        void close();

        void onSearchChanged(MyGUI::EditBox* sender);
        void onSearchAccepted(MyGUI::EditBox* sender);
        void onSearchKey(MyGUI::Widget* sender, MyGUI::KeyCode key, MyGUI::Char character);
        void onScrolled(MyGUI::ScrollBar* sender, size_t position);
        void onMouseWheel(MyGUI::Widget* sender, int distance);
        void onRowFocus(MyGUI::Widget* sender, MyGUI::Widget* previous);
        void onRowClicked(MyGUI::Widget* sender);
        void onActionFocus(MyGUI::Widget* sender, MyGUI::Widget* previous);
        void onActionLostFocus(MyGUI::Widget* sender, MyGUI::Widget* next);
        void onActionClicked(MyGUI::Widget* sender);
        void onSectionClicked(MyGUI::Widget* sender);
        void onButtonClicked(MyGUI::Widget* sender);

        int mId = -1;
        std::unique_ptr<MenuContents> mContents;
        std::vector<RowLayout> mRowLayouts;
        std::vector<ShownRow> mShownRows;
        std::vector<std::string> mSearchWords;
        bool mHasSearch = false;
        int mSection = 0;
        int mSelected = -1;     // in mShownRows
        int mScroll = 0;
        bool mAnswered = false;
        float mTimeToClose = 0.f;

        MyGUI::ImageBox* mIcon;
        MyGUI::TextBox* mText;
        MyGUI::TextBox* mNote;
        MyGUI::ProgressBar* mProgress;
        MyGUI::TextBox* mProgressText;
        MyGUI::Widget* mSearchRow;
        MyGUI::EditBox* mSearch;
        MyGUI::Widget* mSectionBox;
        MyGUI::Widget* mRowBox;
        MyGUI::Widget* mRowView;
        MyGUI::ScrollBar* mScrollBar;
        MyGUI::TextBox* mNothingFound;
        MyGUI::Widget* mButtonRow;

        std::vector<RowWidgets> mRowWidgets;
        std::vector<RowWidgets> mSectionWidgets;
    };
}

#endif
