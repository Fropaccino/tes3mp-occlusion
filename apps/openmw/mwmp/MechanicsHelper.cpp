#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <sstream>

#include <components/openmw-mp/TimedLog.hpp>
#include <components/openmw-mp/Utils.hpp>

#include <components/esm/loadmisc.hpp>
#include <components/misc/rng.hpp>
#include <components/misc/stringops.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwmechanics/actorutil.hpp"
#include "../mwmechanics/aipackage.hpp"
#include "../mwmechanics/creaturestats.hpp"
#include "../mwmechanics/combat.hpp"
#include "../mwmechanics/levelledlist.hpp"
#include "../mwmechanics/spellcasting.hpp"
#include "../mwmechanics/spellutil.hpp"

#include "../mwrender/animation.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/inventorystore.hpp"

#include "MechanicsHelper.hpp"
#include "Main.hpp"
#include "Networking.hpp"
#include "LocalPlayer.hpp"
#include "DedicatedPlayer.hpp"
#include "PlayerList.hpp"
#include "ObjectList.hpp"
#include "CellController.hpp"

using namespace mwmp;

osg::Vec3f MechanicsHelper::getLinearInterpolation(osg::Vec3f start, osg::Vec3f end, float percent)
{
    osg::Vec3f position(percent, percent, percent);

    return (start + osg::componentMultiply(position, (end - start)));
}

ESM::Position MechanicsHelper::getPositionFromVector(osg::Vec3f vector)
{
    ESM::Position position;
    position.pos[0] = vector.x();
    position.pos[1] = vector.y();
    position.pos[2] = vector.z();

    return position;
}

// Inspired by similar code in mwclass\creaturelevlist.cpp
//
// TODO: Add handling of scaling based on leveled list's assigned scale
void MechanicsHelper::spawnLeveledCreatures(MWWorld::CellStore* cellStore)
{
    MWWorld::CellRefList<ESM::CreatureLevList> *creatureLevList = cellStore->getCreatureLists();
    mwmp::ObjectList *objectList = mwmp::Main::get().getNetworking()->getObjectList();
    objectList->reset();
    objectList->packetOrigin = mwmp::CLIENT_GAMEPLAY;

    int spawnCount = 0;

    for (auto &lref : creatureLevList->mList)
    {
        MWWorld::Ptr ptr(&lref, cellStore);

        std::string id = MWMechanics::getLevelledItem(ptr.get<ESM::CreatureLevList>()->mBase, true);

        if (!id.empty())
        {
            const MWWorld::ESMStore& store = MWBase::Environment::get().getWorld()->getStore();
            MWWorld::ManualRef manualRef(store, id);
            manualRef.getPtr().getCellRef().setPosition(ptr.getCellRef().getPosition());
            MWWorld::Ptr placed = MWBase::Environment::get().getWorld()->placeObject(manualRef.getPtr(), ptr.getCell(),
                                                                                     ptr.getCellRef().getPosition());
            objectList->addObjectSpawn(placed);
            MWBase::Environment::get().getWorld()->deleteObject(placed);

            spawnCount++;
        }
    }

    if (spawnCount > 0)
        objectList->sendObjectSpawn();
}

bool MechanicsHelper::isUsingRangedWeapon(const MWWorld::Ptr& ptr)
{
    if (ptr.getClass().hasInventoryStore(ptr))
    {
        MWWorld::InventoryStore &inventoryStore = ptr.getClass().getInventoryStore(ptr);
        MWWorld::ContainerStoreIterator weaponSlot = inventoryStore.getSlot(
            MWWorld::InventoryStore::Slot_CarriedRight);

        if (weaponSlot != inventoryStore.end() && weaponSlot->getTypeName() == typeid(ESM::Weapon).name())
        {
            const ESM::Weapon* weaponRecord = weaponSlot->get<ESM::Weapon>()->mBase;

            if (weaponRecord->mData.mType >= ESM::Weapon::MarksmanBow)
                return true;
        }
    }

    return false;
}

Attack *MechanicsHelper::getLocalAttack(const MWWorld::Ptr& ptr)
{
    if (ptr == MWMechanics::getPlayer())
        return &mwmp::Main::get().getLocalPlayer()->attack;
    else if (mwmp::Main::get().getCellController()->isLocalActor(ptr))
        return &mwmp::Main::get().getCellController()->getLocalActor(ptr)->attack;

    return nullptr;
}

Attack *MechanicsHelper::getDedicatedAttack(const MWWorld::Ptr& ptr)
{
    if (mwmp::PlayerList::isDedicatedPlayer(ptr))
        return &mwmp::PlayerList::getPlayer(ptr)->attack;
    else if (mwmp::Main::get().getCellController()->isDedicatedActor(ptr))
        return &mwmp::Main::get().getCellController()->getDedicatedActor(ptr)->attack;

    return nullptr;
}

Cast *MechanicsHelper::getLocalCast(const MWWorld::Ptr& ptr)
{
    if (ptr == MWMechanics::getPlayer())
        return &mwmp::Main::get().getLocalPlayer()->cast;
    else if (mwmp::Main::get().getCellController()->isLocalActor(ptr))
        return &mwmp::Main::get().getCellController()->getLocalActor(ptr)->cast;

    return nullptr;
}

Cast *MechanicsHelper::getDedicatedCast(const MWWorld::Ptr& ptr)
{
    if (mwmp::PlayerList::isDedicatedPlayer(ptr))
        return &mwmp::PlayerList::getPlayer(ptr)->cast;
    else if (mwmp::Main::get().getCellController()->isDedicatedActor(ptr))
        return &mwmp::Main::get().getCellController()->getDedicatedActor(ptr)->cast;

    return nullptr;
}

MWWorld::Ptr MechanicsHelper::getPlayerPtr(const Target& target)
{
    if (target.guid == mwmp::Main::get().getLocalPlayer()->guid)
    {
        return MWMechanics::getPlayer();
    }
    else
    {
        mwmp::DedicatedPlayer* dedicatedPlayer = mwmp::PlayerList::getPlayer(target.guid);

        if (dedicatedPlayer != nullptr)
        {
            return dedicatedPlayer->getPtr();
        }
    }

    return nullptr;
}

unsigned int MechanicsHelper::getActorId(const mwmp::Target& target)
{
    int actorId = -1;
    MWWorld::Ptr targetPtr;

    if (target.isPlayer)
    {
        targetPtr = getPlayerPtr(target);
    }
    else
    {
        auto controller = mwmp::Main::get().getCellController();
        if (controller->isLocalActor(target.refNum, target.mpNum))
        {
            targetPtr = controller->getLocalActor(target.refNum, target.mpNum)->getPtr();
        }
        else if (controller->isDedicatedActor(target.refNum, target.mpNum))
        {
            targetPtr = controller->getDedicatedActor(target.refNum, target.mpNum)->getPtr();
        }
    }

    if (targetPtr)
    {
        actorId = targetPtr.getClass().getCreatureStats(targetPtr).getActorId();
    }

    return actorId;
}

mwmp::Item MechanicsHelper::getItem(const MWWorld::Ptr& itemPtr, int count)
{
    mwmp::Item item;

    if (itemPtr.getClass().isGold(itemPtr))
        item.refId = MWWorld::ContainerStore::sGoldId;
    else
        item.refId = itemPtr.getCellRef().getRefId();

    item.count = count;
    item.charge = itemPtr.getCellRef().getCharge();
    item.enchantmentCharge = itemPtr.getCellRef().getEnchantmentCharge();
    item.soul = itemPtr.getCellRef().getSoul();

    return item;
}

mwmp::Target MechanicsHelper::getTarget(const MWWorld::Ptr& ptr)
{
    mwmp::Target target;
    clearTarget(target);

    if (ptr != nullptr)
    {
        if (ptr == MWMechanics::getPlayer())
        {
            target.isPlayer = true;
            target.guid = mwmp::Main::get().getLocalPlayer()->guid;
        }
        else if (mwmp::PlayerList::isDedicatedPlayer(ptr))
        {
            target.isPlayer = true;
            target.guid = mwmp::PlayerList::getPlayer(ptr)->guid;
        }
        else
        {
            MWWorld::CellRef *ptrRef = &ptr.getCellRef();

            if (ptrRef)
            {
                target.isPlayer = false;
                target.refId = ptrRef->getRefId();
                target.refNum = ptrRef->getRefNum().mIndex;
                target.mpNum = ptrRef->getMpNum();
                target.name = ptr.getClass().getName(ptr);
            }
        }
    }

    return target;
}

void MechanicsHelper::clearTarget(mwmp::Target& target)
{
    target.isPlayer = false;
    target.refId.clear();
    target.refNum = -1;
    target.mpNum = -1;

    target.name.clear();
}

bool MechanicsHelper::isEmptyTarget(const mwmp::Target& target)
{
    if (target.isPlayer == false && target.refId.empty())
        return true;

    return false;
}

void MechanicsHelper::assignAttackTarget(Attack* attack, const MWWorld::Ptr& target)
{
    if (target == MWMechanics::getPlayer())
    {
        attack->target.isPlayer = true;
        attack->target.guid = mwmp::Main::get().getLocalPlayer()->guid;
    }
    else if (mwmp::PlayerList::isDedicatedPlayer(target))
    {
        attack->target.isPlayer = true;
        attack->target.guid = mwmp::PlayerList::getPlayer(target)->guid;
    }
    else
    {
        MWWorld::CellRef *targetRef = &target.getCellRef();

        attack->target.isPlayer = false;
        attack->target.refId = targetRef->getRefId();
        attack->target.refNum = targetRef->getRefNum().mIndex;
        attack->target.mpNum = targetRef->getMpNum();
    }
}

void MechanicsHelper::resetAttack(Attack* attack)
{
    attack->isHit = false;
    attack->success = false;
    attack->knockdown = false;
    attack->block = false;
    attack->applyWeaponEnchantment = false;
    attack->applyAmmoEnchantment = false;
    attack->hitPosition.pos[0] = attack->hitPosition.pos[1] = attack->hitPosition.pos[2] = 0;
    attack->target.guid = RakNet::RakNetGUID();
    attack->target.refId.clear();
    attack->target.refNum = 0;
    attack->target.mpNum = 0;
}

void MechanicsHelper::resetCast(Cast* cast)
{
    cast->isHit = false;
    cast->success = false;
    cast->target.guid = RakNet::RakNetGUID();
    cast->target.refId.clear();
    cast->target.refNum = 0;
    cast->target.mpNum = 0;
}

bool MechanicsHelper::getSpellSuccess(std::string spellId, const MWWorld::Ptr& caster)
{
    return Misc::Rng::roll0to99() < MWMechanics::getSpellSuccessChance(spellId, caster, nullptr, true, false);
}

bool MechanicsHelper::isTeamMember(const MWWorld::Ptr& playerChecked, const MWWorld::Ptr& playerWithTeam)
{
    bool isTeamMember = false;
    bool playerCheckedIsLocal = playerChecked == MWMechanics::getPlayer();
    bool playerCheckedIsDedicated = !playerCheckedIsLocal ? mwmp::PlayerList::isDedicatedPlayer(playerChecked) : false;
    bool playerWithTeamIsLocal = !playerCheckedIsLocal ? playerWithTeam == MWMechanics::getPlayer() : false;
    bool playerWithTeamIsDedicated = !playerWithTeamIsLocal ? mwmp::PlayerList::isDedicatedPlayer(playerWithTeam) : false;

    if (playerCheckedIsLocal || playerCheckedIsDedicated)
    {
        if (playerWithTeamIsLocal || playerWithTeamIsDedicated)
        {
            RakNet::RakNetGUID playerCheckedGuid;

            if (playerCheckedIsLocal)
                playerCheckedGuid = mwmp::Main::get().getLocalPlayer()->guid;
            else
                playerCheckedGuid = PlayerList::getPlayer(playerChecked)->guid;

            if (playerWithTeamIsLocal)
                isTeamMember = Utils::vectorContains(mwmp::Main::get().getLocalPlayer()->alliedPlayers, playerCheckedGuid);
            else
                isTeamMember = Utils::vectorContains(PlayerList::getPlayer(playerWithTeam)->alliedPlayers, playerCheckedGuid);
        }
    }

    return isTeamMember;
}

namespace
{
    // How long a player remembers an opponent whose combat state isn't known on this client
    const std::chrono::seconds hitAttemptTimeout(30);

    // How many hits between two players within that time it takes for them to count as opponents
    const int playerFightHits = 3;

    struct HitAttempts
    {
        int opponentActorId = -1;
        int hits = 0;
        std::chrono::steady_clock::time_point lastTime;
    };

    // How long an actor counts as an enemy after the last attack by or against it
    const std::chrono::seconds fightTimeout(10);

    // The Fight setting from which actors attack players on sight
    const int hostileFightSetting = 80;

    // When there was last an attack between each actor, identified by its actorId, and a player or their side
    std::map<int, std::chrono::steady_clock::time_point> lastFights;

    // The last hits between each player, identified by their actorId, and their current opponent
    std::map<int, HitAttempts> playerOpponents;
    // The last hits between each player and another player who isn't necessarily their opponent yet
    std::map<int, HitAttempts> playerStrayHits;

    bool isAnyPlayer(const MWWorld::Ptr& ptr)
    {
        return ptr == MWMechanics::getPlayer() || mwmp::PlayerList::isDedicatedPlayer(ptr);
    }

    // Get the player that an actor is following or escorting, if any
    MWWorld::Ptr getLeadingPlayer(const MWWorld::Ptr& actor)
    {
        for (const auto& package : actor.getClass().getCreatureStats(actor).getAiSequence())
        {
            if (package->sideWithTarget())
            {
                const MWWorld::Ptr leader = package->getTarget();
                return !leader.isEmpty() && isAnyPlayer(leader) ? leader : MWWorld::Ptr();
            }
        }

        return MWWorld::Ptr();
    }

    std::string getServerRecordName(const std::string& id)
    {
        const ESM::Miscellaneous* record = MWBase::Environment::get().getWorld()->getStore()
            .get<ESM::Miscellaneous>().search(id);
        return record ? record->mName : std::string();
    }

    // The server names party members by their account, which is the player's name with the characters replaced that
    // can't be in a file name (fixFilename in the server's fileHelper.lua)
    std::string getAccountName(std::string name)
    {
        const std::string spaces = " \t\r\n\v\f";
        const size_t first = name.find_first_not_of(spaces);
        if (first == std::string::npos)
            return std::string();
        name = name.substr(first, name.find_last_not_of(spaces) - first + 1);

        for (char& c : name)
        {
            if (c == ':')
                c = ';';
            else if (c == '.')
                c = ',';
            else if (std::string("<>\"/\\|*?\r\n").find(c) != std::string::npos)
                c = '_';
        }
        return name;
    }

    // Whether the server's record "mt_party" (see GUI/PartyBars) has this player as a member of our party
    bool isInOurParty(const std::string& playerName)
    {
        const std::string account = getAccountName(playerName);
        std::istringstream lines(getServerRecordName("mt_party"));
        std::string line;
        while (std::getline(lines, line))
        {
            int health, magicka, fatigue, nameStart = 0;
            if (std::sscanf(line.c_str(), "%d,%d,%d,%n", &health, &magicka, &fatigue, &nameStart) == 3 && nameStart > 0
                && Misc::StringUtils::ciEqual(line.substr(nameStart), account))
                return true;
        }
        return false;
    }

    bool areOpponents(const MWWorld::Ptr& first, const MWWorld::Ptr& second)
    {
        if (MechanicsHelper::isFriendlyFire(first, second))
            return false;

        MWMechanics::CreatureStats& firstStats = first.getClass().getCreatureStats(first);
        MWMechanics::CreatureStats& secondStats = second.getClass().getCreatureStats(second);

        return firstStats.getHitAttemptActorId() == secondStats.getActorId()
            || secondStats.getHitAttemptActorId() == firstStats.getActorId();
    }
}

bool MechanicsHelper::isFriendlyFire(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim)
{
    if (attacker.isEmpty() || victim.isEmpty() || attacker == victim || !attacker.getClass().isActor()
        || !isAnyPlayer(victim))
        return false;

    // Creatures on a player's side are their summons. NPCs are left out, because a quest can turn someone who
    // follows a player against the whole party.
    MWWorld::Ptr attackingPlayer = attacker;
    if (!isAnyPlayer(attacker))
        attackingPlayer = attacker.getClass().isNpc() ? MWWorld::Ptr() : getLeadingPlayer(attacker);

    if (attackingPlayer.isEmpty() || attackingPlayer == victim)
        return false;

    // Hits between two other players are decided by their own games
    const MWWorld::Ptr player = MWMechanics::getPlayer();
    if (attackingPlayer != player && victim != player)
        return false;

    const DedicatedPlayer* other = PlayerList::getPlayer(attackingPlayer == player ? victim : attackingPlayer);

    // The record "mt_duel" (see GUI/NameTags) has the name of the player we're dueling
    return other && isInOurParty(other->npc.mName)
        && !Misc::StringUtils::ciEqual(getServerRecordName("mt_duel"), other->npc.mName);
}

void MechanicsHelper::recordHitAttempt(const MWWorld::Ptr& actor, const MWWorld::Ptr& opponent)
{
    MWMechanics::CreatureStats& stats = actor.getClass().getCreatureStats(actor);
    const int actorId = stats.getActorId();
    const int opponentActorId = opponent.getClass().getCreatureStats(opponent).getActorId();

    if (!isAnyPlayer(actor))
    {
        if (stats.getHitAttemptActorId() == -1)
            stats.setHitAttemptActorId(opponentActorId);
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    bool shouldReplace = stats.getHitAttemptActorId() == -1;

    if (isAnyPlayer(opponent))
    {
        // A stray hit in a fight against someone else shouldn't turn the followers and summons of
        // two players against them
        HitAttempts& strayHits = playerStrayHits[actorId];

        if (strayHits.opponentActorId != opponentActorId || now - strayHits.lastTime > hitAttemptTimeout)
            strayHits.hits = 0;

        strayHits.opponentActorId = opponentActorId;
        strayHits.lastTime = now;
        strayHits.hits++;

        if (strayHits.hits < playerFightHits)
            shouldReplace = false;
    }
    else if (!shouldReplace && stats.getHitAttemptActorId() != opponentActorId)
    {
        // Followers and summons only help a player against the opponent stored here, so let an actual enemy
        // take the place of another player or of someone who is gone
        const MWWorld::Ptr previousPtr = MWBase::Environment::get().getWorld()->searchPtrViaActorId(stats.getHitAttemptActorId());
        shouldReplace = previousPtr.isEmpty() || isAnyPlayer(previousPtr);
    }

    if (shouldReplace)
        stats.setHitAttemptActorId(opponentActorId);

    if (stats.getHitAttemptActorId() == opponentActorId)
    {
        playerOpponents[actorId].opponentActorId = opponentActorId;
        playerOpponents[actorId].lastTime = now;
    }
}

void MechanicsHelper::expireHitAttempt(const MWWorld::Ptr& player)
{
    MWMechanics::CreatureStats& stats = player.getClass().getCreatureStats(player);
    const int opponentActorId = stats.getHitAttemptActorId();

    if (opponentActorId == -1)
        return;

    const MWWorld::Ptr opponent = MWBase::Environment::get().getWorld()->searchPtrViaActorId(opponentActorId);
    bool shouldForget = opponent.isEmpty() || !opponent.isInCell() || opponent.getRefData().getCount() == 0
        || !opponent.getRefData().isEnabled() || opponent.getClass().getCreatureStats(opponent).isDead();

    if (!shouldForget && (isAnyPlayer(opponent) || mwmp::Main::get().getCellController()->isDedicatedActor(opponent)))
    {
        const auto lastHits = playerOpponents.find(stats.getActorId());
        shouldForget = lastHits == playerOpponents.end() || lastHits->second.opponentActorId != opponentActorId
            || std::chrono::steady_clock::now() - lastHits->second.lastTime > hitAttemptTimeout;
    }

    if (shouldForget)
        stats.setHitAttemptActorId(-1);
}

bool MechanicsHelper::isDedicatedActorFighting(const MWWorld::Ptr& actor, const MWWorld::Ptr& victim)
{
    if (!mwmp::Main::get().getCellController()->isDedicatedActor(actor))
        return false;

    const MWWorld::Ptr leader = getLeadingPlayer(actor);

    return leader.isEmpty() || (leader != victim && areOpponents(leader, victim));
}

bool MechanicsHelper::shouldStopFightingPlayer(const MWWorld::Ptr& actor, const MWWorld::Ptr& target)
{
    if (!isAnyPlayer(target))
        return false;

    const MWWorld::Ptr leader = getLeadingPlayer(actor);

    if (leader.isEmpty() || leader == target)
        return false;

    return !areOpponents(leader, target);
}

void MechanicsHelper::recordHitOnFollower(const MWWorld::Ptr& follower, const MWWorld::Ptr& attacker)
{
    if (!isAnyPlayer(attacker))
        return;

    const MWWorld::Ptr leader = getLeadingPlayer(follower);

    if (!leader.isEmpty() && leader != attacker && !isTeamMember(attacker, leader))
        recordHitAttempt(leader, attacker);
}

void MechanicsHelper::noteFight(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim)
{
    if (attacker.isEmpty() || victim.isEmpty() || attacker == victim || !attacker.getClass().isActor()
        || !victim.getClass().isActor())
        return;

    const bool isAttackerOnPlayerSide = isAnyPlayer(attacker) || !getLeadingPlayer(attacker).isEmpty();
    const bool isVictimOnPlayerSide = isAnyPlayer(victim) || !getLeadingPlayer(victim).isEmpty();

    if (isAttackerOnPlayerSide == isVictimOnPlayerSide)
        return;

    const MWWorld::Ptr& enemy = isAttackerOnPlayerSide ? victim : attacker;
    lastFights[enemy.getClass().getCreatureStats(enemy).getActorId()] = std::chrono::steady_clock::now();
}

bool MechanicsHelper::isEnemyOfPlayers(const MWWorld::Ptr& actor)
{
    MWMechanics::CreatureStats& stats = actor.getClass().getCreatureStats(actor);
    const MWWorld::Ptr player = MWMechanics::getPlayer();
    const MWWorld::Ptr leader = getLeadingPlayer(actor);

    // Someone's companion or summon is only an enemy when it's after us
    if (!leader.isEmpty())
        return stats.getAiSequence().isInCombat(player) || (leader != player && areOpponents(leader, player));

    std::vector<MWWorld::Ptr> targets;
    stats.getAiSequence().getCombatTargets(targets);
    for (const MWWorld::Ptr& target : targets)
    {
        if (!target.isEmpty() && (isAnyPlayer(target) || !getLeadingPlayer(target).isEmpty()))
            return true;
    }

    const auto lastFight = lastFights.find(stats.getActorId());
    if (lastFight != lastFights.end())
    {
        if (std::chrono::steady_clock::now() - lastFight->second <= fightTimeout)
            return true;
        lastFights.erase(lastFight);
    }

    // Already coming for someone on the client that runs it, but hasn't attacked yet
    return stats.getDrawState() != MWMechanics::DrawState_Nothing
        && stats.getAiSetting(MWMechanics::CreatureStats::AI_Fight).getModified() >= hostileFightSetting
        && mwmp::Main::get().getCellController()->isDedicatedActor(actor);
}

bool MechanicsHelper::arePlayersFighting(const MWWorld::Ptr& first, const MWWorld::Ptr& second)
{
    return areOpponents(first, second);
}

void MechanicsHelper::processAttack(Attack attack, const MWWorld::Ptr& attacker)
{
    LOG_MESSAGE_SIMPLE(TimedLog::LOG_VERBOSE, "Processing attack from %s of type %i",
        attacker.getClass().getName(attacker).c_str(), attack.type);

    LOG_APPEND(TimedLog::LOG_VERBOSE, "- pressed: %s", attack.pressed ? "true" : "false");

    if (!attack.pressed)
    {
        LOG_APPEND(TimedLog::LOG_VERBOSE, "- success: %s", attack.success ? "true" : "false");

        if (attack.success)
            LOG_APPEND(TimedLog::LOG_VERBOSE, "- damage: %f", attack.damage);
    }
    else
    {
        if (attack.type == attack.MELEE)
            LOG_APPEND(TimedLog::LOG_VERBOSE, "- animation: %s", attack.attackAnimation.c_str());
    }

    MWBase::Environment::get().getMechanicsManager()->setAttackingOrSpell(attacker, attack.pressed);

    MWWorld::Ptr victim;

    if (attack.target.isPlayer)
    {
        if (attack.target.guid == mwmp::Main::get().getLocalPlayer()->guid)
            victim = MWMechanics::getPlayer();
        else if (PlayerList::getPlayer(attack.target.guid) != nullptr)
            victim = PlayerList::getPlayer(attack.target.guid)->getPtr();
    }
    else
    {
        auto controller = mwmp::Main::get().getCellController();
        if (controller->isLocalActor(attack.target.refNum, attack.target.mpNum))
            victim = controller->getLocalActor(attack.target.refNum, attack.target.mpNum)->getPtr();
        else if (controller->isDedicatedActor(attack.target.refNum, attack.target.mpNum))
            victim = controller->getDedicatedActor(attack.target.refNum, attack.target.mpNum)->getPtr();
    }

    noteFight(attacker, victim);

    // Their game normally doesn't send these, but it can hear about a new party a moment later than ours
    if (attack.isHit && !isFriendlyFire(attacker, victim))
    {
        bool isRanged = attack.type == attack.RANGED;

        MWWorld::Ptr weaponPtr;
        MWWorld::Ptr ammoPtr;

        bool usedTempRangedWeapon = false;
        bool usedTempRangedAmmo = false;

        // Get the attacker's current weapon
        //
        // Note: if using hand-to-hand, the weapon is equal to inv.end()
        if (attacker.getClass().hasInventoryStore(attacker))
        {
            MWWorld::InventoryStore &inventoryStore = attacker.getClass().getInventoryStore(attacker);
            MWWorld::ContainerStoreIterator weaponSlot = inventoryStore.getSlot(
                MWWorld::InventoryStore::Slot_CarriedRight);

            weaponPtr = weaponSlot != inventoryStore.end() ? *weaponSlot : MWWorld::Ptr();

            // Is the currently selected weapon different from the one recorded for this ranged attack?
            // If so, try to find the correct one in the attacker's inventory and use it here. If it
            // no longer exists, add it back temporarily.
            if (isRanged)
            {
                if (!weaponPtr || !Misc::StringUtils::ciEqual(weaponPtr.getCellRef().getRefId(), attack.rangedWeaponId))
                {
                    weaponPtr = inventoryStore.search(attack.rangedWeaponId);

                    if (!weaponPtr)
                    {
                        weaponPtr = *attacker.getClass().getContainerStore(attacker).add(attack.rangedWeaponId, 1, attacker);
                        usedTempRangedWeapon = true;
                    }
                }

                if (!attack.rangedAmmoId.empty())
                {
                    MWWorld::ContainerStoreIterator ammoSlot = inventoryStore.getSlot(
                        MWWorld::InventoryStore::Slot_Ammunition);
                    ammoPtr = ammoSlot != inventoryStore.end() ? *ammoSlot : MWWorld::Ptr();

                    if (!ammoPtr || !Misc::StringUtils::ciEqual(ammoPtr.getCellRef().getRefId(), attack.rangedAmmoId))
                    {
                        ammoPtr = inventoryStore.search(attack.rangedAmmoId);

                        if (!ammoPtr)
                        {
                            ammoPtr = *attacker.getClass().getContainerStore(attacker).add(attack.rangedAmmoId, 1, attacker);
                            usedTempRangedAmmo = true;
                        }
                    }
                }
            }

            if (!weaponPtr.isEmpty() && weaponPtr.getTypeName() != typeid(ESM::Weapon).name())
                weaponPtr = MWWorld::Ptr();
        }

        if (!weaponPtr.isEmpty())
        {
            LOG_APPEND(TimedLog::LOG_VERBOSE, "- weapon: %s\n- isRanged: %s\n- applyWeaponEnchantment: %s\n- applyAmmoEnchantment: %s",
                weaponPtr.getCellRef().getRefId().c_str(), isRanged ? "true" : "false", attack.applyWeaponEnchantment ? "true" : "false",
                attack.applyAmmoEnchantment ? "true" : "false");

            if (attack.applyWeaponEnchantment)
            {
                MWMechanics::CastSpell cast(attacker, victim, isRanged);
                cast.mHitPosition = attack.hitPosition.asVec3();
                cast.cast(weaponPtr, false);
            }

            if (isRanged && !ammoPtr.isEmpty() && attack.applyAmmoEnchantment)
            {
                MWMechanics::CastSpell cast(attacker, victim, isRanged);
                cast.mHitPosition = attack.hitPosition.asVec3();
                cast.cast(ammoPtr, false);
            }
        }

        if (victim.mRef != nullptr)
        {
            bool isHealthDamage = true;

            if (weaponPtr.isEmpty())
            {
                if (attacker.getClass().isBipedal(attacker))
                {
                    MWMechanics::CreatureStats &victimStats = victim.getClass().getCreatureStats(victim);
                    isHealthDamage = victimStats.isParalyzed() || victimStats.getKnockedDown();
                }
            }

            if (!isRanged)
                MWMechanics::blockMeleeAttack(attacker, victim, weaponPtr, attack.damage, 1);

            victim.getClass().onHit(victim, attack.damage, isHealthDamage, weaponPtr, attacker, attack.hitPosition.asVec3(),
                attack.success);
        }

        // Remove temporary items that may have been added above for ranged attacks
        if (isRanged && attacker.getClass().hasInventoryStore(attacker))
        {
            MWWorld::InventoryStore &inventoryStore = attacker.getClass().getInventoryStore(attacker);

            if (usedTempRangedWeapon)
                inventoryStore.remove(weaponPtr, 1, attacker);
            
            if (usedTempRangedAmmo)
                inventoryStore.remove(ammoPtr, 1, attacker);
        }
    }
}

void MechanicsHelper::processCast(Cast cast, const MWWorld::Ptr& caster)
{
    LOG_MESSAGE_SIMPLE(TimedLog::LOG_VERBOSE, "Processing cast from %s of type %i",
        caster.getClass().getName(caster).c_str(), cast.type);

    LOG_APPEND(TimedLog::LOG_VERBOSE, "- pressed: %s", cast.pressed ? "true" : "false");

    if (!cast.pressed)
    {
        LOG_APPEND(TimedLog::LOG_VERBOSE, "- success: %s", cast.success ? "true" : "false");
    }

    MWBase::Environment::get().getMechanicsManager()->setAttackingOrSpell(caster, cast.pressed);
    MWMechanics::CreatureStats &casterStats = caster.getClass().getCreatureStats(caster);

    MWWorld::Ptr victim;

    if (cast.target.isPlayer)
    {
        if (cast.target.guid == mwmp::Main::get().getLocalPlayer()->guid)
            victim = MWMechanics::getPlayer();
        else if (PlayerList::getPlayer(cast.target.guid) != nullptr)
            victim = PlayerList::getPlayer(cast.target.guid)->getPtr();
    }
    else
    {
        auto controller = mwmp::Main::get().getCellController();
        if (controller->isLocalActor(cast.target.refNum, cast.target.mpNum))
            victim = controller->getLocalActor(cast.target.refNum, cast.target.mpNum)->getPtr();
        else if (controller->isDedicatedActor(cast.target.refNum, cast.target.mpNum))
            victim = controller->getDedicatedActor(cast.target.refNum, cast.target.mpNum)->getPtr();
    }

    if (cast.type == cast.REGULAR)
    {
        casterStats.getSpells().setSelectedSpell(cast.spellId);

        if (cast.success)
            MWBase::Environment::get().getWorld()->castSpell(caster);

        LOG_APPEND(TimedLog::LOG_VERBOSE, "- spellId: %s", cast.spellId.c_str());
    }
    else if (cast.type == cast.ITEM)
    {
        casterStats.getSpells().setSelectedSpell("");

        MWWorld::InventoryStore& inventoryStore = caster.getClass().getInventoryStore(caster);

        MWWorld::ContainerStoreIterator it = inventoryStore.begin();
        for (; it != inventoryStore.end(); ++it)
        {
            if (Misc::StringUtils::ciEqual(it->getCellRef().getRefId(), cast.itemId))
                break;
        }

        // Add the item if it's missing
        if (it == inventoryStore.end())
            it = caster.getClass().getContainerStore(caster).add(cast.itemId, 1, caster);

        inventoryStore.setSelectedEnchantItem(it);
        LOG_APPEND(TimedLog::LOG_VERBOSE, "- itemId: %s", cast.itemId.c_str());
        MWBase::Environment::get().getWorld()->castSpell(caster);
        inventoryStore.setSelectedEnchantItem(inventoryStore.end());
    }
}

void MechanicsHelper::createSpellGfx(const MWWorld::Ptr& targetPtr, const std::vector<ESM::ActiveEffect>& mEffects)
{
    for (auto&& effect : mEffects)
    {
        const ESM::MagicEffect* magicEffect = MWBase::Environment::get().getWorld()->getStore().get<ESM::MagicEffect>().find(effect.mEffectId);

        const ESM::Static* castStatic;
        if (!magicEffect->mHit.empty())
            castStatic = MWBase::Environment::get().getWorld()->getStore().get<ESM::Static>().find(magicEffect->mHit);
        else
            castStatic = MWBase::Environment::get().getWorld()->getStore().get<ESM::Static>().find("VFX_DefaultHit");

        bool loop = (magicEffect->mData.mFlags & ESM::MagicEffect::ContinuousVfx) != 0;
        // Note: in case of non actor, a free effect should be fine as well
        MWRender::Animation* anim = MWBase::Environment::get().getWorld()->getAnimation(targetPtr);
        if (anim && !castStatic->mModel.empty())
        {
            anim->addEffect("meshes\\" + castStatic->mModel, magicEffect->mIndex, loop, "", magicEffect->mParticle);
        }
    }
}

bool MechanicsHelper::isStackingSpell(const std::string& id)
{
    return !MWBase::Environment::get().getWorld()->getStore().get<ESM::Spell>().search(id);
}

bool MechanicsHelper::doesEffectListContainEffect(const ESM::EffectList& effectList, short effectId, short attributeId, short skillId)
{
    for (const auto &effect : effectList.mList)
    {
        if (effect.mEffectID == effectId)
        {
            if (attributeId == -1 || effect.mAttribute == attributeId)
            {
                if (skillId == -1 || effect.mSkill == skillId)
                {
                    return true;
                }
            }
        }
    }

    return false;
}

void MechanicsHelper::unequipItemsByEffect(const MWWorld::Ptr& ptr, short enchantmentType, short effectId, short attributeId, short skillId)
{
    MWBase::World *world = MWBase::Environment::get().getWorld();
    MWWorld::InventoryStore &ptrInventory = ptr.getClass().getInventoryStore(ptr);

    for (int slot = 0; slot < MWWorld::InventoryStore::Slots; slot++)
    {
        if (ptrInventory.getSlot(slot) != ptrInventory.end())
        {
            MWWorld::ConstContainerStoreIterator itemIterator = ptrInventory.getSlot(slot);
            std::string enchantmentName = itemIterator->getClass().getEnchantment(*itemIterator);

            if (!enchantmentName.empty())
            {
                const ESM::Enchantment* enchantment = world->getStore().get<ESM::Enchantment>().find(enchantmentName);

                if (enchantment->mData.mType == enchantmentType && doesEffectListContainEffect(enchantment->mEffects, effectId, attributeId, skillId))
                    ptrInventory.unequipSlot(slot, ptr);
            }
        }
    }
}

MWWorld::Ptr MechanicsHelper::getItemPtrFromStore(const mwmp::Item& item, MWWorld::ContainerStore& store)
{
    MWWorld::Ptr closestPtr;

    for (MWWorld::ContainerStoreIterator storeIterator = store.begin(); storeIterator != store.end(); ++storeIterator)
    {
        // Enchantment charges are often in the process of refilling themselves, so don't check for them here
        if (Misc::StringUtils::ciEqual(item.refId, storeIterator->getCellRef().getRefId()) &&
            item.count == storeIterator->getRefData().getCount() &&
            item.charge == storeIterator->getCellRef().getCharge() &&
            Misc::StringUtils::ciEqual(item.soul, storeIterator->getCellRef().getSoul()))
        {
            // If we have no closestPtr, set it to the Ptr corresponding to this storeIterator; otherwise, make
            // sure the storeIterator's enchantmentCharge is closer to our goal than that of the previous closestPtr
            if (!closestPtr || abs(storeIterator->getCellRef().getEnchantmentCharge() - item.enchantmentCharge) <
                abs(closestPtr.getCellRef().getEnchantmentCharge() - item.enchantmentCharge))
            {
                closestPtr = *storeIterator;
            }
        }
    }

    return closestPtr;
}
