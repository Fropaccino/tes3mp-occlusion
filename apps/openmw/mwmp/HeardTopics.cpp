#include "HeardTopics.hpp"

#include <exception>
#include <sstream>
#include <vector>

#include <components/esm/journalentry.hpp>
#include <components/esm/loaddial.hpp>
#include <components/openmw-mp/TimedLog.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/journal.hpp"
#include "../mwbase/world.hpp"

#include "../mwworld/esmstore.hpp"

#include "GUIController.hpp"
#include "LocalPlayer.hpp"
#include "Main.hpp"

namespace
{
    const float sCheckInterval = 0.5f;
    // Longer reports are split up
    const size_t sMaxReport = 8000;

    std::string escape(const std::string& text)
    {
        std::string result;
        result.reserve(text.size());
        for (char c : text)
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

    std::vector<std::string> splitFields(const std::string& line)
    {
        std::vector<std::string> fields(1);
        for (size_t i = 0; i < line.size(); ++i)
        {
            if (line[i] == '\t')
                fields.emplace_back();
            else if (line[i] == '\\' && i + 1 < line.size())
            {
                const char next = line[++i];
                fields.back() += next == 't' ? '\t' : next == 'n' ? '\n' : next == 'r' ? '\r' : next;
            }
            else
                fields.back() += line[i];
        }
        return fields;
    }

    /// The answer as it stands in the game data, or nullptr if there is no such answer (any more)
    const std::string* findResponse(const std::string& topic, const std::string& infoId)
    {
        const ESM::Dialogue* dialogue =
            MWBase::Environment::get().getWorld()->getStore().get<ESM::Dialogue>().search(topic);
        if (dialogue == nullptr || dialogue->mType != ESM::Dialogue::Topic)
            return nullptr;

        for (const ESM::DialInfo& info : dialogue->mInfo)
            if (info.mId == infoId)
                return &info.mResponse;
        return nullptr;
    }
}

namespace mwmp
{
    void HeardTopics::restore(const std::string& message)
    {
        MWBase::Journal* journal = MWBase::Environment::get().getJournal();
        std::istringstream stream(message);
        std::string line;
        std::getline(stream, line);
        const bool isLast = line != "1";
        int count = 0;

        while (std::getline(stream, line))
        {
            const std::vector<std::string> fields = splitFields(line);
            if (fields.size() < 3)
                continue;

            // A mod with this answer may be gone
            const std::string* response = findResponse(fields[0], fields[1]);
            if (response == nullptr)
                continue;

            try
            {
                ESM::JournalEntry entry;
                entry.mType = ESM::JournalEntry::Type_Topic;
                entry.mTopic = fields[0];
                entry.mInfo = fields[1];
                entry.mActorName = fields[2];
                entry.mText = fields.size() > 3 ? fields[3] : *response;
                journal->restoreTopicResponse(entry);
                mKnown.emplace(fields[0], fields[1]);
                ++count;
            }
            catch (const std::exception& e)
            {
                LOG_MESSAGE_SIMPLE(TimedLog::LOG_WARN, "Could not put back an answer about %s: %s", fields[0].c_str(),
                    e.what());
            }
        }

        LOG_MESSAGE_SIMPLE(TimedLog::LOG_INFO, "Put %d answers back into the journal's topics", count);
        if (isLast)
        {
            mRestored = true;
            // Also look for what was heard before this message came
            mRevision = journal->getTopicRevision() - 1;
        }
    }

    void HeardTopics::update(float dt)
    {
        if (!mRestored || !Main::get().getLocalPlayer()->isLoggedIn())
            return;

        mTimeToCheck -= dt;
        if (mTimeToCheck > 0)
            return;
        mTimeToCheck = sCheckInterval;

        const MWBase::Journal* journal = MWBase::Environment::get().getJournal();
        const unsigned int revision = journal->getTopicRevision();
        if (revision == mRevision)
            return;
        mRevision = revision;

        // An empty journal was cleared because the game ends, that's nothing to tell
        if (journal->topicBegin() == journal->topicEnd())
            return;

        std::string report;
        const auto send = [&report] ()
        {
            if (!report.empty())
                Main::get().getGUIController()->sendGuiAnswer(sMessageId, report);
            report.clear();
        };
        const auto add = [&report, &send] (const std::string& line)
        {
            if (report.size() + line.size() > sMaxReport)
                send();
            report += line + "\n";
        };

        std::set<std::pair<std::string, std::string>> current;
        for (auto topic = journal->topicBegin(); topic != journal->topicEnd(); ++topic)
        {
            for (const MWDialogue::Entry& entry : topic->second)
            {
                const std::pair<std::string, std::string> key(topic->first, entry.mInfoId);
                current.insert(key);
                if (mKnown.count(key) != 0)
                    continue;

                std::string line = escape(key.first) + "\t" + escape(key.second) + "\t" + escape(entry.mActorName);
                const std::string* response = findResponse(key.first, key.second);
                const std::string text = entry.getText();
                if (response == nullptr || *response != text)
                    line += "\t" + escape(text);
                add(line);
            }
        }

        for (const auto& key : mKnown)
            if (current.count(key) == 0)
                add("-\t" + escape(key.first) + "\t" + escape(key.second));

        send();
        mKnown.swap(current);
    }
}
