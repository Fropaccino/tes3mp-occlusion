#ifndef OPENMW_QUESTLOG_HPP
#define OPENMW_QUESTLOG_HPP

#include <set>
#include <string>
#include <vector>

namespace mwmp
{
    /// Everything in the player's journal, sorted into quests, for the quest menu and the followed quest on the screen.
    ///
    /// Like in the journal's own quest list, a quest is everything with the same name, and it's finished when any part
    /// of it is.
    struct QuestInfo
    {
        struct Entry
        {
            std::string mDate;
            std::string mText;          // plain text: use toTagsString before showing it
        };

        std::string mName;              // empty for the entries that don't belong to a quest with a name
        std::string mTitle;             // the name without the group in front of it
        std::string mGroup;             // "Fighters Guild", "Main quest"
        std::string mIcon;
        bool mIsFinished = false;
        std::vector<Entry> mEntries;    // oldest first
        std::string mSearchText;        // lower case
    };

    /// All quests, the ones with the newest entries first. Entries without a quest come last.
    std::vector<QuestInfo> readQuests();

    /// Which quest a character follows and which ones they hid. Kept on this computer, in a file next to the settings.
    class QuestMarks
    {
    public:
        /// Reads the marks again when it's another character than before
        void setCharacter(const std::string& name);

        const std::string& getFollowed() const { return mFollowed; }
        bool isHidden(const std::string& quest) const { return mHidden.count(quest) != 0; }

        /// Empty to follow nothing
        void follow(const std::string& quest);
        void setHidden(const std::string& quest, bool hidden);

    private:
        void load();
        void save() const;

        std::string mCharacter;
        std::string mFollowed;
        std::set<std::string> mHidden;
    };
}

#endif
