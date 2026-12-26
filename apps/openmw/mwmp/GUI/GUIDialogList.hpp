#ifndef OPENMW_GUIDIALOGLIST_HPP
#define OPENMW_GUIDIALOGLIST_HPP

#include <string>
#include <vector>

#include <MyGUI_KeyCode.h>

#include "apps/openmw/mwgui/windowbase.hpp"

namespace mwmp
{
    /// A list from the server. Long lists get a search box that filters the rows while typing.
    ///
    /// The answer is the number of the picked row. A row "mt_list:<kind>" stands for everything of that kind in the
    /// game's data (items, spells, creatures or quests), which the client fills in itself; picking one of those
    /// answers "@<id>".
    class GUIDialogList : public MWGui::WindowModal
    {
    public:
        GUIDialogList(int id, const std::string &message, const std::vector<std::string> &list);

        void onOpen() override;
        MyGUI::Widget* getDefaultKeyFocus() override;

    private:
        struct Row
        {
            std::string mCaption;
            std::string mSearchText;    // lower case, without color codes
            std::string mAnswer;
            bool mAlwaysShown;          // rows like "Close" stay reachable while searching
        };

        void addServerRow(const std::string& caption, size_t index);
        void addGameData(const std::string& kind);
        template <class T> void addRecords();
        void addRecord(const std::string& id, const std::string& name);

        void showRows();
        void select(size_t position);
        void accept();

        void onOkClicked(MyGUI::Widget* sender);
        void onRowAccepted(MyGUI::ListBox* sender, size_t position);
        void onRowClicked(MyGUI::ListBox* sender, size_t position);
        void onSearchChanged(MyGUI::EditBox* sender);
        void onSearchAccepted(MyGUI::EditBox* sender);
        void onSearchKey(MyGUI::Widget* sender, MyGUI::KeyCode key, MyGUI::Char character);

        const int mId;                  // the server's number for this list
        bool mHasSearch;
        std::vector<Row> mRows;
        std::vector<size_t> mShownRows; // index in mRows of every row in the list box

        MyGUI::EditBox *mMessage;
        MyGUI::EditBox *mSearch;
        MyGUI::ListBox *mListBox;
        MyGUI::Button *mButton;
    };
}

#endif //OPENMW_GUIDIALOGLIST_HPP
