#include "journalimp.hpp"

#include <iterator>

#include <components/esm/esmwriter.hpp>
#include <components/esm/esmreader.hpp>
#include <components/esm/queststate.hpp>
#include <components/esm/journalentry.hpp>

#include "../mwworld/esmstore.hpp"
#include "../mwworld/class.hpp"

#include "../mwbase/environment.hpp"
#include "../mwbase/world.hpp"
#include "../mwbase/windowmanager.hpp"

#include "../mwgui/messagebox.hpp"

/*
    Start of tes3mp addition

    Includes for keeping heard topic responses in a local file
*/
#include <map>
#include <set>
#include <vector>

#include <boost/filesystem.hpp>
#include <boost/filesystem/fstream.hpp>

#include <components/debug/debuglog.hpp>
#include <components/files/configurationmanager.hpp>
#include <components/misc/stringops.hpp>

#include "../mwmp/Main.hpp"
/*
    End of tes3mp addition
*/


/*
    Start of tes3mp addition

    TES3MP's server only stores topic IDs, so a relog gave back the topics in dialogue but left
    the journal's Topics tab empty. The client now writes every topic response the player hears
    to <user data>/tes3mp-topics/<server>_<character>.txt and puts them back when the server
    sends the player's known topics at login.

    One line per response: topic, info ID, actor name and text, separated by tabs,
    with backslash escapes for tabs, line breaks and backslashes.
*/
namespace
{
    struct StoredTopicResponse
    {
        std::string topic;
        std::string infoId;
        std::string actorName;
        std::string text;
    };

    struct TopicResponseFile
    {
        std::vector<StoredTopicResponse> responses;
        std::set<std::pair<std::string, std::string>> known;
    };

    std::map<std::string, TopicResponseFile> topicResponseFiles;
    bool restoringTopicResponses = false;

    std::string escapeField(const std::string& value)
    {
        std::string result;
        result.reserve(value.size());
        for (char c : value)
        {
            switch (c)
            {
                case '\\': result += "\\\\"; break;
                case '\t': result += "\\t"; break;
                case '\n': result += "\\n"; break;
                case '\r': result += "\\r"; break;
                default: result += c;
            }
        }
        return result;
    }

    std::string unescapeField(const std::string& value)
    {
        std::string result;
        result.reserve(value.size());
        for (size_t i = 0; i < value.size(); ++i)
        {
            if (value[i] == '\\' && i + 1 < value.size())
            {
                char next = value[++i];
                if (next == 't') result += '\t';
                else if (next == 'n') result += '\n';
                else if (next == 'r') result += '\r';
                else result += next;
            }
            else
                result += value[i];
        }
        return result;
    }

    std::string safeFileNamePart(const std::string& value)
    {
        std::string result;
        for (char c : Misc::StringUtils::lowerCase(value))
        {
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.')
                result += c;
            else
                result += '_';
        }
        return result;
    }

    // Returns an empty path when there's no connection or no character name yet
    boost::filesystem::path getTopicResponsePath()
    {
        if (!mwmp::Main::isInitialized())
            return boost::filesystem::path();

        MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
        if (player.isEmpty())
            return boost::filesystem::path();

        std::string playerName = player.getClass().getName(player);
        if (playerName.empty())
            return boost::filesystem::path();

        static boost::filesystem::path folder;
        if (folder.empty())
        {
            Files::ConfigurationManager cfgMgr(true);
            folder = cfgMgr.getUserDataPath() / "tes3mp-topics";
        }

        return folder / (safeFileNamePart(mwmp::Main::get().getServerAddress()) + "_" +
            safeFileNamePart(playerName) + ".txt");
    }

    TopicResponseFile& loadTopicResponseFile(const boost::filesystem::path& path)
    {
        auto found = topicResponseFiles.find(path.string());
        if (found != topicResponseFiles.end())
            return found->second;

        TopicResponseFile& file = topicResponseFiles[path.string()];

        boost::filesystem::ifstream stream(path);
        std::string line;
        while (stream && std::getline(stream, line))
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();

            std::vector<std::string> fields;
            size_t start = 0;
            while (true)
            {
                size_t tab = line.find('\t', start);
                fields.push_back(unescapeField(line.substr(start, tab == std::string::npos ? std::string::npos : tab - start)));
                if (tab == std::string::npos)
                    break;
                start = tab + 1;
            }

            if (fields.size() != 4 || fields[0].empty() || fields[1].empty())
                continue;

            if (!file.known.insert(std::make_pair(fields[0], fields[1])).second)
                continue;

            file.responses.push_back({ fields[0], fields[1], fields[2], fields[3] });
        }

        return file;
    }

    void storeTopicResponse(const MWDialogue::JournalEntry& entry)
    {
        try
        {
            boost::filesystem::path path = getTopicResponsePath();
            if (path.empty())
                return;

            TopicResponseFile& file = loadTopicResponseFile(path);
            if (!file.known.insert(std::make_pair(entry.mTopic, entry.mInfoId)).second)
                return;

            file.responses.push_back({ entry.mTopic, entry.mInfoId, entry.mActorName, entry.mText });

            boost::filesystem::create_directories(path.parent_path());
            boost::filesystem::ofstream stream(path, std::ios::app | std::ios::binary);
            stream << escapeField(entry.mTopic) << '\t' << escapeField(entry.mInfoId) << '\t'
                << escapeField(entry.mActorName) << '\t' << escapeField(entry.mText) << '\n';
        }
        catch (const std::exception& e)
        {
            Log(Debug::Warning) << "Could not save topic response for " << entry.mTopic << ": " << e.what();
        }
    }
}
/*
    End of tes3mp addition
*/

namespace MWDialogue
{
    Quest& Journal::getQuest (const std::string& id)
    {
        TQuestContainer::iterator iter = mQuests.find (id);

        if (iter==mQuests.end())
        {
            std::pair<TQuestContainer::iterator, bool> result =
                mQuests.insert (std::make_pair (id, Quest (id)));

            iter = result.first;
        }

        return iter->second;
    }

    Topic& Journal::getTopic (const std::string& id)
    {
        TTopicContainer::iterator iter = mTopics.find (id);

        if (iter==mTopics.end())
        {
            std::pair<TTopicContainer::iterator, bool> result
                = mTopics.insert (std::make_pair (id, Topic (id)));

            iter = result.first;
        }

        return iter->second;
    }

    bool Journal::isThere (const std::string& topicId, const std::string& infoId) const
    {
        if (const ESM::Dialogue *dialogue =
            MWBase::Environment::get().getWorld()->getStore().get<ESM::Dialogue>().search (topicId))
        {
            if (infoId.empty())
                return true;

            for (ESM::Dialogue::InfoContainer::const_iterator iter (dialogue->mInfo.begin());
                iter!=dialogue->mInfo.end(); ++iter)
                if (iter->mId == infoId)
                    return true;
        }

        return false;
    }

    Journal::Journal()
    {}

    void Journal::clear()
    {
        mJournal.clear();
        mQuests.clear();
        mTopics.clear();
    }

    /*
        Start of tes3mp addition

        Make it possible to check whether a journal entry already exists from elsewhere in the code
    */
    bool Journal::hasEntry(const std::string& id, int index)
    {
        std::string infoId = JournalEntry::idFromIndex(id, index);
        for (TEntryIter i = mJournal.begin(); i != mJournal.end(); ++i)
            if (i->mTopic == id && i->mInfoId == infoId)
                return true;

        return false;
    }
    /*
        End of tes3mp addition
    */

    /*
        Start of tes3mp change (minor)

        Make it possible to override current time when adding journal entries, by adding
        optional timestamp override arguments
    */
    void Journal::addEntry (const std::string& id, int index, const MWWorld::Ptr& actor, int daysPassed, int month, int day)
    /*
        End of tes3mp change (major)
    */
    {
        // bail out if we already have heard this...
        std::string infoId = JournalEntry::idFromIndex (id, index);
        for (TEntryIter i = mJournal.begin (); i != mJournal.end (); ++i)
            if (i->mTopic == id && i->mInfoId == infoId)
            {
                if (getJournalIndex(id) < index)
                {
                    setJournalIndex(id, index);
                    MWBase::Environment::get().getWindowManager()->messageBox ("#{sJournalEntry}");
                }
                return;
            }

        StampedJournalEntry entry = StampedJournalEntry::makeFromQuest (id, index, actor);

        /*
            Start of tes3mp addition

            Override the entry's timestamp if provided with valid time arguments
        */
        if (daysPassed != -1 && month != -1 && day != -1)
        {
            entry.mDay = daysPassed;
            entry.mMonth = month;
            entry.mDayOfMonth = day;
        }
        /*
            End of tes3mp addition
        */

        Quest& quest = getQuest (id);
        quest.addEntry (entry); // we are doing slicing on purpose here

        // there is no need to show empty entries in journal
        if (!entry.getText().empty())
        {
            mJournal.push_back (entry);
            MWBase::Environment::get().getWindowManager()->messageBox ("#{sJournalEntry}");
        }
    }

    void Journal::setJournalIndex (const std::string& id, int index)
    {
        Quest& quest = getQuest (id);

        quest.setIndex (index);
    }

    void Journal::addTopic (const std::string& topicId, const std::string& infoId, const MWWorld::Ptr& actor)
    {
        Topic& topic = getTopic (topicId);

        JournalEntry entry(topicId, infoId, actor);
        entry.mActorName = actor.getClass().getName(actor);
        topic.addEntry (entry);

        /*
            Start of tes3mp addition

            Remember this response so it can be put back in the Topics tab after a relog
        */
        if (!restoringTopicResponses)
            storeTopicResponse(entry);
        /*
            End of tes3mp addition
        */
    }

    /*
        Start of tes3mp addition

        Refill the journal's Topics tab after a relog: put back the topic responses this
        character has already heard, which the client keeps in a local file
    */
    void Journal::restoreTopicResponses(const std::string& topicId)
    {
        try
        {
            boost::filesystem::path path = getTopicResponsePath();
            if (path.empty())
                return;

            const MWWorld::Store<ESM::Dialogue>& dialogues =
                MWBase::Environment::get().getWorld()->getStore().get<ESM::Dialogue>();

            // Skip topics whose dialogue record no longer exists, e.g. after a mod was removed
            if (dialogues.search(topicId) == nullptr)
                return;

            TopicResponseFile& file = loadTopicResponseFile(path);
            restoringTopicResponses = true;

            for (const StoredTopicResponse& stored : file.responses)
            {
                if (stored.topic != topicId)
                    continue;

                ESM::JournalEntry record;
                record.mType = ESM::JournalEntry::Type_Topic;
                record.mTopic = stored.topic;
                record.mInfo = stored.infoId;
                record.mActorName = stored.actorName;
                record.mText = stored.text;

                getTopic(topicId).addEntry(JournalEntry(record));
            }
        }
        catch (const std::exception& e)
        {
            Log(Debug::Warning) << "Could not restore topic responses for " << topicId << ": " << e.what();
        }

        restoringTopicResponses = false;
    }
    /*
        End of tes3mp addition
    */

    void Journal::removeLastAddedTopicResponse(const std::string &topicId, const std::string &actorName)
    {
        Topic& topic = getTopic (topicId);

        topic.removeLastAddedResponse(actorName);

        if (topic.begin() == topic.end())
            mTopics.erase(mTopics.find(topicId)); // All responses removed -> remove topic
    }

    int Journal::getJournalIndex (const std::string& id) const
    {
        TQuestContainer::const_iterator iter = mQuests.find (id);

        if (iter==mQuests.end())
            return 0;

        return iter->second.getIndex();
    }

    Journal::TEntryIter Journal::begin() const
    {
        return mJournal.begin();
    }

    Journal::TEntryIter Journal::end() const
    {
        return mJournal.end();
    }

    Journal::TQuestIter Journal::questBegin() const
    {
        return mQuests.begin();
    }

    Journal::TQuestIter Journal::questEnd() const
    {
        return mQuests.end();
    }

    Journal::TTopicIter Journal::topicBegin() const
    {
        return mTopics.begin();
    }

    Journal::TTopicIter Journal::topicEnd() const
    {
        return mTopics.end();
    }

    int Journal::countSavedGameRecords() const
    {
        int count = static_cast<int> (mQuests.size());

        for (TQuestIter iter (mQuests.begin()); iter!=mQuests.end(); ++iter)
            count += std::distance (iter->second.begin(), iter->second.end());

        count += std::distance (mJournal.begin(), mJournal.end());

        for (TTopicIter iter (mTopics.begin()); iter!=mTopics.end(); ++iter)
            count += std::distance (iter->second.begin(), iter->second.end());

        return count;
    }

    void Journal::write (ESM::ESMWriter& writer, Loading::Listener& progress) const
    {
        for (TQuestIter iter (mQuests.begin()); iter!=mQuests.end(); ++iter)
        {
            const Quest& quest = iter->second;

            ESM::QuestState state;
            quest.write (state);
            writer.startRecord (ESM::REC_QUES);
            state.save (writer);
            writer.endRecord (ESM::REC_QUES);

            for (Topic::TEntryIter entryIter (quest.begin()); entryIter!=quest.end(); ++entryIter)
            {
                ESM::JournalEntry entry;
                entry.mType = ESM::JournalEntry::Type_Quest;
                entry.mTopic = quest.getTopic();
                entryIter->write (entry);
                writer.startRecord (ESM::REC_JOUR);
                entry.save (writer);
                writer.endRecord (ESM::REC_JOUR);
            }
        }

        for (TEntryIter iter (mJournal.begin()); iter!=mJournal.end(); ++iter)
        {
            ESM::JournalEntry entry;
            entry.mType = ESM::JournalEntry::Type_Journal;
            iter->write (entry);
            writer.startRecord (ESM::REC_JOUR);
            entry.save (writer);
            writer.endRecord (ESM::REC_JOUR);
        }

        for (TTopicIter iter (mTopics.begin()); iter!=mTopics.end(); ++iter)
        {
            const Topic& topic = iter->second;

            for (Topic::TEntryIter entryIter (topic.begin()); entryIter!=topic.end(); ++entryIter)
            {
                ESM::JournalEntry entry;
                entry.mType = ESM::JournalEntry::Type_Topic;
                entry.mTopic = topic.getTopic();
                entryIter->write (entry);
                writer.startRecord (ESM::REC_JOUR);
                entry.save (writer);
                writer.endRecord (ESM::REC_JOUR);
            }
        }
    }

    void Journal::readRecord (ESM::ESMReader& reader, uint32_t type)
    {
        if (type==ESM::REC_JOUR || type==ESM::REC_JOUR_LEGACY)
        {
            ESM::JournalEntry record;
            record.load (reader);

            if (isThere (record.mTopic, record.mInfo))
                switch (record.mType)
                {
                    case ESM::JournalEntry::Type_Quest:

                        getQuest (record.mTopic).insertEntry (record);
                        break;

                    case ESM::JournalEntry::Type_Journal:

                        mJournal.push_back (record);
                        break;

                    case ESM::JournalEntry::Type_Topic:

                        getTopic (record.mTopic).insertEntry (record);
                        break;
                }
        }
        else if (type==ESM::REC_QUES)
        {
            ESM::QuestState record;
            record.load (reader);

            if (isThere (record.mTopic))
            {
                std::pair<TQuestContainer::iterator, bool> result = mQuests.insert (std::make_pair (record.mTopic, record));
                // reapply quest index, this is to handle users upgrading from only
                // Morrowind.esm (no quest states) to Morrowind.esm + Tribunal.esm
                result.first->second.setIndex(record.mState);
            }
        }
    }
}
