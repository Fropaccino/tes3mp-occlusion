#include "QuestLog.hpp"

#include <algorithm>
#include <map>
#include <sstream>

#include <boost/filesystem/fstream.hpp>
#include <boost/filesystem/operations.hpp>

#include <MyGUI_LanguageManager.h>

#include <components/files/configurationmanager.hpp>
#include <components/misc/stringops.hpp>
#include <components/openmw-mp/TimedLog.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/journal.hpp"
#include "../../mwbase/world.hpp"

namespace
{
    const std::string sFileName = "quests_tes3mp.txt";
    const size_t sMaxGroupLength = 28;
    const std::string sDefaultIcon = "m\\tx_scroll_open_01.dds";

    struct Group
    {
        const char* mName;
        const char* mIcon;
    };

    // Many quest names start with one of these and a colon. Other groups get the default icon.
    const Group sGroups[] = {
        { "Fighters Guild", "k\\combat_longblade.dds" },
        { "Mages Guild", "k\\magic_destruction.dds" },
        { "Thieves Guild", "k\\stealth_security.dds" },
        { "Morag Tong", "k\\stealth_shortblade.dds" },
        { "Temple", "m\\tx_vivec_ashmask_01.dds" },
        { "Ordinators", "m\\tx_vivec_ashmask_01.dds" },
        { "Imperial Cult", "k\\magic_restoration.dds" },
        { "Itinerant Priests", "k\\magic_restoration.dds" },
        { "Imperial Legion", "k\\combat_heavyarmor.dds" },
        { "House Hlaalu", "k\\stealth_mercantile.dds" },
        { "House Redoran", "k\\combat_block.dds" },
        { "House Telvanni", "k\\magic_conjuration.dds" },
        { "House Indoril", "m\\tx_key_temple_01.dds" },
        { "Kingdom of Anvil", "k\\attribute_personality.dds" },
        { "East Empire Company", "m\\tx_gold_001.dds" },
        { "Bounty", "k\\combat_axe.dds" },
    };

    struct IdGroup
    {
        const char* mStart;     // of the quest's ID
        Group mGroup;
    };

    // For names without a group. The first one that fits is used.
    const IdGroup sIdGroups[] = {
        { "tr_m", { "Mainland Morrowind", "k\\combat_athletics.dds" } },
        { "tr", { "Mournhold", "m\\tx_key_daedric.dds" } },
        { "bm_", { "Solstheim", "m\\tx_bearhunt.dds" } },
        { "co_", { "Solstheim", "m\\tx_bearhunt.dds" } },
        { "pc_", { "Cyrodiil", "k\\combat_athletics.dds" } },
        { "sky_", { "Skyrim", "k\\combat_athletics.dds" } },
        { "va_", { "Vampires", "s\\b_tx_s_vampire.dds" } },
        { "da_", { "Daedric quests", "s\\b_tx_s_smmn_daedth.dds" } },
    };
    const Group sMainQuestGroup = { "Main quest", "m\\misc_6th_ash_statue_01.dds" };
    const Group sOtherGroup = { "Vvardenfell", "k\\combat_athletics.dds" };
    const Group sNotesGroup = { "Not part of a quest", "m\\tx_note_01.dds" };

    /// A1_ to C3_ and CX_, in the order of the story
    bool isMainQuest(const std::string& lowerId)
    {
        return lowerId.size() > 3 && lowerId[0] >= 'a' && lowerId[0] <= 'c' && lowerId[2] == '_'
            && ((lowerId[1] >= '0' && lowerId[1] <= '9') || lowerId[1] == 'x');
    }

    void setGroup(mwmp::QuestInfo& quest, const std::string& id)
    {
        const size_t colon = quest.mName.find(": ");
        if (colon != std::string::npos && colon > 0 && colon <= sMaxGroupLength && colon + 2 < quest.mName.size())
        {
            quest.mGroup = quest.mName.substr(0, colon);
            quest.mTitle = quest.mName.substr(colon + 2);
            quest.mIcon = sDefaultIcon;
            for (const Group& group : sGroups)
            {
                if (Misc::StringUtils::ciEqual(quest.mGroup, group.mName))
                    quest.mIcon = group.mIcon;
            }
            return;
        }

        quest.mTitle = quest.mName;
        const std::string lowerId = Misc::StringUtils::lowerCase(id);
        const auto found = std::find_if(std::begin(sIdGroups), std::end(sIdGroups),
            [&] (const IdGroup& group) { return lowerId.compare(0, std::string(group.mStart).size(), group.mStart) == 0; });
        const Group& group = isMainQuest(lowerId) ? sMainQuestGroup : found != std::end(sIdGroups) ? found->mGroup : sOtherGroup;
        quest.mGroup = group.mName;
        quest.mIcon = group.mIcon;
    }

    /// Translated games mark links to topics as @topic#, with some special characters
    std::string withoutLinks(std::string text)
    {
        size_t begin = 0;
        while ((begin = text.find('@', begin)) != std::string::npos)
        {
            const size_t end = text.find('#', begin);
            if (end == std::string::npos)
                break;
            text.erase(end, 1);
            text.erase(begin, 1);
        }
        const char pseudoAsterisk = 127;
        text.erase(std::remove(text.begin(), text.end(), pseudoAsterisk), text.end());
        return text;
    }

    std::string getDate(const MWDialogue::StampedJournalEntry& entry)
    {
        static const std::string day = MyGUI::LanguageManager::getInstance().replaceTags("#{sDay}");
        std::ostringstream date;
        date << entry.mDayOfMonth << ' ' << MWBase::Environment::get().getWorld()->getMonthName(entry.mMonth)
            << " (" << day << ' ' << entry.mDay << ')';
        return date.str();
    }

    boost::filesystem::path getPath()
    {
        static const boost::filesystem::path path = Files::ConfigurationManager(true).getUserConfigPath() / sFileName;
        return path;
    }

    std::vector<std::string> splitLine(const std::string& line)
    {
        std::vector<std::string> fields;
        std::istringstream stream(line);
        for (std::string field; std::getline(stream, field, '\t');)
            fields.push_back(field);
        return fields;
    }
}

std::vector<mwmp::QuestInfo> mwmp::readQuests()
{
    MWBase::Journal* journal = MWBase::Environment::get().getJournal();
    std::vector<QuestInfo> quests;
    std::vector<size_t> lastEntries;                    // of the quests, for sorting
    std::map<std::string, size_t> numberOfName;         // lower case name -> place in quests
    std::map<std::string, size_t> numberOfId;

    for (auto quest = journal->questBegin(); quest != journal->questEnd(); ++quest)
    {
        // Entries of quests without a name go together
        const std::string name = quest->second.getName();
        const auto known = numberOfName.emplace(Misc::StringUtils::lowerCase(name), quests.size());
        if (known.second)
        {
            QuestInfo info;
            info.mName = name;
            if (name.empty())
            {
                info.mTitle = "Other notes";
                info.mGroup = sNotesGroup.mName;
                info.mIcon = sNotesGroup.mIcon;
            }
            else
                setGroup(info, quest->first);
            quests.push_back(info);
            lastEntries.push_back(0);
        }
        const size_t number = known.first->second;
        numberOfId[quest->first] = number;
        if (!name.empty() && quest->second.isFinished())
            quests[number].mIsFinished = true;
    }

    size_t position = 0;
    for (auto entry = journal->begin(); entry != journal->end(); ++entry)
    {
        ++position;
        const auto number = numberOfId.find(entry->mTopic);
        if (number == numberOfId.end())
            continue;
        QuestInfo& quest = quests[number->second];
        quest.mEntries.push_back({ getDate(*entry), withoutLinks(entry->getText()) });
        // Other notes stay at the end
        lastEntries[number->second] = quest.mName.empty() ? 0 : position;
    }

    std::vector<size_t> order;
    for (size_t i = 0; i < quests.size(); ++i)
    {
        if (!quests[i].mEntries.empty())
            order.push_back(i);
    }
    std::sort(order.begin(), order.end(), [&] (size_t left, size_t right) { return lastEntries[left] > lastEntries[right]; });

    std::vector<QuestInfo> sorted;
    for (size_t number : order)
    {
        QuestInfo& quest = quests[number];
        std::string text = quest.mGroup + " " + quest.mTitle;
        for (const QuestInfo::Entry& entry : quest.mEntries)
            text += " " + entry.mText;
        quest.mSearchText = Misc::StringUtils::lowerCase(text);
        sorted.push_back(std::move(quest));
    }
    return sorted;
}

void mwmp::QuestMarks::setCharacter(const std::string& name)
{
    if (name == mCharacter)
        return;
    mCharacter = name;
    load();
}

void mwmp::QuestMarks::follow(const std::string& quest)
{
    if (quest == mFollowed)
        return;
    mFollowed = quest;
    save();
}

void mwmp::QuestMarks::setHidden(const std::string& quest, bool hidden)
{
    if (hidden)
        mHidden.insert(quest);
    else
        mHidden.erase(quest);
    if (hidden && quest == mFollowed)
        mFollowed.clear();
    save();
}

// Every line is "<character>\t<follow or hide>\t<quest>"
void mwmp::QuestMarks::load()
{
    mFollowed.clear();
    mHidden.clear();
    boost::filesystem::ifstream file(getPath());
    for (std::string line; std::getline(file, line);)
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const std::vector<std::string> fields = splitLine(line);
        if (fields.size() != 3 || fields[0] != mCharacter)
            continue;
        if (fields[1] == "follow")
            mFollowed = fields[2];
        else if (fields[1] == "hide")
            mHidden.insert(fields[2]);
    }
}

void mwmp::QuestMarks::save() const
{
    if (mCharacter.empty())
        return;

    // Keep what other characters marked
    std::string others;
    {
        boost::filesystem::ifstream file(getPath());
        for (std::string line; std::getline(file, line);)
        {
            const std::vector<std::string> fields = splitLine(line);
            if (fields.size() == 3 && fields[0] != mCharacter)
                others += line + "\n";
        }
    }

    boost::filesystem::ofstream file(getPath(), std::ios::trunc);
    file << others;
    if (!mFollowed.empty())
        file << mCharacter << "\tfollow\t" << mFollowed << "\n";
    for (const std::string& quest : mHidden)
        file << mCharacter << "\thide\t" << quest << "\n";
    file.close();
    if (!file)
        LOG_MESSAGE_SIMPLE(TimedLog::LOG_WARN, "Can't save the followed and hidden quests in %s", getPath().string().c_str());
}
