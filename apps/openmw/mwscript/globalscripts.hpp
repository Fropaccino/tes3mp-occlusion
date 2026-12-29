#ifndef GAME_SCRIPT_GLOBALSCRIPTS_H
#define GAME_SCRIPT_GLOBALSCRIPTS_H

#include <boost/variant/variant.hpp>

#include <string>
#include <map>
#include <memory>
#include <utility>

#include <stdint.h>

#include "locals.hpp"

#include "../mwworld/ptr.hpp"

/*
    Start of tes3mp addition
*/
#include <vector>

#include <components/esm/cellid.hpp>
#include <components/esm/cellref.hpp>
/*
    End of tes3mp addition
*/

namespace ESM
{
    class ESMWriter;
    class ESMReader;
    struct RefNum;
}

namespace Loading
{
    class Listener;
}

namespace MWWorld
{
    class ESMStore;
}

namespace MWScript
{
    struct GlobalScriptDesc
    {
        bool mRunning;
        Locals mLocals;
        boost::variant<MWWorld::Ptr, std::pair<ESM::RefNum, std::string> > mTarget; // Used to start targeted script

        GlobalScriptDesc();

        const MWWorld::Ptr* getPtrIfPresent() const; // Returns a Ptr if one has been resolved

        MWWorld::Ptr getPtr(); // Resolves mTarget to a Ptr and caches the (potentially empty) result

        /*
            Start of tes3mp addition

            How to find the target again. Unlike a Ptr this stays valid when the server resets the target's cell, which
            frees everything in it.
        */
        std::string mTargetId; // Empty if there is no target, or none that could be found again
        ESM::RefNum mTargetRefNum;
        ESM::CellId mTargetCell;
        bool mHasTargetCell;

        void setTarget(const MWWorld::Ptr& target);

        void forgetTarget(); // The target is about to be freed, so look for it again when it's needed
        /*
            End of tes3mp addition
        */
    };

    class GlobalScripts
    {
            const MWWorld::ESMStore& mStore;
            std::map<std::string, std::shared_ptr<GlobalScriptDesc> > mScripts;

        public:

            GlobalScripts (const MWWorld::ESMStore& store);

            void addScript (const std::string& name, const MWWorld::Ptr& target = MWWorld::Ptr());

            void removeScript (const std::string& name);

            bool isRunning (const std::string& name) const;

            void run();
            ///< run all active global scripts

            void clear();

            void addStartup();
            ///< Add startup script

            int countSavedGameRecords() const;

            void write (ESM::ESMWriter& writer, Loading::Listener& progress) const;

            bool readRecord (ESM::ESMReader& reader, uint32_t type, const std::map<int, int>& contentFileMap);
            ///< Records for variables that do not exist are dropped silently.
            ///
            /// \return Known type?

            Locals& getLocals (const std::string& name);
            ///< If the script \a name has not been added as a global script yet, it is added
            /// automatically, but is not set to running state.

            const Locals* getLocalsIfPresent (const std::string& name) const;

            void updatePtrs(const MWWorld::Ptr& base, const MWWorld::Ptr& updated);
            ///< Update the Ptrs stored in mTarget. Should be called after the reference has been moved to a new cell.

            /*
                Start of tes3mp addition
            */
            void forgetObjects(const MWWorld::CellStore* cell, const std::vector<MWWorld::Ptr>& movedObjects);
            ///< Should be called before a cell is freed, with the objects from it that are now in other cells

            std::string describe() const;
            ///< What the scripts are doing, for the server to keep, because there are no saved games in multiplayer.
            /// One line per script that is running or has values, with tabs between: its name, 1 if it is running, the id,
            /// index, content file and cell of its target (the cell is ":x,y" outside), and each variable that isn't 0 as
            /// name=value.

            std::string describeRunning() const;
            ///< The names of the scripts that are running

            void restore(const std::string& description);
            ///< Continue the scripts of a description. Scripts and variables that no longer exist are left out.
            /*
                End of tes3mp addition
            */
    };
}

#endif
