#ifndef OPENMW_MOVEMENTSMOOTHER_HPP
#define OPENMW_MOVEMENTSMOOTHER_HPP

#include <cstdint>
#include <deque>
#include <vector>

#include <components/esm/defs.hpp>

namespace mwmp
{
    /// Plays back the movement of another player evenly, however unevenly their position packets arrive.
    ///
    /// Every position packet carries the time at which it was sent, on the sender's clock. The player is shown slightly
    /// in the past, at a delay that follows how late packets have been lately: a few hundredths of a second on a good
    /// connection, more on a bad one. When packets stay away for longer than that, the player carries on for a moment
    /// in the same direction and then waits, instead of standing still and jumping ahead.
    class MovementSmoother
    {
    public:
        /// The sending time travels in the sideways lean of the movement (direction.rot[1]), which players never use.
        /// It is far too small to be visible in a game that takes it for an angle.
        static float encodeTime(uint32_t milliseconds);
        /// @return false if the value isn't a sending time, i.e. the packet is from a game that doesn't add one
        static bool decodeTime(float value, uint32_t& milliseconds);

        MovementSmoother();

        /// Forget everything, e.g. because the player has been teleported.
        void clear();
        bool isActive() const { return !mSamples.empty(); }

        /// @param now Seconds on our own clock
        void receive(uint32_t sentMilliseconds, const ESM::Position& position, const ESM::Position& direction, double now);

        /// Move on to the present and get where the player should be shown. Only valid if isActive().
        void update(double now, float dt, ESM::Position& position, ESM::Position& direction);

        /// The current delay in seconds, for testing
        double getDelay() const { return mDelay; }

    private:
        struct Sample
        {
            double mTime; // on the sender's clock, in seconds
            ESM::Position mPosition;
            ESM::Position mDirection;
        };

        void noteArrival(double time, double now);
        void evaluate(double time, ESM::Position& position, ESM::Position& direction) const;

        std::deque<Sample> mSamples;
        uint32_t mLastSent;

        // Difference between our clock and the sender's for the packets that took the shortest time
        double mBestOffset;
        double mPreviousBestOffset;
        double mBestOffsetSince;

        std::vector<float> mLateness; // ring buffer, how much longer than the quickest ones recent packets took
        size_t mNextLateness;
        double mInterval; // usual time between packets while moving

        double mDelay;
        double mPlayTime; // on the sender's clock
        bool mPlaying;

        ESM::Position mShown;
        bool mHasShown;
        bool mReceivedSinceUpdate;
        float mCorrection[3]; // what is left of the difference between a guessed position and the real one
    };
}

#endif
