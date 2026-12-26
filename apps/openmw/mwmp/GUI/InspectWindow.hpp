#ifndef OPENMW_INSPECTWINDOW_HPP
#define OPENMW_INSPECTWINDOW_HPP

#include <memory>
#include <string>

#include "../../mwgui/windowbase.hpp"

namespace MWGui
{
    class ItemView;
    namespace Widgets
    {
        class MWDynamicStat;
    }
}

namespace MWWorld
{
    class ManualRef;
}

namespace MyGUI
{
    class ITexture;
}

namespace osg
{
    class Group;
}

namespace mwmp
{
    class BasePlayer;
    class InspectPreview;
    class ServerItemModel;

    /// Looking at another player, or at yourself: their character with everything they wear, their title and their stats.
    ///
    /// The server sends a list with the number sMessageId. Its text has the lines
    ///   player=<name>, title=, level=, race=<id>, class=<id, or the name of their own class>, faction=,
    ///   about=<their own description>, self=1 when it's the player of this game
    /// and its rows are "<column>\t<name>\t<value>" with the column l (left) or r (right). A row without a value is
    /// a heading. What they wear and their health come from their character in this game.
    class InspectWindow : public MWGui::WindowModal
    {
    public:
        static const int sMessageId = 77731;

        explicit InspectWindow(osg::Group* sceneRoot);
        ~InspectWindow();

        void show(const std::string& label, const std::string& data);

        void onFrame(float duration) override;
        bool exit() override;

    private:
        /// Null when they aren't near enough for this game to know them, or have the shape of a creature
        const BasePlayer* findPlayer(MWWorld::Ptr& ptr) const;

        void updateGear(const BasePlayer& player, const MWWorld::Ptr& playerPtr);
        void updateBars(const MWWorld::Ptr& ptr);
        void placeWindow();
        void close();

        void onPictureDragged(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton button);
        void onPicturePressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton button);
        void onCloseClicked(MyGUI::Widget* sender);

        osg::Group* mSceneRoot;
        std::string mPlayerName;
        bool mIsSelf = false;
        std::string mGear;              // what the picture shows
        float mTimeToUpdate = 0.f;
        float mAngle = 0.f;
        int mLastMouseX = 0;

        // A copy of their character, which stays when they leave
        std::unique_ptr<MWWorld::ManualRef> mCharacter;
        std::unique_ptr<InspectPreview> mPreview;
        std::unique_ptr<MyGUI::ITexture> mTexture;

        MyGUI::ImageBox* mPicture;
        MyGUI::TextBox* mNoPicture;
        MyGUI::TextBox* mName;
        MyGUI::TextBox* mTitle;
        MyGUI::TextBox* mLine;
        MyGUI::TextBox* mFaction;
        MyGUI::Widget* mDetails;        // everything below the factions
        int mExtraHeight = 0;           // for more than one line of factions
        MWGui::Widgets::MWDynamicStat* mBars[3];
        MWGui::ItemView* mGearView;
        ServerItemModel* mGearModel;    // belongs to the view
        MyGUI::TextBox* mColumns[2];
        MyGUI::TextBox* mValues[2];
        MyGUI::TextBox* mAbout;
    };
}

#endif
