#include "ServerItems.hpp"

#include <stdexcept>

#include <MyGUI_StringUtility.h>

#include <components/openmw-mp/TimedLog.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/world.hpp"

#include "../../mwworld/class.hpp"
#include "../../mwworld/esmstore.hpp"
#include "../../mwworld/manualref.hpp"

mwmp::ServerItem::ServerItem(const std::string& key, int count)
    : mKey(key)
    , mCount(count)
{
    std::vector<std::string> fields = splitText(key, '|');
    fields.resize(4);
    try
    {
        mRef.reset(new MWWorld::ManualRef(MWBase::Environment::get().getWorld()->getStore(), fields[0], count));
        MWWorld::CellRef& cellRef = mRef->getPtr().getCellRef();
        const int condition = MyGUI::utility::parseValue<int>(fields[1].empty() ? "-1" : fields[1]);
        if (condition >= 0)
            cellRef.setCharge(condition);
        const float charge = MyGUI::utility::parseValue<float>(fields[2].empty() ? "-1" : fields[2]);
        if (charge >= 0.f)
            cellRef.setEnchantmentCharge(charge);
        if (!fields[3].empty())
            cellRef.setSoul(fields[3]);
    }
    catch (const std::exception& e)
    {
        LOG_MESSAGE_SIMPLE(TimedLog::LOG_WARN, "Can't show the item %s: %s", key.c_str(), e.what());
        mRef.reset();
    }
}

mwmp::ServerItem::~ServerItem() = default;
mwmp::ServerItem::ServerItem(ServerItem&&) = default;
mwmp::ServerItem& mwmp::ServerItem::operator=(ServerItem&&) = default;

std::string mwmp::ServerItem::getName() const
{
    return mRef->getPtr().getClass().getName(mRef->getPtr());
}

int mwmp::ServerItem::getValue() const
{
    return mRef->getPtr().getClass().getValue(mRef->getPtr()) * mCount;
}

void mwmp::ServerItemModel::setItems(std::vector<ServerItem> items)
{
    mItems.clear();
    for (ServerItem& item : items)
    {
        if (item.mRef)
            mItems.push_back(std::move(item));
    }
}

MWGui::ItemStack mwmp::ServerItemModel::getItem(ModelIndex index)
{
    if (index < 0 || index >= static_cast<int>(mItems.size()))
        throw std::runtime_error("Invalid index for an item from the server");
    return MWGui::ItemStack(mItems[index].mRef->getPtr(), this, mItems[index].mCount);
}

size_t mwmp::ServerItemModel::getItemCount()
{
    return mItems.size();
}

MWGui::ItemModel::ModelIndex mwmp::ServerItemModel::getIndex(MWGui::ItemStack item)
{
    for (size_t i = 0; i < mItems.size(); ++i)
    {
        if (mItems[i].mRef->getPtr() == item.mBase)
            return static_cast<int>(i);
    }
    return -1;
}

MWWorld::Ptr mwmp::ServerItemModel::copyItem(const MWGui::ItemStack& /*item*/, size_t /*count*/, bool /*allowAutoEquip*/)
{
    throw std::runtime_error("Items from the server can only be looked at");
}

void mwmp::ServerItemModel::removeItem(const MWGui::ItemStack& /*item*/, size_t /*count*/)
{
    throw std::runtime_error("Items from the server can only be looked at");
}

std::vector<std::string> mwmp::splitText(const std::string& text, char separator)
{
    std::vector<std::string> parts;
    size_t start = 0;
    for (size_t end; (end = text.find(separator, start)) != std::string::npos; start = end + 1)
        parts.push_back(text.substr(start, end - start));
    parts.push_back(text.substr(start));
    return parts;
}

std::map<std::string, std::string> mwmp::readValues(const std::string& text)
{
    std::map<std::string, std::string> values;
    for (const std::string& line : splitText(text, '\n'))
    {
        const size_t separator = line.find('=');
        if (separator == std::string::npos)
            continue;
        const auto added = values.emplace(line.substr(0, separator), line.substr(separator + 1));
        if (!added.second)
            added.first->second += "\n" + line.substr(separator + 1);
    }
    return values;
}
