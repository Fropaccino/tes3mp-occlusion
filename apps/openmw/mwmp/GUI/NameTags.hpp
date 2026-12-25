#ifndef OPENMW_MWMP_NAMETAGS_HPP
#define OPENMW_MWMP_NAMETAGS_HPP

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
    /// the record's name, so clients that don't know about them are unaffected.
    class NameTags
    {
    public:
        NameTags();
        ~NameTags();

        /// Must run after the update traversal, when the camera and the actors are where this frame will show them.
        void update(const osg::Camera& camera, float dt);

    private:
        struct Tag
        {
            MyGUI::TextBox* mName = nullptr;
            MyGUI::TextBox* mTitle = nullptr;
            std::string mNameText;
            std::string mTitleText;
            float mHeight = 0.f;         // of the tag above the actor's position, smoothed
            float mAlpha = 0.f;
            float mTimeToCheck = 0.f;    // until the next check of the line of sight and the title
            bool mInSight = false;
            bool mSeen = false;          // does this player still exist?
        };

        void updateTag(Tag& tag, DedicatedPlayer& player, const osg::Camera& camera, float dt);
        void hide(Tag& tag);
        void destroy(Tag& tag);
        MyGUI::TextBox* createText(bool isTitle);

        std::map<RakNet::RakNetGUID, Tag> mTags;
        const bool mEnabled;
        const float mMaxDistance;
    };
}

#endif
