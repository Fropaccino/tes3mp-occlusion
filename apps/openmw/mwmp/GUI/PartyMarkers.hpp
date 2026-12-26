#ifndef OPENMW_MWMP_PARTYMARKERS_HPP
#define OPENMW_MWMP_PARTYMARKERS_HPP

#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <osg/Vec3f>

namespace MyGUI
{
    class ImageBox;
    class TextBox;
    struct Colour;
}

namespace osg
{
    class Camera;
}

namespace osgMyGUI
{
    class OSGTexture;
}

namespace mwmp
{
    class DedicatedPlayer;

    /// Shows where the other members of the player's party are, with their distance and through walls, and the spots,
    /// enemies and things that party members ping.
    ///
    /// The server sends both as miscellaneous item records, so clients that don't know about them are unaffected.
    /// "mt_partypos" has one line per member who can be shown from here: "<x>,<y>,<z>,<inside>,<down>,<player name>".
    /// Inside is 1 when the position is the place where they went indoors.
    /// "mt_ping" has the party's recent pings: "<number>,<x>,<y>,<z>,<kind>,<refNum>,<mpNum>,<from>|<label>".
    ///
    /// A ping of our own goes to the server as a GUI action with the id sPingGuiId and the data
    /// "<x>,<y>,<z>,<kind>,<refNum>,<mpNum>,<label>".
    class PartyMarkers
    {
    public:
        PartyMarkers();
        ~PartyMarkers();

        /// Ping what is in the middle of the screen at the next update.
        void requestPing() { mPingRequested = true; }

        /// Must run after the update traversal, when the camera and the actors are where this frame will show them.
        void update(const osg::Camera& camera, float dt);

        static const int sPingGuiId = 77710;

    private:
        enum Icon { Icon_Member, Icon_MemberDown, Icon_Spot, Icon_Thing, Icon_Enemy, Icon_Count };
        enum Kind { Kind_Spot, Kind_Enemy, Kind_Actor, Kind_Object, Kind_Player, Kind_Count };

        struct Widgets
        {
            MyGUI::ImageBox* mIcon = nullptr;
            std::array<MyGUI::TextBox*, 5> mText{}; // four for the outline, then the text itself
            std::string mCaption;
            int mShownIcon = -1;
        };

        struct Member
        {
            std::string mName;
            osg::Vec3f mTarget;     // as sent by the server
            osg::Vec3f mShown;      // follows the target smoothly
            bool mInside = false;
            bool mDown = false;
            bool mTagVisible = false; // their name is readable above their head, so they need no marker
            float mTimeToCheck = 0.f;
            Widgets mWidgets;
        };

        struct Ping
        {
            int mNumber = 0;
            osg::Vec3f mPosition;
            int mKind = Kind_Spot;
            int mRefNum = 0;
            int mMpNum = 0;
            std::string mFrom;
            std::string mLabel;
            std::string mSpace;     // where the player was when it came in
            float mAge = 0.f;
            Widgets mWidgets;
        };

        void readMembers();
        void readPings();
        void sendPing(const osg::Camera& camera);
        void updateMember(Member& member, const osg::Camera& camera, float dt);
        /// @return false when the ping is over
        bool updatePing(Ping& ping, const osg::Camera& camera, float dt);

        void place(Widgets& widgets, const osg::Vec3f& position, const osg::Camera& camera, Icon icon, int iconSize,
            const MyGUI::Colour& colour, const std::string& caption, float alpha, bool atEdge, int lift = 0);
        void createWidgets(Widgets& widgets);
        void hide(Widgets& widgets);
        void destroy(Widgets& widgets);
        void createIcons();

        std::map<std::string, Member> mMembers;
        std::vector<Ping> mPings;
        std::string mMembersText;       // the records as last read
        std::string mPingsText;
        int mLastPing = 0;              // the highest number seen
        float mTimeToCheck = 0.f;
        float mTimeToSecondSound = 0.f;
        float mTimeToNextPing = 0.f;
        bool mPingRequested = false;
        std::array<std::unique_ptr<osgMyGUI::OSGTexture>, Icon_Count> mIcons;
        const bool mEnabled;
        const float mNameTagDistance;   // 0 when names above heads are off
    };
}

#endif
