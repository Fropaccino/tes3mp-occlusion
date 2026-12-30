#ifndef OPENMW_GUICONTROLLER_HPP
#define OPENMW_GUICONTROLLER_HPP

#include <memory>

#include <components/settings/settings.hpp>

#include "apps/openmw/mwgui/mode.hpp"

#include <components/openmw-mp/Base/BasePlayer.hpp>
#include "GUI/PlayerMarkerCollection.hpp"
#include "GUI/TextInputDialog.hpp"

namespace osg
{
    class Camera;
    class Group;
}

namespace MWGui
{
    class LocalMapBase;
    class MapWindow;
}

namespace MWWorld
{
    class Ptr;
}

namespace mwmp
{
    class MenuWindow;
    class GUIChat;
    class NameTags;
    class PartyBars;
    class FollowerBars;
    class PartyMarkers;
    class Popups;
    class EmoteWheel;
    class PlayerTradeWindow;
    class InspectWindow;
    class QuestMarks;
    class QuestWindow;
    class QuestTracker;
    class RunningScripts;
    class HeardTopics;
    class GUIController
    {
    public:
        enum GM
        {
            GM_VR_MetaMenu = MWGui::GM_QuickKeysMenu + 1, // Put this dummy GuiMode here because it's used in VR
            GM_TES3MP_InputBox,
            GM_TES3MP_ListBox,
            GM_TES3MP_PlayerTrade,
            GM_TES3MP_Inspect,
            GM_TES3MP_Quests

        };
        GUIController();
        ~GUIController();
        void cleanUp();

        void refreshGuiMode(MWGui::GuiMode guiMode);

        void setupChat();

        /// Where the pictures of characters in windows are drawn from
        void setSceneRoot(osg::Group* sceneRoot) { mSceneRoot = sceneRoot; }

        void printChatMessage(std::string &msg);
        void setChatVisible(bool chatVisible);

        void showMessageBox(const BasePlayer::GUIMessageBox &guiMessageBox);
        void showCustomMessageBox(const BasePlayer::GUIMessageBox &guiMessageBox);
        void showInputBox(const BasePlayer::GUIMessageBox &guiMessageBox);

        void showDialogList(const BasePlayer::GUIMessageBox &guiMessageBox);

        /// Returns 0 if there was no events
        bool pressedKey(int key);

        void changeChatMode();

        bool getChatEditState();

        void update(float dt);

        /// Names and titles above the other players' heads; call it when the camera has been updated for this frame
        void updateNameTags(const osg::Camera& camera, float dt);
        /// The party and, below it, the followers
        void updatePartyBars(float dt);
        /// Where party members and their pings are; call it when the camera has been updated for this frame
        void updatePartyMarkers(const osg::Camera& camera, float dt);
        /// Mark what the player looks at for their party
        void pingForParty();
        void updatePopups(float dt);
        /// Popup for a journal update during a conversation, when the game only adds a line to the conversation
        void showJournalPopup(const std::string& quest);
        void updateEmoteWheel(float dt);
        /// The followed quest on the screen; call it after updatePartyBars
        void updateQuestTracker(float dt);
        /// Opens the quest menu, or closes it when it's open
        void toggleQuestMenu();

        /// Null until the player is in the game
        EmoteWheel* getEmoteWheel() { return mEmoteWheel.get(); }

        /// Sends what the player picked in a box or list to the server, with the number the server gave that box
        void sendGuiAnswer(int boxId, const std::string& answer);

        /// Something a player nearby said, for the bubble above their head
        void showChatBubble(const std::string& speaker, const std::string& text, int colour);
        /// Is there a name tag above this actor's head?
        bool hasNameTag(const MWWorld::Ptr& ptr) const;

        void processCustomMessageBoxInput(int pressedButton);

        void WM_UpdateVisible(MWGui::GuiMode mode);

        void updatePlayersMarkers(MWGui::LocalMapBase *localMapBase);
        void updateGlobalMapMarkerTooltips(MWGui::MapWindow *pWindow);

        ESM::CustomMarker createMarker(const RakNet::RakNetGUID &guid);
        PlayerMarkerCollection mPlayerMarkers;
    private:
        QuestMarks& getQuestMarks();
        void setGlobalMapMarkerTooltip(MWGui::MapWindow *mapWindow ,MyGUI::Widget* markerWidget, int x, int y);

    private:
        GUIChat *mChat;
        std::unique_ptr<NameTags> mNameTags;
        std::unique_ptr<PartyBars> mPartyBars;
        std::unique_ptr<FollowerBars> mFollowerBars;
        std::unique_ptr<PartyMarkers> mPartyMarkers;
        std::unique_ptr<Popups> mPopups;
        std::unique_ptr<EmoteWheel> mEmoteWheel;
        std::unique_ptr<MenuWindow> mMenuWindow;
        std::unique_ptr<PlayerTradeWindow> mTradeWindow;
        std::unique_ptr<InspectWindow> mInspectWindow;
        std::unique_ptr<QuestMarks> mQuestMarks;
        std::unique_ptr<QuestTracker> mQuestTracker;
        std::unique_ptr<QuestWindow> mQuestWindow;
        std::unique_ptr<RunningScripts> mRunningScripts;
        std::unique_ptr<HeardTopics> mHeardTopics;
        osg::Group* mSceneRoot = nullptr;
        int keySay;
        int keyChatMode;

        // Of the box on the screen. Another message can arrive before the player answers it.
        int mCustomMessageBoxId = -1;
        int mInputBoxId = -1;
        int mInputBoxType = -1;
        TextInputDialog *mInputBox;
        void onInputBoxDone(MWGui::WindowBase* parWindow);
        //MyGUI::Widget *oldFocusWidget, *currentFocusWidget;
    };
}

#endif //OPENMW_GUICONTROLLER_HPP
