#ifndef OPENMW_PROCESSORRECORDDYNAMIC_HPP
#define OPENMW_PROCESSORRECORDDYNAMIC_HPP

#include "../WorldstateProcessor.hpp"

#include "apps/openmw/mwmp/DedicatedPlayer.hpp"
#include "apps/openmw/mwmp/PlayerList.hpp"

namespace mwmp
{
    class ProcessorRecordDynamic final: public WorldstateProcessor
    {
    public:
        ProcessorRecordDynamic()
        {
            BPP_INIT(ID_RECORD_DYNAMIC)
        }

        virtual void Do(WorldstatePacket &packet, Worldstate &worldstate)
        {
            worldstate.addRecords();

            PlayerList::forEach([](const RakNet::RakNetGUID&, DedicatedPlayer& player)
            {
                player.retryEquipment();
            });
        }
    };
}

#endif //OPENMW_PROCESSORRECORDDYNAMIC_HPP
