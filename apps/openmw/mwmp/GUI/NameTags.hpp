#ifndef OPENMW_MWMP_NAMETAGS_HPP
#define OPENMW_MWMP_NAMETAGS_HPP

#include <array>
#include <map>
#include <string>

#include <RakNetTypes.h>

#include <osg/Vec3f>

namespace MyGUI
{
    class TextBox;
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
    class NameTags
    {
    public:
        NameTags();
        ~NameTags();

        /// Must run after the update traversal, when the camera and the actors are where this frame will show them.
        void update(const osg::Camera& camera, float dt);

    private:
        /// A line of text with a dark outline, to stay readable in front of anything
        struct Line
        {
            std::array<MyGUI::TextBox*, 5> mBoxes{}; // four for the outline, then the text itself
            std::string mText;
            int mColour = 0;             // 0xRRGGBB, 0 for the default
        };

        struct Tag
        {
            Line mName;
            Line mTitle;
            float mHeight = 0.f;         // of the tag above the actor's position, smoothed
            float mAlpha = 0.f;
            float mTimeToCheck = 0.f;    // until the next check of the line of sight and the title
            bool mInSight = false;
            bool mSeen = false;          // does this player still exist?
        };

        void updateTag(Tag& tag, DedicatedPlayer& player, const osg::Camera& camera, float dt);
        void create(Line& line, bool isTitle);
        void setText(Line& line, const std::string& text);
        void setTitleColour(Line& line, int colour);
        void setVisible(Line& line, bool visible);
        void destroy(Line& line);
        void hide(Tag& tag);

        std::map<RakNet::RakNetGUID, Tag> mTags;
        const bool mEnabled;
        const float mMaxDistance;
    };
}

#endif
