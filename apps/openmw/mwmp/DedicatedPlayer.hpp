#ifndef OPENMW_DEDICATEDPLAYER_HPP
#define OPENMW_DEDICATEDPLAYER_HPP

#include <components/esm/custommarkerstate.hpp>
#include <components/esm/loadcrea.hpp>
#include <components/esm/loadnpc.hpp>
#include <components/openmw-mp/Base/BasePlayer.hpp>

#include "../mwclass/npc.hpp"

#include "../mwmechanics/aisequence.hpp"

#include "../mwworld/manualref.hpp"

#include "MovementSmoother.hpp"

#include <map>
#include <RakNetTypes.h>

namespace MWMechanics
{
    class Actor;
}

namespace mwmp
{
    class DedicatedPlayer : public BasePlayer
    {
        friend class PlayerList;

    public:

        void update(float dt);

        void move(float dt);
        /// Called for each position packet
        void receivePosition();
        /// Put the player back where their own game has them, after our physics have moved them
        /// @return false if our physics decide where they are
        bool applySmoothedPosition();
        /// Whether the player may be shown in this cell: the one they are in, or the one that they are just walking out of or into
        bool canBeShownInCell(const ESM::Cell& otherCell) const;
        void setBaseInfo();
        void setStatsDynamic();
        void setAnimFlags();
        void setAttributes();
        void setSkills();
        void setEquipment();
        /// Put on items whose records weren't known yet
        void retryEquipment();
        void setShapeshift();
        void setCell();

        void playAnimation();
        void playSpeech();

        void equipItem(std::string itemId, bool noSound = false);
        void die();
        void resurrect();

        void addSpellsActive();
        void removeSpellsActive();
        void setSpellsActive();

        void updateMarker();
        void removeMarker();
        void enableMarker();

        void createReference(const std::string& recId);
        void deleteReference();

        MWWorld::Ptr getPtr();
        MWWorld::ManualRef* getRef();

        void setPtr(const MWWorld::Ptr& newPtr);
        void reloadPtr();

    private:

        DedicatedPlayer(RakNet::RakNetGUID guid);
        virtual ~DedicatedPlayer();

        MWWorld::ManualRef* reference;

        MWWorld::Ptr ptr;

        ESM::CustomMarker marker;
        bool markerEnabled;

        std::string previousRace;
        std::string previousCreatureRefId;
        bool previousDisplayCreatureName;

        std::string creatureRecordId;

        bool hasReceivedInitialEquipment;
        bool isMissingEquipmentRecord;
        bool hasFinishedInitialTeleportation;
        bool isLevitationPurged;

        bool wasJumping;

        MovementSmoother smoother;
        ESM::Position smoothedPosition;
        bool hasSmoothedPosition;
    };
}
#endif //OPENMW_DEDICATEDPLAYER_HPP
