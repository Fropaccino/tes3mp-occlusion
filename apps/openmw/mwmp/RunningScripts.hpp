#ifndef OPENMW_MWMP_RUNNINGSCRIPTS_HPP
#define OPENMW_MWMP_RUNNINGSCRIPTS_HPP

#include <string>

namespace mwmp
{
    /// \brief Keeps global scripts running from one login to the next
    ///
    /// Quests start global scripts that wait for something: a number of days, the next night's sleep, somebody's
    /// death. A saved game holds them, but there are none in multiplayer, so whatever they waited for never came once
    /// the player had logged out.
    ///
    /// After the login the server sends what the scripts were doing the last time, as a message box with the id
    /// sMessageId (nothing if it doesn't know). From then on the game tells the server what they are doing, with GUI
    /// answers with the same id. What the text looks like is described at GlobalScripts::describe.
    class RunningScripts
    {
    public:
        static const int sMessageId = 77790;

        void restore(const std::string& description);

        void update(float dt);

    private:
        bool mRestored = false;
        float mTimeToCheck = 0;
        float mTimeSinceSent = 0;
        std::string mSentNames;
        std::string mSentText;
    };
}

#endif
