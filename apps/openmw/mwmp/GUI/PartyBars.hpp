#ifndef OPENMW_MWMP_PARTYBARS_HPP
#define OPENMW_MWMP_PARTYBARS_HPP

#include <array>
#include <string>
#include <vector>

namespace MyGUI
{
    class ProgressBar;
    class TextBox;
    class Widget;
}

namespace mwmp
{
    /// Shows the health, magicka and fatigue of the other members of the player's party in the top right corner,
    /// wherever in the world they are.
    ///
    /// The server sends the party as a miscellaneous item record with the id "mt_party". Its name has one line per
    /// member, "<health>,<magicka>,<fatigue>,<player name>", with the stats as percentages, and is empty without a
    /// party. Clients that don't know about the record are unaffected.
    class PartyBars
    {
    public:
        PartyBars();
        ~PartyBars();

        void update(float dt);

    private:
        static const int sStatCount = 3;

        struct Member
        {
            std::string mName;
            std::array<float, sStatCount> mTarget{}; // 0 to 1
            std::array<float, sStatCount> mShown{};  // follows the target smoothly
        };

        struct Row
        {
            MyGUI::Widget* mRoot = nullptr;
            MyGUI::TextBox* mName = nullptr;
            std::array<MyGUI::ProgressBar*, sStatCount> mBars{};
        };

        void readParty();
        void createRow();
        void hideFrom(size_t firstRow);

        std::string mText;              // the record as last read
        std::vector<Member> mMembers;
        std::vector<Row> mRows;         // created when first needed, then reused
        float mTimeToCheck = 0.f;
        const bool mEnabled;
    };
}

#endif
