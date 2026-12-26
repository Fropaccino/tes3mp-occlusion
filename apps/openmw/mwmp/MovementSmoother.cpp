#include "MovementSmoother.hpp"

#include <algorithm>
#include <cmath>

namespace
{
    const uint32_t sClockRange = 1u << 22; // milliseconds until the sending time starts over, about 70 minutes
    const float sTimeScale = 1.f / (1ull << 42);

    const size_t sLatenessCount = 256;
    const double sOffsetWindow = 10.0;
    const double sResyncLateness = 2.0;

    const double sMaxDelay = 0.35;
    const double sMaxGuess = 0.15; // how long to carry on without new packets
    const float sTeleportDistance = 500.f;

    double getSquaredDistance(const ESM::Position& a, const ESM::Position& b)
    {
        double sum = 0;
        for (int i = 0; i < 3; ++i)
            sum += (a.pos[i] - b.pos[i]) * (a.pos[i] - b.pos[i]);
        return sum;
    }

    bool isIdle(const ESM::Position& direction)
    {
        return direction.pos[0] == 0 && direction.pos[1] == 0 && direction.pos[2] == 0;
    }

    float interpolateAngle(float from, float to, float factor)
    {
        const float pi = 3.14159265f;
        return from + std::remainder(to - from, 2 * pi) * factor;
    }
}

namespace mwmp
{
    float MovementSmoother::encodeTime(uint32_t milliseconds)
    {
        return (milliseconds % sClockRange + 1) * sTimeScale;
    }

    bool MovementSmoother::decodeTime(float value, uint32_t& milliseconds)
    {
        const float scaled = value / sTimeScale;
        if (!(scaled >= 1.f && scaled <= static_cast<float>(sClockRange)) || scaled != std::floor(scaled))
            return false;

        milliseconds = static_cast<uint32_t>(scaled) - 1;
        return true;
    }

    MovementSmoother::MovementSmoother()
        : mLastSent(0), mBestOffset(0), mPreviousBestOffset(0), mBestOffsetSince(0), mNextLateness(0)
        , mInterval(0.033), mDelay(0.05), mPlayTime(0), mPlaying(false), mHasShown(false), mReceivedSinceUpdate(false)
        , mCorrection{0, 0, 0}
    {
    }

    void MovementSmoother::clear()
    {
        // What we know about the connection stays valid
        mSamples.clear();
        mPlaying = false;
        mHasShown = false;
        mReceivedSinceUpdate = false;
        std::fill(mCorrection, mCorrection + 3, 0.f);
    }

    void MovementSmoother::noteArrival(double time, double now)
    {
        const double offset = now - time;
        const double lateness = offset - std::min(mBestOffset, mPreviousBestOffset);

        // The first packet, or the clocks no longer match: start measuring again
        if (mLateness.empty() || std::abs(lateness) > sResyncLateness)
        {
            mLateness.clear();
            mNextLateness = 0;
            mBestOffset = mPreviousBestOffset = offset;
            mBestOffsetSince = now;
            mPlaying = false;
        }
        else if (now - mBestOffsetSince > sOffsetWindow)
        {
            mPreviousBestOffset = mBestOffset;
            mBestOffset = offset;
            mBestOffsetSince = now;
        }
        else
            mBestOffset = std::min(mBestOffset, offset);

        const float newLateness = static_cast<float>(offset - std::min(mBestOffset, mPreviousBestOffset));
        if (mLateness.size() < sLatenessCount)
            mLateness.push_back(newLateness);
        else
        {
            mLateness[mNextLateness] = newLateness;
            mNextLateness = (mNextLateness + 1) % sLatenessCount;
        }

        // Wait long enough for nearly all packets, not for the odd one that takes forever
        std::vector<float> sorted(mLateness);
        const auto nth = sorted.begin() + (sorted.size() - 1) * 95 / 100;
        std::nth_element(sorted.begin(), nth, sorted.end());
        mDelay = std::min(*nth + mInterval, sMaxDelay);
    }

    void MovementSmoother::receive(uint32_t sentMilliseconds, const ESM::Position& position,
        const ESM::Position& direction, double now)
    {
        Sample sample;
        sample.mPosition = position;
        sample.mDirection = direction;
        sample.mDirection.rot[1] = 0;

        if (mSamples.empty())
            sample.mTime = sentMilliseconds / 1000.0;
        else
        {
            const uint32_t passed = (sentMilliseconds + sClockRange - mLastSent) % sClockRange;
            sample.mTime = mSamples.back().mTime + passed / 1000.0;

            const bool isTeleport = getSquaredDistance(mSamples.back().mPosition, position) > sTeleportDistance * sTeleportDistance;

            if (passed == 0 && !isTeleport)
            {
                mSamples.back() = sample;
                mReceivedSinceUpdate = true;
                return;
            }

            const Sample last = mSamples.back();
            const double gap = sample.mTime - last.mTime;

            if (isTeleport)
                clear();
            // Nothing is sent while a player stands still, so they only started moving just before this packet
            else if (gap > (isIdle(last.mDirection) ? 0.12 : 0.5))
            {
                Sample start = last;
                start.mTime = sample.mTime - mInterval;
                mSamples.push_back(start);
            }
            else
                mInterval += (std::min(gap, 0.1) - mInterval) * 0.05;
        }

        mLastSent = sentMilliseconds;
        noteArrival(sample.mTime, now);
        mSamples.push_back(sample);
        mReceivedSinceUpdate = true;
    }

    void MovementSmoother::evaluate(double time, ESM::Position& position, ESM::Position& direction) const
    {
        const Sample& last = mSamples.back();

        if (time <= mSamples.front().mTime || mSamples.size() == 1)
        {
            const Sample& sample = time <= mSamples.front().mTime ? mSamples.front() : last;
            position = sample.mPosition;
            direction = sample.mDirection;
            return;
        }

        if (time >= last.mTime)
        {
            position = last.mPosition;
            direction = last.mDirection;

            if (isIdle(last.mDirection))
                return;

            // The player was still moving when we last heard from them, so carry on for a moment
            const Sample* earlier = &mSamples.front();
            for (const Sample& sample : mSamples)
            {
                if (last.mTime - sample.mTime < 0.08)
                    break;
                earlier = &sample;
            }

            const double span = last.mTime - earlier->mTime;
            const double ahead = time - last.mTime;
            if (span > 0.01 && span < 0.5)
            {
                // Slow down towards the end instead of stopping dead
                const double guess = sMaxGuess * (1 - std::exp(-ahead / sMaxGuess));
                for (int i = 0; i < 3; ++i)
                    position.pos[i] += static_cast<float>((last.mPosition.pos[i] - earlier->mPosition.pos[i]) / span * guess);
            }

            // Don't run on the spot
            if (ahead > 2 * sMaxGuess)
                direction = ESM::Position{{0, 0, 0}, {0, 0, 0}};
            else
                std::fill(direction.rot, direction.rot + 3, 0.f);
            return;
        }

        const auto next = std::upper_bound(mSamples.begin(), mSamples.end(), time,
            [] (double value, const Sample& sample) { return value < sample.mTime; });
        const auto previous = next - 1;
        const float factor = static_cast<float>((time - previous->mTime) / (next->mTime - previous->mTime));

        for (int i = 0; i < 3; ++i)
        {
            position.pos[i] = previous->mPosition.pos[i] + (next->mPosition.pos[i] - previous->mPosition.pos[i]) * factor;
            position.rot[i] = interpolateAngle(previous->mPosition.rot[i], next->mPosition.rot[i], factor);
        }

        direction = next->mDirection;
        // The packet about stopping still covers the last bit of the way
        if (isIdle(direction) && getSquaredDistance(previous->mPosition, next->mPosition) > 1)
            direction = previous->mDirection;
    }

    void MovementSmoother::update(double now, float dt, ESM::Position& position, ESM::Position& direction)
    {
        const double target = now - std::min(mBestOffset, mPreviousBestOffset) - mDelay;
        const double error = target - (mPlayTime + dt);
        const double previousPlayTime = mPlayTime;

        const bool isWaiting = isIdle(mSamples.back().mDirection) && mPlayTime >= mSamples.back().mTime;

        if (!mPlaying || isWaiting || std::abs(error) > 0.5)
            mPlayTime = target;
        else // Catch up or fall back gradually, so that nobody visibly speeds up or slows down
            mPlayTime += dt + std::max(-0.15 * dt, std::min(error * 2 * dt, 0.25 * dt));

        // Never play anything twice
        if (mPlaying)
            mPlayTime = std::max(mPlayTime, previousPlayTime);
        mPlaying = true;

        // If we had to guess where the player went, get from there to where they really are without a jump
        if (mReceivedSinceUpdate && mHasShown)
        {
            ESM::Position actual;
            evaluate(previousPlayTime, actual, direction);
            if (getSquaredDistance(mShown, actual) < sTeleportDistance * sTeleportDistance)
            {
                for (int i = 0; i < 3; ++i)
                    mCorrection[i] = mShown.pos[i] - actual.pos[i];
            }
            else
                std::fill(mCorrection, mCorrection + 3, 0.f);
        }
        mReceivedSinceUpdate = false;

        evaluate(mPlayTime, position, direction);

        const float fade = std::exp(-dt * 5.f);
        for (int i = 0; i < 3; ++i)
        {
            mCorrection[i] *= fade;
            position.pos[i] += mCorrection[i];
        }

        mShown = position;
        mHasShown = true;

        // Keep a little of the past to know the speed
        while (mSamples.size() > 2 && mSamples[1].mTime < std::min(mPlayTime, mSamples.back().mTime) - 0.2)
            mSamples.pop_front();
    }
}
