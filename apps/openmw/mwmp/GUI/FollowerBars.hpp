#ifndef OPENMW_MWMP_FOLLOWERBARS_HPP
#define OPENMW_MWMP_FOLLOWERBARS_HPP

#include <array>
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
    /// Shows the health, magicka and fatigue of everyone who follows the player, companions as well as summons, below
    /// the bars of the party (PartyBars). They are a bit smaller than those of the players.
    ///
    /// To the left of the bars are icons for the weapon or spell they fight with, and for a disease or damage to
    /// their attributes or skills.
    ///
    /// After the idea of the OpenMW mod "Attend Me" by urm. The game knows all of this itself, so the server isn't needed.
    class FollowerBars
    {
    public:
        FollowerBars();
        ~FollowerBars();

        /// @param top Where the party's bars end, or 0 without any
        void update(float dt, int top);

        /// Where the right side of the screen is free again, or 0 if there is nothing on it
        int getBottom() const { return mBottom; }

    private:
        static const int sStatCount = 3;
        static const int sIconCount = 2;

        struct Follower
        {
            int mActorId = -1;
            std::string mName;
            std::array<float, sStatCount> mTarget{}; // 0 to 1
            std::array<float, sStatCount> mShown{};  // follows the target smoothly
            std::array<std::string, sIconCount> mIcons;
        };

        struct Row
        {
            MyGUI::Widget* mRoot = nullptr;
            MyGUI::TextBox* mName = nullptr;
            std::array<MyGUI::ProgressBar*, sStatCount> mBars{};
            std::array<MyGUI::ImageBox*, sIconCount> mIcons{};
            std::array<std::string, sIconCount> mIconNames;
        };

        void readFollowers();
        void createRow();
        void hideFrom(size_t firstRow);

        std::vector<Follower> mFollowers;   // in the order they joined
        std::vector<Row> mRows;             // created when first needed, then reused
        float mTimeToCheck = 0.f;
        int mBottom = 0;
        const bool mEnabled;
    };
}

#endif
