#ifndef OPENMW_MECHANICSHELPER_HPP
#define OPENMW_MECHANICSHELPER_HPP

#include <components/openmw-mp/Base/BaseStructs.hpp>

#include "../mwworld/containerstore.hpp"

#include <osg/Vec3f>


namespace MechanicsHelper
{
    osg::Vec3f getLinearInterpolation(osg::Vec3f start, osg::Vec3f end, float percent);
    ESM::Position getPositionFromVector(osg::Vec3f vector);

    void spawnLeveledCreatures(MWWorld::CellStore* cellStore);

    bool isUsingRangedWeapon(const MWWorld::Ptr& ptr);

    mwmp::Attack *getLocalAttack(const MWWorld::Ptr& ptr);
    mwmp::Attack *getDedicatedAttack(const MWWorld::Ptr& ptr);

    mwmp::Cast *getLocalCast(const MWWorld::Ptr& ptr);
    mwmp::Cast *getDedicatedCast(const MWWorld::Ptr& ptr);

    MWWorld::Ptr getPlayerPtr(const mwmp::Target& target);
    unsigned int getActorId(const mwmp::Target& target);

    mwmp::Item getItem(const MWWorld::Ptr& itemPtr, int count);
    mwmp::Target getTarget(const MWWorld::Ptr& ptr);
    void clearTarget(mwmp::Target& target);
    bool isEmptyTarget(const mwmp::Target& target);

    void assignAttackTarget(mwmp::Attack* attack, const MWWorld::Ptr& target);
    void resetAttack(mwmp::Attack* attack);
    void resetCast(mwmp::Cast* cast);

    // See whether playerChecked belongs to playerWithTeam's team
    // Note: This is not supposed to also check if playerWithTeam is on playerChecked's
    //       team, because it should technically be possible to be allied to someone
    //       who isn't mutually allied to you
    bool isTeamMember(const MWWorld::Ptr& playerChecked, const MWWorld::Ptr& playerWithTeam);

    // Whether this would hurt a member of the attacker's party, which only happens in a duel. Attackers can be
    // players or their summons. Only known when the player of this client is the attacker or the victim.
    bool isFriendlyFire(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim);

    bool getSpellSuccess(std::string spellId, const MWWorld::Ptr& caster);

    // Remember who an actor is fighting, replacing a player's previous opponent if it is gone or is another player
    void recordHitAttempt(const MWWorld::Ptr& actor, const MWWorld::Ptr& opponent);
    // Count hits by a player on another player's follower as hits on that player, so the follower can fight back
    void recordHitOnFollower(const MWWorld::Ptr& follower, const MWWorld::Ptr& attacker);
    // Make a player forget their opponent if it is gone or, when this client can't tell whether they are still
    // fighting, if there have been no more hits between them for a while
    void expireHitAttempt(const MWWorld::Ptr& player);
    // Whether an actor run by another client, whose combat state isn't known here, attacks this victim on purpose
    bool isDedicatedActorFighting(const MWWorld::Ptr& actor, const MWWorld::Ptr& victim);
    // Whether an actor following a player is still fighting another player that their leader isn't fighting (anymore)
    bool shouldStopFightingPlayer(const MWWorld::Ptr& actor, const MWWorld::Ptr& target);

    // Remember for a few seconds that there was an attack between these two, if a player or someone on a player's
    // side is involved, because the combat state of actors run by other clients isn't known here
    void noteFight(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim);
    // Whether an actor that isn't a player is fighting any player, or someone on a player's side
    bool isEnemyOfPlayers(const MWWorld::Ptr& actor);
    // Whether two players have been hitting each other on purpose
    bool arePlayersFighting(const MWWorld::Ptr& first, const MWWorld::Ptr& second);

    void processAttack(mwmp::Attack attack, const MWWorld::Ptr& attacker);
    void processCast(mwmp::Cast cast, const MWWorld::Ptr& caster);

    void createSpellGfx(const MWWorld::Ptr& targetPtr, const std::vector<ESM::ActiveEffect>& mEffects);

    bool isStackingSpell(const std::string& id);
    bool doesEffectListContainEffect(const ESM::EffectList& effectList, short effectId, short attributeId = -1, short skillId = -1);
    void unequipItemsByEffect(const MWWorld::Ptr& ptr, short enchantmentType, short effectId, short attributeId = -1, short skillId = -1);

    MWWorld::Ptr getItemPtrFromStore(const mwmp::Item& item, MWWorld::ContainerStore& store);
}


#endif //OPENMW_MECHANICSHELPER_HPP
