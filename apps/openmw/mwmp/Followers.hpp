#ifndef OPENMW_MWMP_FOLLOWERS_HPP
#define OPENMW_MWMP_FOLLOWERS_HPP

#include <string>

namespace mwmp
{
    /// Keeps the player's followers and summons with them. Doors, travel services, Recall and the Intervention spells
    /// bring them along in MWWorld::ActionTeleport; this has the rest:
    ///
    /// - The server moves the player somewhere, for example when they pick a mark in its Recall menu. It sends the
    ///   miscellaneous item record "mt_goto" with "<x>,<y>,<z>,<rotation x>,<rotation z>,<cell>" as its name (exterior
    ///   cells as "<x>, <y>"), and the game moves the player like a teleport door does.
    /// - Everyone arrives in the same spot, so followers are moved a step away from the player and from each other.
    /// - A follower outdoors falls so far behind that the cell they're in is about to be unloaded, or
    ///   is stuck somewhere far away for a while.
    namespace Followers
    {
        /// Moves the player and their followers to the place in a "mt_goto" record
        void travel(const std::string& destination);

        /// The player is about to go somewhere with their followers
        void makeRoomSoon();

        /// Makes room after an arrival and brings those who fell far behind; call it once per frame
        void update(float dt);
    }
}

#endif
