#ifndef OPENMW_MENUCONTENTS_HPP
#define OPENMW_MENUCONTENTS_HPP

#include <string>
#include <vector>

namespace mwmp
{
    /// What a menu window shows, read from a list that the server sent.
    ///
    /// The list's text starts with the line "mt_menu", followed by any of these lines:
    ///   title=, icon=, text=, note=, progress=<0 to 100>, progresstext=
    /// text= and note= can come more than once, for more than one line.
    ///
    /// An icon is a file under Data Files/icons, or "item:<id>" or "spell:<id>" for the icon of an item or spell.
    ///
    /// Each row has tab-separated fields: kind, icon, name, description, text on the right, progress, small
    /// buttons. All but the kind and the name can be empty. The kinds are:
    ///   r  a row to pick              d  the same, darker (something they don't have yet)
    ///   i  a row that's only to read  n  the same, darker
    ///   b  a button at the bottom
    ///   s  starts a section, which gets a tab on the left; the rows below belong to it
    ///
    /// The small buttons are "<picture>,<answer>,<tooltip>", with a | between them. The picture is one of
    /// files/vfs/mt/menu, without the ".png". They answer "<number of the row>:<answer>".
    ///
    /// The answer is the number of the picked row, counted from 0 over all lines. A row "mt_list:<kind>" stands for
    /// everything of that kind in the game's data (items, spells, creatures or quests), which the client fills in
    /// itself; picking one of those answers "@<id>".
    ///
    /// Lists without "mt_menu" have plain rows. The first line of their text is the title.
    struct MenuContents
    {
        struct Action
        {
            std::string mIcon;
            std::string mAnswer;
            std::string mToolTip;
        };

        struct Row
        {
            bool mCanPick = true;
            bool mIsDim = false;
            std::string mIcon;
            std::string mName;
            std::string mDescription;
            std::string mRight;
            int mProgress = -1;         // percent, or -1 for no bar
            std::string mAnswer;
            std::vector<Action> mActions;
            std::string mSearchText;    // lower case, without color codes
            int mSection = -1;
        };

        struct Section
        {
            std::string mIcon;
            std::string mName;
            std::string mRight;
        };

        struct Button
        {
            std::string mName;
            std::string mAnswer;
        };

        MenuContents(const std::string& label, const std::string& data);

        std::string mTitle;
        std::string mIcon;
        std::string mText;
        std::string mNote;
        int mProgress = -1;
        std::string mProgressText;

        std::vector<Row> mRows;
        std::vector<Section> mSections;
        std::vector<Button> mButtons;

    private:
        void readHeader(const std::string& label);
        void readRow(const std::string& line, const std::string& answer);
        void readPlainRow(const std::string& line, const std::string& answer);
        void addRow(Row row);

        void addGameData(const std::string& kind);
        template <class T> void addItems();
        void addRecord(const std::string& id, const std::string& name, const std::string& icon);

        static std::string toSearchText(const std::string& text);
    };
}

#endif
