#ifndef OPENMW_MWMP_EMOTEWHEEL_HPP
#define OPENMW_MWMP_EMOTEWHEEL_HPP

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace MyGUI
{
    class ImageBox;
    class TextBox;
    class Widget;
}

namespace osgMyGUI
{
    class OSGTexture;
}

namespace mwmp
{
    /// The emotes in a wheel with up to three rings for as long as the key is held: move the mouse to one and let go to play
    /// it. Letting go in the middle, a right click or opening a menu cancels.
    ///
    /// The server sends the emotes as a miscellaneous item record "mt_emotes", one per line in its name. A line is
    /// "<ring>|<icon>|<short name>|<name>": ring 1 is the inner one and 3 the outer one, the icon is a picture in
    /// resources/vfs/mt/emotes, the short name goes under it and the name in the middle of the wheel. A line without
    /// "|" is just a name in the second ring, which is what servers send before they know what this client can do.
    ///
    /// The client confirms the first record with a GUI answer with the id 77720, which also tells the server that this
    /// client has the wheel, popups and game data lists. The picked emote goes back as the id 77721 with the number of
    /// its line, from 1. The server plays it.
    class EmoteWheel
    {
    public:
        static const int sHelloId = 77720;
        static const int sEmoteId = 77721;

        EmoteWheel();
        ~EmoteWheel();

        void update(float dt);

        /// Call it every frame with whether the key is down
        void setKeyHeld(bool held);
        bool isOpen() const { return mOpen; }

        /// The mouse while the wheel is open; it doesn't turn the camera then
        void mouseMoved(int x, int y);
        void cancel() { close(); }

    private:
        struct Emote
        {
            int mRing;                      // from 0, the inner one
            int mSlot;                      // place in its ring, clockwise from the top
            std::string mIcon;
            std::string mLabel;
            std::string mName;
            MyGUI::ImageBox* mImage;
            MyGUI::TextBox* mText;
        };

        void readEmotes();
        void open();
        void close();
        void createWidgets();
        void destroyWidgets();
        float getWheelRadius() const;
        void drawWheel();
        void drawHighlight();
        void select(int emote);
        void layout();
        void placeEmote(const Emote& emote, bool isSelected);
        int findEmote(float x, float y) const;

        std::string mText;                  // the record as last read
        std::vector<Emote> mEmotes;
        std::array<int, 3> mSlotCounts{{0, 0, 0}};
        int mRingCount = 0;                 // the wheel is only as big as its rings
        float mTimeToCheck = 0.f;

        bool mKeyHeld = false;
        bool mOpen = false;
        float mPointerX = 0.f;              // from the middle of the wheel
        float mPointerY = 0.f;
        int mSelected = -1;

        float mSize = 0.f;                  // 1 = full size, less on low resolutions
        float mPixels = 0.f;                // screen pixels per pixel of the interface

        MyGUI::Widget* mRoot = nullptr;
        MyGUI::ImageBox* mWheel = nullptr;
        MyGUI::ImageBox* mHighlight = nullptr;
        MyGUI::ImageBox* mPointer = nullptr;
        MyGUI::ImageBox* mCenterIcon = nullptr;
        MyGUI::TextBox* mCenterName = nullptr;
        MyGUI::TextBox* mCenterHint = nullptr;
        std::unique_ptr<osgMyGUI::OSGTexture> mWheelTexture;
        std::unique_ptr<osgMyGUI::OSGTexture> mHighlightTexture;
        std::unique_ptr<osgMyGUI::OSGTexture> mPointerTexture;
    };
}

#endif
