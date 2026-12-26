#ifndef OPENMW_PLAYERTRADEWINDOW_HPP
#define OPENMW_PLAYERTRADEWINDOW_HPP

#include <memory>
#include <string>

#include "../../mwgui/windowbase.hpp"

namespace MWGui
{
    class CountDialog;
    class ItemView;
    class SortFilterItemModel;
}

namespace mwmp
{
    class ServerItemModel;
    struct ServerItem;

    /// Trading with another player: both offers side by side, with the player's own items below.
    ///
    /// The window only shows what the server says and asks it for changes; the server moves the items. The server
    /// sends the whole trade after every change, as a list with the number sMessageId. Its text has the lines
    ///   id=<number of the trade>, rev=<number that goes up with every change of an offer>, with=<name>,
    ///   mine=<1 if this player accepted>, theirs=<1 if the other one did>, note=<what just happened>,
    ///   closed=1 when it's over
    /// and its rows are "<side>\t<count>\t<key of ServerItem>" with the side i (the player's own things that aren't
    /// in the offer), m (what the player gives) or t (what the player gets).
    ///
    /// The answers are "<id>\tadd\t<count>\t<key>", "<id>\ttake\t<count>\t<key>", "<id>\taccept\t<rev>",
    /// "<id>\twait" and "<id>\tcancel".
    class PlayerTradeWindow : public MWGui::WindowModal
    {
    public:
        static const int sMessageId = 77730;

        PlayerTradeWindow();
        ~PlayerTradeWindow();

        /// Returns whether the window is open now
        bool show(const std::string& label, const std::string& data);

        void onFrame(float duration) override;
        bool exit() override;

    private:
        struct Pane
        {
            ServerItemModel* mModel;    // belongs to the view
            MWGui::ItemView* mView;
            MyGUI::TextBox* mSummary;
            MyGUI::TextBox* mState;
            std::string mRows;          // as the server sent them
        };

        void initPane(Pane& pane, const std::string& name);
        /// Returns whether the pane's items changed
        bool updatePane(Pane& pane, const std::string& rows);
        void updateButtons();
        void placeWindow();
        void close();

        void send(const std::string& answer);
        /// Asks how many when there are more than one
        void move(const ServerItem& item, const std::string& action, const std::string& question);

        void onOwnItemClicked(int index);
        void onOfferedItemClicked(int index);
        void onCountChosen(MyGUI::Widget* sender, int count);
        void onCategoryClicked(MyGUI::Widget* sender);
        void onFilterChanged(MyGUI::EditBox* sender);
        void onGoldClicked(MyGUI::Widget* sender);
        void onAcceptClicked(MyGUI::Widget* sender);
        void onCancelClicked(MyGUI::Widget* sender);

        std::string mId;
        std::string mRevision;
        std::string mLeftId;            // the trade that the player walked away from; the server may still send it once
        bool mAccepted = false;
        float mTimeToAccept = 0.f;      // so nobody accepts an offer that changed under their mouse

        Pane mMine;
        Pane mTheirs;
        ServerItemModel* mOwnModel;     // belongs to mSortModel
        MWGui::SortFilterItemModel* mSortModel;     // belongs to mOwnView
        MWGui::ItemView* mOwnView;
        std::string mOwnRows;

        MyGUI::TextBox* mTheirTitle;
        MyGUI::TextBox* mNote;
        MyGUI::EditBox* mFilter;
        MyGUI::Button* mCategories[5];
        MyGUI::Button* mGoldButton;
        MyGUI::Button* mAcceptButton;

        std::unique_ptr<MWGui::CountDialog> mCountDialog;
        std::string mCountAction;
        std::string mCountKey;
    };
}

#endif
