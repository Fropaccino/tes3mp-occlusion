#ifndef OPENMW_VOICESURROUNDINGS_HPP
#define OPENMW_VOICESURROUNDINGS_HPP

#include <cstdint>
#include <memory>
#include <string>

#include <osg/Vec3f>

namespace MWWorld
{
    class Ptr;
}

namespace mwmp
{
    /// Tells the launcher, which plays the voice chat on this computer, how voices should sound where we are:
    /// how much the place echoes, who is behind a wall and who is under water.
    ///
    /// The launcher passes its port in the environment variable MT_VOICE_PORT. Without it this does nothing.
    /// Messages are text in one UDP packet to 127.0.0.1, five times a second:
    ///   VE1
    ///   <echo 0-100>|<distance to the walls in game units>|<1 if we are under water>
    ///   <name>|<how much is in the way 0-100>|<1 if they are under water>     for each player within earshot
    class VoiceSurroundings
    {
    public:
        VoiceSurroundings();
        ~VoiceSurroundings();

        void update(float dt);

    private:
        VoiceSurroundings(const VoiceSurroundings&) = delete;
        VoiceSurroundings& operator=(const VoiceSurroundings&) = delete;

        void measureRoom(const MWWorld::Ptr& player, const osg::Vec3f& head);

        class Socket;
        std::unique_ptr<Socket> mSocket;

        float mTimeToSend;
        float mTimeToMeasure;
        float mEcho;
        float mWallDistance;
    };
}

#endif //OPENMW_VOICESURROUNDINGS_HPP
