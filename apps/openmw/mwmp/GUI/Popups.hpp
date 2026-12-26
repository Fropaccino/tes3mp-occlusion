#ifndef OPENMW_MWMP_POPUPS_HPP
#define OPENMW_MWMP_POPUPS_HPP

#include <deque>
#include <string>

namespace MyGUI
{
    class ImageBox;
    class TextBox;
    class Widget;
}

namespace mwmp
{
    /// Popups with an icon and a sound at the top of the screen, for achievements. Unlike normal message boxes they
    /// also show during conversations and in menus. They appear one after another.
    ///
    /// The server sends one as a message box with the id 77725 and these lines:
    /// icon, sound id, header, title, and then the text (one or more lines).
    class Popups
    {
    public:
        static const int sMessageBoxId = 77725;

        ~Popups();

        void add(const std::string& message);
        /// The journal was updated; quest can be empty. Several updates of a quest in a row show once.
        void addJournalUpdate(const std::string& quest);
        void update(float dt);

    private:
        struct Popup
        {
            std::string mIcon;
            std::string mSound;
            std::string mHeader;
            std::string mTitle;
            std::string mText;
        };

        void createWidgets();
        void show(const Popup& popup);

        std::deque<Popup> mWaiting;
        Popup mCurrent;
        float mTimeShown = 0.f;
        bool mShowing = false;

        MyGUI::Widget* mRoot = nullptr;
        MyGUI::ImageBox* mIcon = nullptr;
        MyGUI::TextBox* mHeader = nullptr;
        MyGUI::TextBox* mTitle = nullptr;
        MyGUI::TextBox* mText = nullptr;
    };
}

#endif
