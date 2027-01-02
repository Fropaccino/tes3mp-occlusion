#include "Followers.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <set>
#include <vector>

#include <components/debug/debuglog.hpp>
#include <components/esm/loadcell.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/creaturestats.hpp"

#include "../mwphysics/collisiontype.hpp"
#include "../mwphysics/raycasting.hpp"

#include "../mwworld/actionteleport.hpp"
#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"

#include "CellController.hpp"
#include "DedicatedPlayer.hpp"
#include "LocalActor.hpp"
#include "LocalPlayer.hpp"
#include "Main.hpp"
#include "PlayerList.hpp"

namespace
{
    const float sCheckInterval = 0.5f;
    const float sTooFar = 6000.f;           // cells unload from 8192 away, and actors stop walking at 7168
    const float sLost = 2500.f;             // with this distance for a while they're stuck somewhere
    const float sLostTime = 10.f;
    const float sStepLength = 100.f;        // between two remembered places
    const float sMaxStepDistance = 2000.f;  // places further away from the player are of no use
    const size_t sMaxSteps = 8;

    // Where the player walked last, newest first. Unlike a random place nearby, others can stand there too.
    std::deque<osg::Vec3f> sSteps;
    const MWWorld::CellStore* sStepsInterior = nullptr;

    void rememberSteps(const MWWorld::Ptr& player)
    {
        const MWBase::World* world = MWBase::Environment::get().getWorld();
        const osg::Vec3f position = player.getRefData().getPosition().asVec3();
        const MWWorld::CellStore* interior = player.getCell()->isExterior() ? nullptr : player.getCell();
        if (interior != sStepsInterior)
            sSteps.clear();
        sStepsInterior = interior;

        while (!sSteps.empty() && (sSteps.back() - position).length2() > sMaxStepDistance * sMaxStepDistance)
            sSteps.pop_back();
        if (!world->isOnGround(player) && !world->isSwimming(player))
            return;
        if (sSteps.empty() || (sSteps.front() - position).length2() > sStepLength * sStepLength)
            sSteps.push_front(position);
        if (sSteps.size() > sMaxSteps)
            sSteps.pop_back();
    }

    // Without this the others only hear about a new place once the actor walks
    void reportPlace(const MWWorld::Ptr& actor)
    {
        mwmp::CellController* cellController = mwmp::Main::get().getCellController();
        if (cellController->isLocalActor(actor))
            cellController->getLocalActor(actor)->hasSentData = false;
    }

    // After an arrival. It takes a few tries, because it can take a moment until this game runs the followers.
    const float sRoomDuration = 3.f;
    const float sRoomInterval = 0.2f;
    const float sTooClose = 35.f;           // they can't get this close by walking
    const float sWaist = 70.f;
    const float sShoulders = 28.f;          // half of the room a follower needs
    float sRoomTime = 0.f;
    float sTimeToRoomCheck = 0.f;

    bool isFree(const osg::Vec3f& place, const std::vector<osg::Vec3f>& taken)
    {
        for (const osg::Vec3f& other : taken)
        {
            const osg::Vec3f offset = place - other;
            if (offset.x() * offset.x() + offset.y() * offset.y() < sTooClose * sTooClose && std::abs(offset.z()) < 100.f)
                return false;
        }
        return true;
    }

    // A place near the player that can be reached in a straight line and has a floor
    bool findRoom(const MWWorld::Ptr& player, const std::vector<osg::Vec3f>& taken, osg::Vec3f& place)
    {
        const MWPhysics::RayCastingInterface* rayCasting = MWBase::Environment::get().getWorld()->getRayCasting();
        const osg::Vec3f origin = player.getRefData().getPosition().asVec3();
        const osg::Vec3f waist = origin + osg::Vec3f(0.f, 0.f, sWaist);
        const float facing = player.getRefData().getPosition().rot[2];

        for (float distance : { 100.f, 170.f, 65.f })
        {
            // First out of the player's sight, straight ahead last
            for (float angle : { 135.f, -135.f, 180.f, 90.f, -90.f, 45.f, -45.f, 0.f })
            {
                const float direction = facing + osg::DegreesToRadians(angle);
                const osg::Vec3f target = waist
                    + osg::Vec3f(std::sin(direction) * distance, std::cos(direction) * distance, 0.f);
                if (rayCasting->castSphere(waist, target, sShoulders).mHit)
                    continue;
                const MWPhysics::RayCastingResult floor = rayCasting->castRay(target,
                    target - osg::Vec3f(0.f, 0.f, sWaist + 60.f), player, std::vector<MWWorld::Ptr>(),
                    MWPhysics::CollisionType_World | MWPhysics::CollisionType_HeightMap | MWPhysics::CollisionType_Door);
                if (!floor.mHit || !isFree(floor.mHitPos, taken))
                    continue;
                place = floor.mHitPos + osg::Vec3f(0.f, 0.f, 2.f);
                return true;
            }
        }
        return false;
    }

    void makeRoom(const MWWorld::Ptr& player)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        if (player.isEmpty() || !player.isInCell() || !player.getRefData().getBaseNode())
            return;

        std::set<MWWorld::Ptr> followers;
        MWWorld::ActionTeleport::getFollowers(player, followers);

        std::vector<osg::Vec3f> taken { player.getRefData().getPosition().asVec3() };
        std::vector<MWWorld::Ptr> tooClose;
        for (const MWWorld::Ptr& follower : followers)
        {
            if (!follower.isInCell() || (follower.getCell() != player.getCell()
                && !(follower.getCell()->isExterior() && player.getCell()->isExterior())))
                continue;

            const osg::Vec3f position = follower.getRefData().getPosition().asVec3();
            if (isFree(position, taken))
                taken.push_back(position);
            else if (follower.getRefData().isEnabled() && mwmp::Main::get().getCellController()->isLocalActor(follower))
                tooClose.push_back(follower);
        }

        for (const MWWorld::Ptr& follower : tooClose)
        {
            osg::Vec3f place;
            if (!findRoom(player, taken, place))
                return;
            taken.push_back(place);
            reportPlace(world->moveObject(follower, place.x(), place.y(), place.z()));
        }
    }

    std::map<int, float> sTimeAway; // by actor id

    bool isLost(const MWWorld::Ptr& follower, const MWWorld::Ptr& player, std::map<int, float>& stillAway)
    {
        const float distance2 = (follower.getRefData().getPosition().asVec3()
            - player.getRefData().getPosition().asVec3()).length2();
        MWMechanics::CreatureStats& stats = follower.getClass().getCreatureStats(follower);
        if (distance2 < sLost * sLost || (distance2 < sTooFar * sTooFar && stats.getAiSequence().isInCombat()))
            return false;
        const auto known = sTimeAway.find(stats.getActorId());
        const float time = (known == sTimeAway.end() ? 0.f : known->second) + sCheckInterval;
        if (distance2 >= sTooFar * sTooFar || time >= sLostTime)
            return true;
        stillAway[stats.getActorId()] = time;
        return false;
    }

    // Followers of someone else, run by this game. Only it can move them within a cell, the player's own game does the rest.
    void bringLostFollowers(const MWWorld::Ptr& player, std::map<int, float>& stillAway)
    {
        if (player.isEmpty() || !player.isInCell() || !player.getRefData().getBaseNode()
            || player.getClass().getCreatureStats(player).isDead())
            return;

        std::set<MWWorld::Ptr> followers;
        MWWorld::ActionTeleport::getFollowers(player, followers);
        MWBase::World* world = MWBase::Environment::get().getWorld();
        for (const MWWorld::Ptr& follower : followers)
        {
            if (!follower.isInCell() || follower.getCell() != player.getCell() || !follower.getRefData().isEnabled()
                || !mwmp::Main::get().getCellController()->isLocalActor(follower)
                || !isLost(follower, player, stillAway))
                continue;

            const osg::Vec3f position = player.getRefData().getPosition().asVec3();
            const MWPhysics::RayCastingResult floor = world->getRayCasting()->castRay(
                position + osg::Vec3f(0.f, 0.f, sWaist), position - osg::Vec3f(0.f, 0.f, sWaist), player,
                std::vector<MWWorld::Ptr>(),
                MWPhysics::CollisionType_World | MWPhysics::CollisionType_HeightMap | MWPhysics::CollisionType_Door);
            if (!floor.mHit)
                return; // in the air
            // makeRoom gives them a place of their own
            reportPlace(world->moveObject(follower, position.x(), position.y(), floor.mHitPos.z() + 2.f));
        }
    }
}

void mwmp::Followers::travel(const std::string& destination)
{
    ESM::Position position;
    int cellStart = 0;
    if (std::sscanf(destination.c_str(), "%f,%f,%f,%f,%f,%n", &position.pos[0], &position.pos[1], &position.pos[2],
            &position.rot[0], &position.rot[2], &cellStart) != 5
        || cellStart <= 0 || static_cast<size_t>(cellStart) >= destination.size())
    {
        Log(Debug::Warning) << "Ignored a move to an unknown place: " << destination;
        return;
    }
    position.rot[1] = 0.f;

    std::string cellName = destination.substr(cellStart);
    int x, y, length = 0;
    if (std::sscanf(cellName.c_str(), "%d, %d%n", &x, &y, &length) == 2 && static_cast<size_t>(length) == cellName.size())
        cellName.clear(); // outdoors

    MWBase::World* world = MWBase::Environment::get().getWorld();
    if (!cellName.empty())
    {
        try
        {
            world->getInterior(cellName);
        }
        catch (const std::exception&)
        {
            Log(Debug::Warning) << "Ignored a move to " << cellName << ", which doesn't exist here";
            return;
        }
    }

    // As in LocalPlayer::setCell
    Main::get().getLocalPlayer()->closeInventoryWindows();
    MWBase::Environment::get().getWindowManager()->endConversation();

    MWWorld::ActionTeleport(cellName, position, true).execute(world->getPlayerPtr());
}

void mwmp::Followers::makeRoomSoon()
{
    sRoomTime = sRoomDuration;
    sTimeToRoomCheck = sRoomInterval;
}

void mwmp::Followers::update(float dt)
{
    if (sRoomTime > 0.f)
    {
        sRoomTime -= dt;
        sTimeToRoomCheck -= dt;
        if (sTimeToRoomCheck <= 0.f)
        {
            sTimeToRoomCheck = sRoomInterval;
            makeRoom(MWBase::Environment::get().getWorld()->getPlayerPtr());
        }
    }

    static float timeToCheck = 0.f;
    timeToCheck -= dt;
    if (timeToCheck > 0.f)
        return;
    timeToCheck = sCheckInterval;

    const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
    if (!player.isInCell())
        return;

    // Followers of someone else who arrived here or who got lost, if this game runs them
    std::map<int, float> stillAway;
    PlayerList::forEach([&] (const RakNet::RakNetGUID&, DedicatedPlayer& other)
    {
        bringLostFollowers(other.getPtr(), stillAway);
        makeRoom(other.getPtr());
    });

    rememberSteps(player);
    if (sSteps.empty() || player.getClass().getCreatureStats(player).isDead())
    {
        sTimeAway.swap(stillAway);
        return;
    }

    std::set<MWWorld::Ptr> followers;
    MWWorld::ActionTeleport::getFollowers(player, followers);

    CellController* cellController = Main::get().getCellController();
    size_t step = 0;
    for (const MWWorld::Ptr& follower : followers)
    {
        const bool isOutdoors = player.getCell()->isExterior();
        if (!follower.isInCell() || !follower.getRefData().isEnabled()
            || (follower.getCell() != player.getCell() && !(isOutdoors && follower.getCell()->isExterior())))
            continue;

        if (!isLost(follower, player, stillAway))
            continue;

        // Not right at the player if there is a place a few steps back
        step = std::min(step + 1, sSteps.size() - 1);
        const osg::Vec3f& place = sSteps[step];

        ESM::Position position = follower.getRefData().getPosition();
        position.pos[0] = place.x();
        position.pos[1] = place.y();
        position.pos[2] = place.z();

        // Someone run by another player's game can only be handed over to another cell
        int cellX, cellY;
        MWBase::Environment::get().getWorld()->positionToIndex(place.x(), place.y(), cellX, cellY);
        const ESM::Cell* cell = follower.getCell()->getCell();
        if (!cellController->isLocalActor(follower)
            && (!isOutdoors || (cell->getGridX() == cellX && cell->getGridY() == cellY)))
            continue;

        MWWorld::ActionTeleport(isOutdoors ? std::string() : cell->mName, position, false).bringFollower(follower);
        reportPlace(follower);
        makeRoomSoon();
    }
    sTimeAway.swap(stillAway);
}
