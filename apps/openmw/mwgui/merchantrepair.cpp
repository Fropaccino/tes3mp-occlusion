#include "merchantrepair.hpp"

#include <components/esm/loadgmst.hpp>

#include <MyGUI_Button.h>
#include <MyGUI_ScrollView.h>
#include <MyGUI_Gui.h>

/*
    Start of tes3mp addition

    Include additional headers for multiplayer purposes
*/
#include "../mwmp/Main.hpp"
#include "../mwmp/Networking.hpp"
#include "../mwmp/ObjectList.hpp"
#include "../mwmp/LocalPlayer.hpp"
#include "../mwmp/MechanicsHelper.hpp"
/*
    End of tes3mp addition
*/

#include "../mwbase/world.hpp"
#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/windowmanager.hpp"

#include "../mwmechanics/creaturestats.hpp"
#include "../mwmechanics/actorutil.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/containerstore.hpp"
#include "../mwworld/esmstore.hpp"

namespace MWGui
{
MerchantRepair::MerchantRepair()
    : WindowBase("openmw_merchantrepair.layout")
{
    getWidget(mList, "RepairView");
    getWidget(mOkButton, "OkButton");
    getWidget(mGoldLabel, "PlayerGold");
    getWidget(mRepairAllButton, "RepairAllButton");

    mOkButton->eventMouseButtonClick += MyGUI::newDelegate(this, &MerchantRepair::onOkButtonClick);
    mRepairAllButton->eventMouseButtonClick += MyGUI::newDelegate(this, &MerchantRepair::onRepairAllButtonClick);
}

void MerchantRepair::setPtr(const MWWorld::Ptr &actor)
{
    mActor = actor;

    while (mList->getChildCount())
        MyGUI::Gui::getInstance().destroyWidget(mList->getChildAt(0));

    int lineHeight = MWBase::Environment::get().getWindowManager()->getFontHeight() + 2;
    int currentY = 0;
    int totalPrice = 0;

    MWWorld::Ptr player = MWMechanics::getPlayer();
    int playerGold = player.getClass().getContainerStore(player).count(MWWorld::ContainerStore::sGoldId);

    MWWorld::ContainerStore& store = player.getClass().getContainerStore(player);
    int categories = MWWorld::ContainerStore::Type_Weapon | MWWorld::ContainerStore::Type_Armor;
    for (MWWorld::ContainerStoreIterator iter (store.begin(categories)); iter!=store.end(); ++iter)
    {
        if (iter->getClass().hasItemHealth(*iter))
        {
            int maxDurability = iter->getClass().getItemMaxHealth(*iter);
            int durability = iter->getClass().getItemHealth(*iter);
            if (maxDurability == durability || maxDurability == 0)
                continue;

            int basePrice = iter->getClass().getValue(*iter);
            float fRepairMult = MWBase::Environment::get().getWorld()->getStore().get<ESM::GameSetting>()
                    .find("fRepairMult")->mValue.getFloat();

            float p = static_cast<float>(std::max(1, basePrice));
            float r = static_cast<float>(std::max(1, static_cast<int>(maxDurability / p)));

            int x = static_cast<int>((maxDurability - durability) / r);
            x = static_cast<int>(fRepairMult * x);
            x = std::max(1, x);

            int price = MWBase::Environment::get().getMechanicsManager()->getBarterOffer(mActor, x, true);

            std::string name = iter->getClass().getName(*iter)
                    + " - " + MyGUI::utility::toString(price)
                    + MWBase::Environment::get().getWorld()->getStore().get<ESM::GameSetting>()
                    .find("sgp")->mValue.getString();

            MyGUI::Button* button =
                mList->createWidget<MyGUI::Button>(price <= playerGold ? "SandTextButton" : "SandTextButtonDisabled", // can't use setEnabled since that removes tooltip
                    0,
                    currentY,
                    0,
                    lineHeight,
                    MyGUI::Align::Default
                );

            currentY += lineHeight;
            totalPrice += price;

            button->setUserString("Price", MyGUI::utility::toString(price));
            button->setUserData(MWWorld::Ptr(*iter));
            button->setCaptionWithReplacing(name);
            button->setSize(mList->getWidth(), lineHeight);
            button->eventMouseWheel += MyGUI::newDelegate(this, &MerchantRepair::onMouseWheel);
            button->setUserString("ToolTipType", "ItemPtr");
            button->eventMouseButtonClick += MyGUI::newDelegate(this, &MerchantRepair::onRepairButtonClick);
        }
    }

    const std::string repairAll = totalPrice > 0 ? "Repair All - " + MyGUI::utility::toString(totalPrice)
        + MWBase::Environment::get().getWorld()->getStore().get<ESM::GameSetting>().find("sgp")->mValue.getString()
        : "Repair All";
    mRepairAllButton->setCaption(repairAll);
    mRepairAllButton->setUserString("Price", MyGUI::utility::toString(totalPrice));
    mRepairAllButton->setEnabled(totalPrice > 0 && totalPrice <= playerGold);

    // Canvas size must be expressed with VScroll disabled, otherwise MyGUI would expand the scroll area when the scrollbar is hidden
    mList->setVisibleVScroll(false);
    mList->setCanvasSize (MyGUI::IntSize(mList->getWidth(), std::max(mList->getHeight(), currentY)));
    mList->setVisibleVScroll(true);

    mGoldLabel->setCaptionWithReplacing("#{sGold}: "
        + MyGUI::utility::toString(playerGold));
}

void MerchantRepair::onMouseWheel(MyGUI::Widget* _sender, int _rel)
{
    if (mList->getViewOffset().top + _rel*0.3f > 0)
        mList->setViewOffset(MyGUI::IntPoint(0, 0));
    else
        mList->setViewOffset(MyGUI::IntPoint(0, static_cast<int>(mList->getViewOffset().top + _rel*0.3f)));
}

void MerchantRepair::onOpen()
{
    center();
    // Reset scrollbars
    mList->setViewOffset(MyGUI::IntPoint(0, 0));
}

void MerchantRepair::onRepairButtonClick(MyGUI::Widget *sender)
{
    repair({ *sender->getUserData<MWWorld::Ptr>() }, MyGUI::utility::parseInt(sender->getUserString("Price")));
}

void MerchantRepair::onRepairAllButtonClick(MyGUI::Widget *sender)
{
    std::vector<MWWorld::Ptr> items;
    for (size_t i = 0; i < mList->getChildCount(); ++i)
    {
        if (const MWWorld::Ptr* item = mList->getChildAt(i)->getUserData<MWWorld::Ptr>(false))
            items.push_back(*item);
    }

    if (!items.empty())
        repair(items, MyGUI::utility::parseInt(sender->getUserString("Price")));
}

void MerchantRepair::repair(const std::vector<MWWorld::Ptr>& items, int price)
{
    MWWorld::Ptr player = MWMechanics::getPlayer();

    if (price > player.getClass().getContainerStore(player).count(MWWorld::ContainerStore::sGoldId))
        return;

    for (const MWWorld::Ptr& item : items)
    {
        /*
            Start of tes3mp change (minor)

            Send PlayerInventory packets that replace the original item with the repaired one,
            otherwise items that aren't equipped are damaged again after the next login
        */
        mwmp::LocalPlayer *localPlayer = mwmp::Main::get().getLocalPlayer();
        const int count = item.getRefData().getCount();
        const mwmp::Item removedItem = MechanicsHelper::getItem(item, count);

        item.getCellRef().setCharge(item.getClass().getItemMaxHealth(item));

        localPlayer->sendItemChange(MechanicsHelper::getItem(item, count), mwmp::InventoryChanges::ADD);
        localPlayer->sendItemChange(removedItem, mwmp::InventoryChanges::REMOVE);
        /*
            End of tes3mp change (minor)
        */

        player.getClass().getContainerStore(player).restack(item);
    }

    MWBase::Environment::get().getWindowManager()->playSound("Repair");

    player.getClass().getContainerStore(player).remove(MWWorld::ContainerStore::sGoldId, price, player);

    // add gold to NPC trading gold pool
    MWMechanics::CreatureStats& actorStats = mActor.getClass().getCreatureStats(mActor);

    /*
        Start of tes3mp change (major)

        Don't unilaterally change the merchant's gold pool on our client and instead let the server do it
    */
    //actorStats.setGoldPool(actorStats.getGoldPool() + price);

    mwmp::ObjectList* objectList = mwmp::Main::get().getNetworking()->getObjectList();
    objectList->reset();
    objectList->packetOrigin = mwmp::CLIENT_GAMEPLAY;
    objectList->addObjectMiscellaneous(mActor, actorStats.getGoldPool() + price, actorStats.getLastRestockTime().getHour(),
        actorStats.getLastRestockTime().getDay());
    objectList->sendObjectMiscellaneous();
    /*
        End of tes3mp change (major)
    */

    setPtr(mActor);
}

void MerchantRepair::onOkButtonClick(MyGUI::Widget *sender)
{
    MWBase::Environment::get().getWindowManager()->removeGuiMode(GM_MerchantRepair);
}

}
