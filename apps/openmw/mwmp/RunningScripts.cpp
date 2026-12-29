#include "RunningScripts.hpp"

#include <components/openmw-mp/TimedLog.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"

#include "../mwscript/globalscripts.hpp"

#include "GUIController.hpp"
#include "LocalPlayer.hpp"
#include "Main.hpp"

namespace
{
    const float sCheckInterval = 1.f;
    // Timers in scripts change all the time, so that alone isn't a reason to send everything at once
    const float sSendInterval = 15.f;
}

namespace mwmp
{
    void RunningScripts::restore(const std::string& description)
    {
        LOG_MESSAGE_SIMPLE(TimedLog::LOG_INFO, "Continuing the scripts of the last session:\n%s", description.c_str());
        MWBase::Environment::get().getScriptManager()->getGlobalScripts().restore(description);
        mRestored = true;
        mTimeToCheck = sCheckInterval;
        mTimeSinceSent = 0;
        mSentNames.clear();
        mSentText.clear();
    }

    void RunningScripts::update(float dt)
    {
        if (!mRestored || !Main::get().getLocalPlayer()->isLoggedIn())
            return;

        mTimeSinceSent += dt;
        mTimeToCheck -= dt;
        if (mTimeToCheck > 0)
            return;
        mTimeToCheck = sCheckInterval;

        const MWScript::GlobalScripts& scripts = MWBase::Environment::get().getScriptManager()->getGlobalScripts();
        std::string names = scripts.describeRunning();
        if (names == mSentNames && mTimeSinceSent < sSendInterval)
            return;

        mSentNames.swap(names);
        mTimeSinceSent = 0;
        std::string text = scripts.describe();
        if (text == mSentText)
            return;
        mSentText.swap(text);
        Main::get().getGUIController()->sendGuiAnswer(sMessageId, mSentText);
    }
}
