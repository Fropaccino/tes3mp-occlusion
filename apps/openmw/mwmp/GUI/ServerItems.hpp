#ifndef OPENMW_SERVERITEMS_HPP
#define OPENMW_SERVERITEMS_HPP

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../../mwgui/itemmodel.hpp"

namespace MWWorld
{
    class ManualRef;
}

namespace mwmp
{
    /// An item that the server told about. It isn't in any inventory of this game.
    struct ServerItem
    {
        /// The key is "<id>|<condition>|<enchantment charge>|<soul>", with -1 for a full condition or charge
        ServerItem(const std::string& key, int count);
        ~ServerItem();
        ServerItem(ServerItem&&);
        ServerItem& operator=(ServerItem&&);

        std::string mKey;
        int mCount;
        std::unique_ptr<MWWorld::ManualRef> mRef;   // null if this game doesn't know the item

        std::string getName() const;
        int getValue() const;
    };

    /// Shows items from the server in an ItemView, with the icons and tooltips of the inventory
    class ServerItemModel : public MWGui::ItemModel
    {
    public:
        /// Items that this game doesn't know are left out
        void setItems(std::vector<ServerItem> items);
        const std::vector<ServerItem>& getItems() const { return mItems; }

        MWGui::ItemStack getItem(ModelIndex index) override;
        size_t getItemCount() override;
        ModelIndex getIndex(MWGui::ItemStack item) override;
        void update() override {}
        MWWorld::Ptr copyItem(const MWGui::ItemStack& item, size_t count, bool allowAutoEquip = true) override;
        void removeItem(const MWGui::ItemStack& item, size_t count) override;

    private:
        std::vector<ServerItem> mItems;
    };

    std::vector<std::string> splitText(const std::string& text, char separator);

    /// Reads the lines "key=value". A key that comes more than once gets a value with several lines.
    std::map<std::string, std::string> readValues(const std::string& text);
}

#endif
