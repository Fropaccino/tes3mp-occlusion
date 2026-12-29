#include "referenceinterface.hpp"

namespace MWGui
{
    ReferenceInterface::ReferenceInterface()
    {
    }

    ReferenceInterface::~ReferenceInterface()
    {
    }

    void ReferenceInterface::checkReferenceAvailable()
    {
        // check if count of the reference has become 0
        if (!mPtr.isEmpty() && mPtr.getRefData().getCount() == 0)
        {
            mPtr = MWWorld::Ptr();
            onReferenceUnavailable();
        }
    }

    /*
        Start of tes3mp addition

        Does this window need something from this cell, or one of these objects?
    */
    bool ReferenceInterface::refersTo(const MWWorld::CellStore* cell, const std::vector<MWWorld::Ptr>& objects) const
    {
        if (mPtr.isEmpty())
            return false;

        if (mPtr.isInCell() && mPtr.getCell() == cell)
            return true;

        for (const MWWorld::Ptr& object : objects)
        {
            if (object == mPtr)
                return true;
        }

        return false;
    }
    /*
        End of tes3mp addition
    */
}
