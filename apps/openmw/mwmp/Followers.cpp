#include "Followers.hpp"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <set>

#include <components/debug/debuglog.hpp>
#include <components/esm/loadcell.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/creaturestats.hpp"

#include "../mwworld/actionteleport.hpp"
#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"

#include "CellController.hpp"
#include "LocalPlayer.hpp"
#include "Main.hpp"

namespace
{
    const float sCheckInterval = 0.5f;
    const float sTooFar = 6000.f;           // cells unload from 8192 away, and actors stop walking at 7168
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

void mwmp::Followers::update(float dt)
{
    static float timeToCheck = 0.f;
    timeToCheck -= dt;
    if (timeToCheck > 0.f)
        return;
    timeToCheck = sCheckInterval;

    const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
    if (!player.isInCell())
        return;
    rememberSteps(player);
    if (sSteps.empty() || !player.getCell()->isExterior() || player.getClass().getCreatureStats(player).isDead())
        return;

    std::set<MWWorld::Ptr> followers;
    MWWorld::ActionTeleport::getFollowers(player, followers);

    const osg::Vec3f playerPosition = player.getRefData().getPosition().asVec3();
    CellController* cellController = Main::get().getCellController();
    size_t step = 0;
    for (const MWWorld::Ptr& follower : followers)
    {
        if (!follower.isInCell() || !follower.getCell()->isExterior() || !follower.getRefData().isEnabled()
            || (follower.getRefData().getPosition().asVec3() - playerPosition).length2() < sTooFar * sTooFar)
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
        if (!cellController->isLocalActor(follower) && cell->getGridX() == cellX && cell->getGridY() == cellY)
            continue;

        MWWorld::ActionTeleport("", position, false).bringFollower(follower);
    }
}
