#ifndef OPENMW_MWMP_EMOTEWHEEL_HPP
#define OPENMW_MWMP_EMOTEWHEEL_HPP

#include <string>
#include <vector>

namespace MyGUI
{
    class TextBox;
    class Widget;
}

namespace mwmp
{
    /// The emotes in a circle for as long as the key is held: move the mouse towards one and let go to play it.
    /// Letting go in the middle, a right click or opening a menu cancels.
    ///
    /// The server sends the names as a miscellaneous item record "mt_emotes", one per line in its name. The client
    /// confirms it once with a GUI answer with the id 77720, which also tells the server that this client has
    /// the wheel, popups and game data lists. The picked emote goes back as the id 77721 with its number, from 1.
    /// The server plays it.
    class EmoteWheel
    {
    public:
        static const int sHelloId = 77720;
        static const int sEmoteId = 77721;

        ~EmoteWheel();

        void update(float dt);

        /// Call it every frame with whether the key is down
        void setKeyHeld(bool held);
        bool isOpen() const { return mOpen; }

        /// The mouse while the wheel is open; it doesn't turn the camera then
        void mouseMoved(int x, int y);
        void cancel() { close(); }

    private:
        struct Slot
        {
            MyGUI::Widget* mRoot;
            MyGUI::TextBox* mName;
        };

        void readEmotes();
        void open();
        void close();
        void createWidgets();
        void destroyWidgets();
        void select(int slot);
        void layout();

        std::string mText;                  // the record as last read
        std::vector<std::string> mEmotes;
        float mTimeToCheck = 0.f;

        bool mKeyHeld = false;
        bool mOpen = false;
        float mPointerX = 0.f;              // from the middle of the wheel
        float mPointerY = 0.f;
        int mSelected = -1;

        MyGUI::Widget* mCenter = nullptr;
        MyGUI::TextBox* mCenterText = nullptr;
        std::vector<Slot> mSlots;
    };
}

#endif
