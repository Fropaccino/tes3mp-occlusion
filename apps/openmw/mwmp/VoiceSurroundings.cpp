// Before anything that includes windows.h
#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "VoiceSurroundings.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <vector>

#include <components/misc/stringops.hpp>
#include <components/openmw-mp/TimedLog.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/world.hpp"

#include "../mwphysics/collisiontype.hpp"
#include "../mwphysics/raycasting.hpp"

#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"

#include "DedicatedPlayer.hpp"
#include "PlayerList.hpp"

namespace
{
    const float sSendInterval = 0.2f;
    const float sMeasureInterval = 0.5f;
    const float sEarshot = 4600.f;          // a little more than a shout on voice chat carries
    const float sMaxWallDistance = 3000.f;
    const float sSideStep = 70.f;           // how far next to a head sound may pass an obstacle
    const int sSolid = MWPhysics::CollisionType_World | MWPhysics::CollisionType_Door | MWPhysics::CollisionType_HeightMap;

    bool containsAny(const std::string& text, const std::vector<std::string>& parts)
    {
        return std::any_of(parts.begin(), parts.end(),
            [&] (const std::string& part) { return text.find(part) != std::string::npos; });
    }

    // How much a wall, floor or ceiling echoes, going by the set of pieces its model belongs to. Below 0 if it's not
    // part of the building at all.
    float getEchoOfModel(const std::string& model)
    {
        static const std::vector<std::string> rock = { "cave", "_rock", "boulder", "_bldr", "stalag" };
        static const std::vector<std::string> bareStone = {
            // caves and mines
            "_stal", "_stl", "_lava_", "_mold_", "_mud_", "_py_", "_icesheet", "_kwama", "_mine",
            // ruins, tombs, strongholds and sewers
            "_dwrv", "_dwe", "_dae", "_strong", "_velothi", "_sewer", "_swr", "_om_", "_omc_", "_sotha", "_nec_",
            "_crypt", "_crpt", "_tomb", "_ar_", "_impruin", "_impbig", "_dreu", "_skyrend", "_arena", "_v_plaza",
            "_ruin", "_dng", "_alt_", "_bar_", "_rm_", "_cvn", "_cvr", "_prison", "_dungeon"
        };
        // Lived-in stone buildings: temples, Vivec, Mournhold and Imperial forts
        static const std::vector<std::string> furnishedStone = {
            "_v_", "_vs_", "_vsl_", "_mh_", "_imp", "_ind_", "_indc_", "_cpl_", "_c_stone"
        };

        const size_t slash = model.find_last_of("\\/");
        const std::string name = "_" + (slash == std::string::npos ? model : model.substr(slash + 1));
        if (containsAny(name, rock))
            return 1.f;
        if (name.find("_in_") == std::string::npos && !containsAny(model, { "\\i\\", "/i/" }))
            return -1.f; // such as the bar in a tavern, "furn_com_rm_bar"
        if (containsAny(name, bareStone))
            return 1.f;
        return containsAny(name, furnishedStone) ? 0.35f : 0.f;
    }

    // Tombs, sewers and barrows are often built from the same pieces as houses
    bool isBareByName(const std::string& cellName)
    {
        static const std::vector<std::string> bare = { "tomb", "barrow", "catacomb", "catacombs", "crypt", "crypts",
            "sewer", "sewers", "underworks", "canalworks", "cave", "caves", "cavern", "caverns", "grotto", "mine",
            "mines", "tunnel", "tunnels", "dungeon", "dungeons" };
        static const std::vector<std::string> livedIn = { "shack", "office", "administration", "storage", "house" };

        bool isBare = false;
        std::string word;
        for (const char character : Misc::StringUtils::lowerCase(cellName) + ' ')
        {
            if (std::isalpha(static_cast<unsigned char>(character)))
            {
                word += character;
                continue;
            }
            if (std::find(livedIn.begin(), livedIn.end(), word) != livedIn.end())
                return false;
            isBare = isBare || std::find(bare.begin(), bare.end(), word) != bare.end();
            word.clear();
        }
        return isBare;
    }

    osg::Vec3f getHead(const MWWorld::Ptr& ptr)
    {
        osg::Vec3f position = ptr.getRefData().getPosition().asVec3();
        position.z() += std::max(20.f, 1.85f * MWBase::Environment::get().getWorld()->getHalfExtents(ptr).z());
        return position;
    }

    bool isBlocked(const osg::Vec3f& from, const osg::Vec3f& to)
    {
        return MWBase::Environment::get().getWorld()->getRayCasting()->castRay(
            from, to, MWWorld::ConstPtr(), {}, sSolid).mHit;
    }

    // A point next to a head, but never on the other side of a wall
    osg::Vec3f step(const osg::Vec3f& from, const osg::Vec3f& offset)
    {
        const MWPhysics::RayCastingResult result = MWBase::Environment::get().getWorld()->getRayCasting()->castRay(
            from, from + offset, MWWorld::ConstPtr(), {}, sSolid);
        return result.mHit ? from + (result.mHitPos - from) * 0.8f : from + offset;
    }

    // 0 with nothing in the way, 1 behind a wall, and in between when the sound gets past on some sides, as with a
    // pillar or someone just around the corner
    float getObstruction(const osg::Vec3f& ears, const osg::Vec3f& mouth)
    {
        if (!isBlocked(ears, mouth))
            return 0.f;

        osg::Vec3f direction = mouth - ears;
        osg::Vec3f side(direction.y(), -direction.x(), 0.f);
        if (side.normalize() < 1.f)
            side = osg::Vec3f(1.f, 0.f, 0.f); // right above or below us

        const std::array<osg::Vec3f, 3> offsets = {{ side * sSideStep, side * -sSideStep, osg::Vec3f(0.f, 0.f, sSideStep) }};
        int blocked = 0;
        for (const osg::Vec3f& offset : offsets)
        {
            const osg::Vec3f nextToEars = step(ears, offset);
            const osg::Vec3f nextToMouth = step(mouth, offset);
            blocked += isBlocked(nextToEars, mouth) + isBlocked(ears, nextToMouth) + isBlocked(nextToEars, nextToMouth);
        }
        return 0.4f + 0.6f * blocked / 9.f;
    }

    int toPercent(float value)
    {
        return static_cast<int>(std::lround(std::min(1.f, std::max(0.f, value)) * 100.f));
    }
}

class mwmp::VoiceSurroundings::Socket
{
public:
    explicit Socket(unsigned short port)
    {
#ifdef _WIN32
        WSADATA data;
        mHasStarted = WSAStartup(MAKEWORD(2, 2), &data) == 0;
#endif
        mHandle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        mAddress = sockaddr_in();
        mAddress.sin_family = AF_INET;
        mAddress.sin_port = htons(port);
        mAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    }

    ~Socket()
    {
#ifdef _WIN32
        if (mHandle != INVALID_SOCKET)
            closesocket(mHandle);
        if (mHasStarted)
            WSACleanup();
#else
        if (mHandle >= 0)
            close(mHandle);
#endif
    }

    // Whether it arrives doesn't matter: the next one follows right away
    void send(const std::string& text)
    {
        sendto(mHandle, text.data(), static_cast<int>(text.size()), 0,
            reinterpret_cast<const sockaddr*>(&mAddress), sizeof(mAddress));
    }

private:
#ifdef _WIN32
    SOCKET mHandle;
    bool mHasStarted;
#else
    int mHandle;
#endif
    sockaddr_in mAddress;
};

mwmp::VoiceSurroundings::VoiceSurroundings()
    : mTimeToSend(0.f)
    , mTimeToMeasure(0.f)
    , mEcho(0.f)
    , mWallDistance(0.f)
{
    const char* value = std::getenv("MT_VOICE_PORT");
    const int port = value ? std::atoi(value) : 0;
    if (port <= 0 || port > 65535)
        return;

    mSocket.reset(new Socket(static_cast<unsigned short>(port)));
    LOG_MESSAGE_SIMPLE(TimedLog::LOG_INFO, "Telling the launcher how voices sound here, on port %i", port);
}

mwmp::VoiceSurroundings::~VoiceSurroundings() = default;

void mwmp::VoiceSurroundings::update(float dt)
{
    if (!mSocket)
        return;

    mTimeToSend -= dt;
    mTimeToMeasure -= dt;
    if (mTimeToSend > 0.f)
        return;
    mTimeToSend = sSendInterval;

    MWBase::World* world = MWBase::Environment::get().getWorld();
    const MWWorld::Ptr player = world->getPlayerPtr();
    if (player.isEmpty() || !player.isInCell() || !player.getRefData().getBaseNode())
        return;

    const osg::Vec3f ears = getHead(player);
    const bool isOutside = player.getCell()->isExterior();
    std::ostringstream others;
    bool hasCompany = false;

    PlayerList::forEach([&] (const RakNet::RakNetGUID&, DedicatedPlayer& other)
    {
        const MWWorld::Ptr ptr = other.getPtr();
        if (ptr.isEmpty() || !ptr.isInCell() || !ptr.getRefData().isEnabled() || !ptr.getRefData().getBaseNode()
            || other.npc.mName.empty())
            return;
        if (isOutside ? !ptr.getCell()->isExterior() : ptr.getCell() != player.getCell())
            return;

        const osg::Vec3f mouth = getHead(ptr);
        if ((mouth - ears).length() > sEarshot)
            return;

        hasCompany = true;
        others << other.npc.mName << '|' << toPercent(getObstruction(ears, mouth)) << '|'
            << world->isSubmerged(ptr) << '\n';
    });

    if (hasCompany && mTimeToMeasure <= 0.f)
    {
        mTimeToMeasure = sMeasureInterval;
        measureRoom(player, ears);
    }

    std::ostringstream message;
    message << "VE1\n" << toPercent(mEcho) << '|' << static_cast<int>(mWallDistance) << '|'
        << world->isSubmerged(player) << '\n' << others.str();
    mSocket->send(message.str());
}

void mwmp::VoiceSurroundings::measureRoom(const MWWorld::Ptr& player, const osg::Vec3f& head)
{
    mEcho = 0.f;
    mWallDistance = 0.f;

    const ESM::Cell* cell = player.getCell()->getCell();
    // The second one is for places like Mournhold, which are outside under an open sky but not part of the world map
    if (cell->isExterior() || (cell->mData.mFlags & ESM::Cell::QuasiEx))
        return;

    const bool isBare = isBareByName(cell->mName);
    const MWPhysics::RayCastingInterface* rayCasting = MWBase::Environment::get().getWorld()->getRayCasting();

    // Around us, slanting upward, and straight up. The floor is always close.
    const int directions = 17;
    float echo = 0.f;
    float distances = 0.f;
    int walls = 0;
    int open = 0;
    for (int i = 0; i < directions; ++i)
    {
        const float angle = (i % 8 + (i < 8 ? 0.f : 0.5f)) * 0.785398f;
        const float height = i < 8 ? 0.f : (i < 16 ? 0.7f : 1.f);
        const float width = std::sqrt(1.f - height * height);
        const osg::Vec3f direction(std::sin(angle) * width, std::cos(angle) * width, height);

        const MWPhysics::RayCastingResult result = rayCasting->castRay(head, head + direction * sMaxWallDistance,
            MWWorld::ConstPtr(), {}, sSolid);
        const float distance = result.mHit ? (result.mHitPos - head).length() : sMaxWallDistance;
        distances += std::log(std::max(30.f, distance));

        if (!result.mHit)
        {
            ++open;
            continue;
        }
        const float value = result.mHitObject.isEmpty() ? -1.f
            : getEchoOfModel(Misc::StringUtils::lowerCase(result.mHitObject.getClass().getModel(result.mHitObject)));
        if (value < 0.f && !isBare)
            continue; // furniture
        ++walls;
        echo += isBare ? 1.f : value;
    }

    if (walls > 0)
        mEcho = echo / (walls + open);
    mWallDistance = std::exp(distances / directions);
}
