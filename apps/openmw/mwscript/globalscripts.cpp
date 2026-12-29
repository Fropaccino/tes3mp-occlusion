#include "globalscripts.hpp"

/*
    Start of tes3mp addition
*/
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <locale>
#include <sstream>
/*
    End of tes3mp addition
*/

#include <components/debug/debuglog.hpp>
#include <components/misc/stringops.hpp>
#include <components/esm/esmwriter.hpp>
#include <components/esm/globalscript.hpp>

#include "../mwworld/cellstore.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"

#include "../mwbase/environment.hpp"
#include "../mwbase/world.hpp"
#include "../mwbase/scriptmanager.hpp"

#include "interpretercontext.hpp"

namespace
{
    struct ScriptCreatingVisitor : public boost::static_visitor<ESM::GlobalScript>
    {
        ESM::GlobalScript operator()(const MWWorld::Ptr &ptr) const
        {
            ESM::GlobalScript script;
            script.mTargetRef.unset();
            script.mRunning = false;
            if (!ptr.isEmpty())
            {
                if (ptr.getCellRef().hasContentFile())
                {
                    script.mTargetId = ptr.getCellRef().getRefId();
                    script.mTargetRef = ptr.getCellRef().getRefNum();
                }
                else if (MWBase::Environment::get().getWorld()->getPlayerPtr() == ptr)
                    script.mTargetId = ptr.getCellRef().getRefId();
            }
            return script;
        }

        ESM::GlobalScript operator()(const std::pair<ESM::RefNum, std::string> &pair) const
        {
            ESM::GlobalScript script;
            script.mTargetId = pair.second;
            script.mTargetRef = pair.first;
            script.mRunning = false;
            return script;
        }
    };

    struct PtrGettingVisitor : public boost::static_visitor<const MWWorld::Ptr*>
    {
        const MWWorld::Ptr* operator()(const MWWorld::Ptr &ptr) const
        {
            return &ptr;
        }

        const MWWorld::Ptr* operator()(const std::pair<ESM::RefNum, std::string> &pair) const
        {
            return nullptr;
        }
    };

    struct PtrResolvingVisitor : public boost::static_visitor<MWWorld::Ptr>
    {
        MWWorld::Ptr operator()(const MWWorld::Ptr &ptr) const
        {
            return ptr;
        }

        MWWorld::Ptr operator()(const std::pair<ESM::RefNum, std::string> &pair) const
        {
            if (pair.second.empty())
                return MWWorld::Ptr();
            else if(pair.first.hasContentFile())
                return MWBase::Environment::get().getWorld()->searchPtrViaRefNum(pair.second, pair.first);
            return MWBase::Environment::get().getWorld()->searchPtr(pair.second, false);
        }
    };

    class MatchPtrVisitor : public boost::static_visitor<bool>
    {
        const MWWorld::Ptr& mPtr;
    public:
        MatchPtrVisitor(const MWWorld::Ptr& ptr) : mPtr(ptr) {}

        bool operator()(const MWWorld::Ptr &ptr) const
        {
            return ptr == mPtr;
        }

        bool operator()(const std::pair<ESM::RefNum, std::string> &pair) const
        {
            return false;
        }
    };
}

namespace MWScript
{
    GlobalScriptDesc::GlobalScriptDesc() : mRunning (false), mTargetCell(), mHasTargetCell (false)
    {
        mTargetRefNum.unset();
    }

    const MWWorld::Ptr* GlobalScriptDesc::getPtrIfPresent() const
    {
        return boost::apply_visitor(PtrGettingVisitor(), mTarget);
    }

    MWWorld::Ptr GlobalScriptDesc::getPtr()
    {
        MWWorld::Ptr ptr = boost::apply_visitor(PtrResolvingVisitor(), mTarget);

        /*
            Start of tes3mp addition

            So far only the cells that already exist have been searched, and the target's cell may not be one of them,
            because it hasn't been visited since the login or because the server has reset it
        */
        if (ptr.isEmpty() && mHasTargetCell)
        {
            try
            {
                MWBase::World* world = MWBase::Environment::get().getWorld();
                MWWorld::CellStore* cellStore = mTargetCell.mPaged ?
                    world->getExterior(mTargetCell.mIndex.mX, mTargetCell.mIndex.mY) : world->getInterior(mTargetCell.mWorldspace);
                cellStore->load();
                ptr = cellStore->searchViaRefNum(mTargetRefNum);
            }
            catch (const std::exception& exception)
            {
                Log(Debug::Warning) << "Failed to find " << mTargetId << ", the target of a script: " << exception.what();
            }
        }
        /*
            End of tes3mp addition
        */

        mTarget = ptr;
        return ptr;
    }

    /*
        Start of tes3mp addition

        How to find the target again
    */
    void GlobalScriptDesc::setTarget(const MWWorld::Ptr& target)
    {
        mTarget = target;
        mTargetId.clear();
        mTargetRefNum.unset();
        mTargetCell = ESM::CellId();
        mHasTargetCell = false;

        if (target.isEmpty())
            return;

        if (target == MWBase::Environment::get().getWorld()->getPlayerPtr())
            mTargetId = "player";
        else if (target.isInCell() && target.getCellRef().hasContentFile())
        {
            mTargetId = target.getCellRef().getRefId();
            mTargetRefNum = target.getCellRef().getRefNum();
            mTargetCell = target.getCell()->getCell()->getCellId();
            mHasTargetCell = true;
        }
    }

    void GlobalScriptDesc::forgetTarget()
    {
        mTarget = std::make_pair(mTargetRefNum, mTargetId);
    }
    /*
        End of tes3mp addition
    */


    GlobalScripts::GlobalScripts (const MWWorld::ESMStore& store)
    : mStore (store)
    {}

    void GlobalScripts::addScript (const std::string& name, const MWWorld::Ptr& target)
    {
        const auto iter = mScripts.find (::Misc::StringUtils::lowerCase (name));

        if (iter==mScripts.end())
        {
            if (const ESM::Script *script = mStore.get<ESM::Script>().search(name))
            {
                auto desc = std::make_shared<GlobalScriptDesc>();
                /*
                    Start of tes3mp change (minor)

                    Remember how to find the target again
                */
                desc->setTarget (target);
                /*
                    End of tes3mp change (minor)
                */
                desc->mRunning = true;
                desc->mLocals.configure (*script);
                /*
                    Start of tes3mp change (minor)

                    Everything else looks for scripts by their name in lower case
                */
                mScripts.insert (std::make_pair(::Misc::StringUtils::lowerCase (name), desc));
                /*
                    End of tes3mp change (minor)
                */
            }
            else
            {
                Log(Debug::Error) << "Failed to add global script " << name << ": script record not found";
            }
        }
        else if (!iter->second->mRunning)
        {
            iter->second->mRunning = true;
            /*
                Start of tes3mp change (minor)

                Remember how to find the target again
            */
            iter->second->setTarget (target);
            /*
                End of tes3mp change (minor)
            */
        }
    }

    void GlobalScripts::removeScript (const std::string& name)
    {
        const auto iter = mScripts.find (::Misc::StringUtils::lowerCase (name));

        if (iter!=mScripts.end())
            iter->second->mRunning = false;
    }

    bool GlobalScripts::isRunning (const std::string& name) const
    {
        const auto iter = mScripts.find (::Misc::StringUtils::lowerCase (name));

        if (iter==mScripts.end())
            return false;

        return iter->second->mRunning;
    }

    void GlobalScripts::run()
    {
        for (const auto& script : mScripts)
        {
            if (script.second->mRunning)
            {
                MWScript::InterpreterContext context(script.second);

                /*
                    Start of tes3mp addition

                    Mark this InterpreterContext as having a SCRIPT_GLOBAL context
                    and as currently running the script with this name, so that
                    packets sent by the Interpreter can have their
                    origin determined by serverside scripts
                */
                context.trackContextType(Interpreter::Context::SCRIPT_GLOBAL);
                context.trackCurrentScriptName(script.first);
                /*
                    End of tes3mp addition
                */

                if (!MWBase::Environment::get().getScriptManager()->run(script.first, context))
                    script.second->mRunning = false;
            }
        }
    }

    void GlobalScripts::clear()
    {
        mScripts.clear();
    }

    void GlobalScripts::addStartup()
    {
        // make list of global scripts to be added
        std::vector<std::string> scripts;

        scripts.emplace_back("main");

        for (MWWorld::Store<ESM::StartScript>::iterator iter =
            mStore.get<ESM::StartScript>().begin();
            iter != mStore.get<ESM::StartScript>().end(); ++iter)
        {
            scripts.push_back (iter->mId);
        }

        // add scripts
        for (std::vector<std::string>::const_iterator iter (scripts.begin());
            iter!=scripts.end(); ++iter)
        {
            try
            {
                addScript (*iter);
            }
            catch (const std::exception& exception)
            {
                Log(Debug::Error)
                    << "Failed to add start script " << *iter << " because an exception has "
                    << "been thrown: " << exception.what();
            }
        }
    }

    int GlobalScripts::countSavedGameRecords() const
    {
        return mScripts.size();
    }

    void GlobalScripts::write (ESM::ESMWriter& writer, Loading::Listener& progress) const
    {
        for (const auto& iter : mScripts)
        {
            ESM::GlobalScript script = boost::apply_visitor (ScriptCreatingVisitor(), iter.second->mTarget);

            script.mId = iter.first;

            iter.second->mLocals.write (script.mLocals, iter.first);

            script.mRunning = iter.second->mRunning ? 1 : 0;

            writer.startRecord (ESM::REC_GSCR);
            script.save (writer);
            writer.endRecord (ESM::REC_GSCR);
        }
    }

    bool GlobalScripts::readRecord (ESM::ESMReader& reader, uint32_t type, const std::map<int, int>& contentFileMap)
    {
        if (type==ESM::REC_GSCR)
        {
            ESM::GlobalScript script;
            script.load (reader);

            if (script.mTargetRef.hasContentFile())
            {
                auto iter = contentFileMap.find(script.mTargetRef.mContentFile);
                if (iter != contentFileMap.end())
                    script.mTargetRef.mContentFile = iter->second;
            }

            auto iter = mScripts.find (script.mId);

            if (iter==mScripts.end())
            {
                if (const ESM::Script *scriptRecord = mStore.get<ESM::Script>().search (script.mId))
                {
                    try
                    {
                        auto desc = std::make_shared<GlobalScriptDesc>();
                        if (!script.mTargetId.empty())
                        {
                            desc->mTarget = std::make_pair(script.mTargetRef, script.mTargetId);
                        }
                        desc->mLocals.configure (*scriptRecord);

                        iter = mScripts.insert (std::make_pair (script.mId, desc)).first;
                    }
                    catch (const std::exception& exception)
                    {
                        Log(Debug::Error)
                            << "Failed to add start script " << script.mId
                            << " because an exception has been thrown: " << exception.what();

                        return true;
                    }
                }
                else // script does not exist anymore
                    return true;
            }

            iter->second->mRunning = script.mRunning!=0;
            iter->second->mLocals.read (script.mLocals, script.mId);

            return true;
        }

        return false;
    }

    Locals& GlobalScripts::getLocals (const std::string& name)
    {
        std::string name2 = ::Misc::StringUtils::lowerCase (name);
        auto iter = mScripts.find (name2);

        if (iter==mScripts.end())
        {
            const ESM::Script *script = mStore.get<ESM::Script>().find (name);

            auto desc = std::make_shared<GlobalScriptDesc>();
            desc->mLocals.configure (*script);

            iter = mScripts.insert (std::make_pair (name2, desc)).first;
        }

        return iter->second->mLocals;
    }

    const Locals* GlobalScripts::getLocalsIfPresent (const std::string& name) const
    {
        std::string name2 = ::Misc::StringUtils::lowerCase (name);
        auto iter = mScripts.find (name2);
        if (iter==mScripts.end())
            return nullptr;
        return &iter->second->mLocals;
    }

    void GlobalScripts::updatePtrs(const MWWorld::Ptr& base, const MWWorld::Ptr& updated)
    {
        MatchPtrVisitor visitor(base);
        for (const auto& script : mScripts)
        {
            /*
                Start of tes3mp change (minor)

                Remember how to find the target again
            */
            if (boost::apply_visitor (visitor, script.second->mTarget))
                script.second->setTarget (updated);
            /*
                End of tes3mp change (minor)
            */
        }
    }

    /*
        Start of tes3mp addition
    */
    void GlobalScripts::forgetObjects(const MWWorld::CellStore* cell, const std::vector<MWWorld::Ptr>& movedObjects)
    {
        for (const auto& script : mScripts)
        {
            const MWWorld::Ptr* target = script.second->getPtrIfPresent();
            if (target == nullptr || target->isEmpty())
                continue;

            const bool isMovedObject = std::any_of(movedObjects.begin(), movedObjects.end(),
                [target](const MWWorld::Ptr& object) { return object.getBase() == target->getBase(); });
            if (target->mCell == cell || isMovedObject)
                script.second->forgetTarget();
        }
    }

    std::string GlobalScripts::describe() const
    {
        const std::vector<std::string>& contentFiles = MWBase::Environment::get().getWorld()->getContentFiles();
        std::string description;

        for (const auto& iter : mScripts)
        {
            // Keeps the calendar, which is the server's
            if (iter.first == "main")
                continue;

            ESM::Locals locals;
            iter.second->mLocals.write(locals, iter.first);

            std::ostringstream values;
            values.imbue(std::locale::classic());
            values.precision(9);
            for (const auto& variable : locals.mVariables)
            {
                if (variable.second.getType() == ESM::VT_Float)
                {
                    const float value = variable.second.getFloat();
                    if (value != 0 && std::isfinite(value))
                        values << '\t' << variable.first << '=' << value;
                }
                else if (variable.second.getInteger() != 0)
                    values << '\t' << variable.first << '=' << variable.second.getInteger();
            }

            // Start scripts are running at every login anyway
            const bool isStartScript = mStore.get<ESM::StartScript>().search(iter.first) != nullptr;
            if (values.str().empty() && iter.second->mRunning == isStartScript)
                continue;

            const GlobalScriptDesc& desc = *iter.second;
            std::ostringstream target;
            target.imbue(std::locale::classic());
            target << desc.mTargetId << '\t';
            if (desc.mHasTargetCell && desc.mTargetRefNum.mContentFile < static_cast<int>(contentFiles.size()))
            {
                // By name, because the order of the content files can change
                target << desc.mTargetRefNum.mIndex << '\t' << contentFiles[desc.mTargetRefNum.mContentFile] << '\t';
                if (desc.mTargetCell.mPaged)
                    target << ':' << desc.mTargetCell.mIndex.mX << ',' << desc.mTargetCell.mIndex.mY;
                else
                    target << desc.mTargetCell.mWorldspace;
            }
            else
                target << "\t\t";

            description += iter.first + '\t' + (desc.mRunning ? '1' : '0') + '\t' + target.str() + values.str() + '\n';
        }

        return description;
    }

    std::string GlobalScripts::describeRunning() const
    {
        std::string names;
        for (const auto& script : mScripts)
        {
            if (script.second->mRunning)
                names += script.first + '\n';
        }
        return names;
    }

    void GlobalScripts::restore(const std::string& description)
    {
        const std::vector<std::string>& contentFiles = MWBase::Environment::get().getWorld()->getContentFiles();
        std::istringstream stream(description);
        std::string line;

        while (std::getline(stream, line))
        {
            std::vector<std::string> fields;
            std::istringstream lineStream(line);
            for (std::string field; std::getline(lineStream, field, '\t');)
                fields.push_back(field);
            if (fields.size() < 2)
                continue;
            fields.resize(std::max<std::size_t>(fields.size(), 6));

            const std::string name = ::Misc::StringUtils::lowerCase(fields[0]);
            const ESM::Script* record = mStore.get<ESM::Script>().search(name);
            if (record == nullptr)
                continue;

            try
            {
                auto desc = std::make_shared<GlobalScriptDesc>();
                desc->mRunning = fields[1] == "1";
                desc->mTargetId = fields[2];

                const auto contentFile = std::find_if(contentFiles.begin(), contentFiles.end(),
                    [&fields](const std::string& file) { return ::Misc::StringUtils::ciEqual(file, fields[4]); });
                if (contentFile != contentFiles.end())
                {
                    desc->mTargetRefNum.mIndex = std::strtoul(fields[3].c_str(), nullptr, 10);
                    desc->mTargetRefNum.mContentFile = static_cast<int>(contentFile - contentFiles.begin());
                    desc->mHasTargetCell = true;
                    if (fields[5].compare(0, 1, ":") == 0)
                    {
                        char separator = 0;
                        std::istringstream cellStream(fields[5].substr(1));
                        cellStream.imbue(std::locale::classic());
                        cellStream >> desc->mTargetCell.mIndex.mX >> separator >> desc->mTargetCell.mIndex.mY;
                        desc->mTargetCell.mPaged = true;
                    }
                    else
                        desc->mTargetCell.mWorldspace = fields[5];
                }
                desc->forgetTarget();

                // A start script has already been running since the login, and configure() would copy its values
                mScripts.erase(name);
                desc->mLocals.configure(*record);

                ESM::Locals locals;
                for (std::size_t i = 6; i < fields.size(); ++i)
                {
                    const std::size_t equals = fields[i].find('=');
                    if (equals == std::string::npos || equals == 0)
                        continue;
                    const std::string value = fields[i].substr(equals + 1);
                    ESM::Variant variant(static_cast<int>(std::strtol(value.c_str(), nullptr, 10)));
                    if (value.find_first_of(".eE") != std::string::npos)
                    {
                        float number = 0.f;
                        std::istringstream valueStream(value);
                        valueStream.imbue(std::locale::classic());
                        valueStream >> number;
                        variant = ESM::Variant(number);
                    }
                    locals.mVariables.emplace_back(fields[i].substr(0, equals), variant);
                }
                desc->mLocals.read(locals, name);

                mScripts[name] = desc;
            }
            catch (const std::exception& exception)
            {
                Log(Debug::Error) << "Failed to continue script " << name << ": " << exception.what();
            }
        }
    }
    /*
        End of tes3mp addition
    */
}
