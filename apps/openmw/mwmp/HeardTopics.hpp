#ifndef OPENMW_MWMP_HEARDTOPICS_HPP
#define OPENMW_MWMP_HEARDTOPICS_HPP

#include <set>
#include <string>
#include <utility>

namespace mwmp
{
    /// \brief Keeps the Topics part of the journal from one login to the next
    ///
    /// The server only knows which topics a player can ask about. What people answered stands in the journal, which a
    /// saved game holds, but there are none in multiplayer, so the Topics page was empty again after every login.
    ///
    /// After the login the server sends the answers it knows, in one or more message boxes with the id sMessageId. The
    /// first line is 1 if more of them follow and 0 for the last one. From then on the game tells the server about
    /// every new answer, with GUI answers with the same id.
    ///
    /// Every other line is one answer: topic, info id, name of who said it, separated by tabs. The text comes from the
    /// game data. Only a text with somebody's name, rank and so on filled in is sent along, as a fourth field.
    /// "-", topic, info id: this answer is no longer in the journal (a script took it out).
    /// Tabs, line breaks and backslashes in a field are written as \t, \n, \r and \\.
    class HeardTopics
    {
    public:
        static const int sMessageId = 77795;

        void restore(const std::string& message);

        void update(float dt);

    private:
        bool mRestored = false;
        float mTimeToCheck = 0;
        unsigned int mRevision = 0;
        /// Topic and info id of all answers in the journal that the server knows
        std::set<std::pair<std::string, std::string>> mKnown;
    };
}

#endif
