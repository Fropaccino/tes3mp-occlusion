#ifndef OPENMW_MECHANICS_ACTORTIMES_H
#define OPENMW_MECHANICS_ACTORTIMES_H

#include <array>
#include <chrono>
#include <cstddef>

namespace MWMechanics
{
    /// Where the time of Actors::update goes, for the "Speed:" lines in the log. Main thread only.
    struct ActorTimes
    {
        enum Part { Effects, Fights, Looking, Ai, Avoiding, Animation, Number };

        static constexpr std::array<const char*, Number> sLabels {{"effects", "fights", "looking", "ai", "avoiding", "animation"}};

        static inline std::array<double, Number> sSums {};
        static inline int sFrames = 0;
        /// Use the cheaper checks? The test build switches this, to compare both in the same place.
        static inline bool sCheaper = true;

        static void reset() { sSums.fill(0); sFrames = 0; }
    };

    /// Adds the time since the last call to a part. Cheaper than a timer for each one.
    class ActorClock
    {
    public:
        ActorClock() : mLast(Clock::now()) {}

        void add(ActorTimes::Part part)
        {
            const Clock::time_point now = Clock::now();
            ActorTimes::sSums[part] += std::chrono::duration<double>(now - mLast).count();
            mLast = now;
        }

    private:
        using Clock = std::chrono::steady_clock;
        Clock::time_point mLast;
    };
}

#endif
