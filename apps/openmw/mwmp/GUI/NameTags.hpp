#ifndef OPENMW_MWMP_NAMETAGS_HPP
#define OPENMW_MWMP_NAMETAGS_HPP

#include <array>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include <MyGUI_Types.h>
#include <RakNetTypes.h>

#include <osg/Vec3f>

namespace MyGUI
{
    class EditBox;
    class ImageBox;
    class ProgressBar;
    class TextBox;
    class Widget;
}

namespace osg
{
    class Camera;
}

namespace MWWorld
{
    class Ptr;
}

namespace mwmp
{
    class DedicatedPlayer;

    /// Draws the name of every other player, and the title they wear, above their head.
    ///
    /// Titles come from the server as miscellaneous item records with the id "mt_tag_<player name>" and the title as
    /// the record's name and its color as the value (0xRRGGBB, 0 for the default), so clients that don't know about them are unaffected.
    ///
    /// What a player nearby says goes in a bubble above their name. Enemies in a fight, and players fighting us, have
    /// their level and a health bar with their name. The server names our opponent in a duel in the record "mt_duel".
    ///
    /// Our own name shows in third person if the server sends the record "mt_own_name" with a value above 0.
    /// The voice chat icon then shows above our own head too, under the name, the way it does for other players.
    class NameTags
    {
    public:
        NameTags();
        ~NameTags();

        /// Must run after the update traversal, when the camera and the actors are where this frame will show them.
        void update(const osg::Camera& camera, float dt);

        /// colour: 0xRRGGBB
        void addMessage(const std::string& speaker, const std::string& text, int colour);

        /// Is the name of this actor above their head right now, so that nothing else needs to show it?
        bool isShowing(const MWWorld::Ptr& ptr) const;

    private:
        /// A line of text with a dark outline, to stay readable in front of anything
        struct Line
        {
            std::array<MyGUI::TextBox*, 5> mBoxes{}; // four for the outline, then the text itself
            std::string mText;
            int mColour = 0;             // 0xRRGGBB, 0 for the default
        };

        struct Bubble
        {
            MyGUI::Widget* mRoot = nullptr;
            MyGUI::Widget* mBox = nullptr;
            MyGUI::ImageBox* mTail = nullptr;             // points down at the speaker
            std::array<MyGUI::EditBox*, 3> mTexts{};      // one for each message
            std::array<MyGUI::Widget*, 2> mDividers{};
            std::string mCaptions;
            int mFontHeight = 0;
        };

        struct Message
        {
            std::string mCaption;        // with its color
            float mTimeLeft = 0.f;
        };

        struct Tag
        {
            Line mName;
            Line mTitle;
            MyGUI::ProgressBar* mBar = nullptr;
            Bubble mBubble;
            std::deque<Message> mMessages;
            float mHeight = 0.f;         // of the tag above the actor's position, smoothed
            float mAlpha = 0.f;
            float mTimeToCheck = 0.f;    // until the next check of the line of sight and the texts
            float mPush = 0.f;           // up, to stay clear of other tags
            float mHealth = -1.f;        // shown by the bar, moves to the actual one
            float mTimeAfterDeath = 0.f; // for the empty bar of an enemy who just died
            bool mInSight = false;
            bool mFighting = false;      // with a health bar?
            bool mSeen = false;          // does this actor still exist?
        };

        void updatePlayer(Tag& tag, DedicatedPlayer& player, const osg::Camera& camera, float dt);
        void updateOwn(const osg::Camera& camera, float dt);
        void showOwnSpeakingIcon(bool shouldShow);
        void updateEnemies(const osg::Camera& camera, float dt);
        void updateMessages(Tag& tag, float dt);
        /// Fade and place a tag whose texts are up to date
        void draw(Tag& tag, const MWWorld::Ptr& ptr, const osg::Camera& camera, float distance, float range, float dt);
        void drawBubble(Tag& tag, int x, int bottom, int fontHeight);

        void create(Line& line, bool isTitle);
        void setText(Line& line, const std::string& text);
        /// The title that the server sent for this player, or none
        void setTitle(Tag& tag, const std::string& playerName, bool shouldShow);
        void setTitleColour(Line& line, int colour);
        void setVisible(Line& line, bool visible);
        void destroy(Line& line);
        void create(Tag& tag);
        void destroy(Tag& tag);
        void hide(Tag& tag);

        std::map<RakNet::RakNetGUID, Tag> mTags;
        Tag mOwn;
        bool mHasOwnSpeakingIcon = false;
        std::map<int, Tag> mEnemies;     // by actorId
        float mTimeToEnemyCheck = 0.f;
        std::vector<MyGUI::IntRect> mTaken; // by the tags already placed in this frame
        const bool mNamesEnabled;
        const float mMaxDistance;
        const bool mBubblesEnabled;
        const bool mBarsEnabled;
        const float mMaxBarDistance;
    };
}

#endif
