#ifndef OPENMW_MWMP_PARTYBARS_HPP
#define OPENMW_MWMP_PARTYBARS_HPP

#include <array>
#include <map>
#include <string>
#include <vector>

namespace MyGUI
{
    class ImageBox;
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
    ///
    /// The spell effects on the members are in a second record, "mt_partyfx", also with one line per member:
    /// "<effect>:<seconds left> <effect>:<seconds left>...,<player name>". They are icons to the left of the bars.
    class PartyBars
    {
    public:
        PartyBars();
        ~PartyBars();

        void update(float dt);

        /// Where the right side of the screen is free again, or 0 without a party
        int getBottom() const { return mBottom; }

    private:
        static const int sStatCount = 3;

        struct Effect
        {
            int mId;
            float mTimeLeft; // in seconds
        };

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
            std::vector<MyGUI::ImageBox*> mIcons;   // created when first needed, then reused
            std::vector<int> mIconEffects;          // the effect each icon shows now
        };

        void readParty();
        void readEffects();
        void showEffects(Row& row, const std::string& name);
        void createRow();
        void hideFrom(size_t firstRow);

        std::string mText;              // the record as last read
        std::vector<Member> mMembers;
        std::string mEffectsText;
        std::map<std::string, std::vector<Effect>> mEffects; // by player name, harmful ones first
        std::vector<Row> mRows;         // created when first needed, then reused
        float mTimeToCheck = 0.f;
        int mBottom = 0;
        const bool mEnabled;
    };
}

#endif
