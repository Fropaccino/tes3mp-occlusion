#include "FollowerBars.hpp"

#include <algorithm>
#include <cmath>
#include <set>

#include <MyGUI_Gui.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_ProgressBar.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_TextBox.h>
#include <MyGUI_TextIterator.h>

#include <components/esm/loadmgef.hpp>
#include <components/esm/loadspel.hpp>
#include <components/settings/settings.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/mechanicsmanager.hpp"
#include "../../mwbase/windowmanager.hpp"
#include "../../mwbase/world.hpp"

#include "../../mwmechanics/creaturestats.hpp"

#include "../../mwworld/class.hpp"
#include "../../mwworld/esmstore.hpp"
#include "../../mwworld/inventorystore.hpp"

#include "../PlayerList.hpp"

namespace
{
    const float sCheckInterval = 0.1f;
    const float sBarSpeed = 8.f;
    const int sBarRange = 1000;

    const int sWidth = 320;         // room for long names, which end above the right end of the bars
    const int sBarWidth = 105;
    const int sMargin = 12;         // from the edges of the screen
    const int sNameHeight = 18;
    const int sRowGap = 5;
    const char* const sBarSkins[] = { "MW_EnergyBar_Red", "MW_EnergyBar_Blue", "MW_EnergyBar_Green" };
    const int sBarHeights[] = { 10, 8, 8 };
    const int sIconSize = 24;
    const int sIconGap = 4;

    std::string getEffectIcon(int effectId)
    {
        const ESM::MagicEffect* effect = MWBase::Environment::get().getWorld()->getStore()
            .get<ESM::MagicEffect>().search(effectId);
        return effect ? effect->mIcon : std::string();
    }

    // The weapon or spell in their hands, or nothing if they aren't fighting
    std::string getCombatIcon(const MWWorld::Ptr& ptr, const MWMechanics::CreatureStats& stats)
    {
        const std::string fist = "k\\stealth_handtohand.dds";
        if (stats.getDrawState() == MWMechanics::DrawState_Weapon)
        {
            if (!ptr.getClass().hasInventoryStore(ptr))
                return fist;
            const MWWorld::InventoryStore& store = ptr.getClass().getInventoryStore(ptr);
            const MWWorld::ConstContainerStoreIterator weapon
                = store.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
            return weapon != store.end() ? weapon->getClass().getInventoryIcon(*weapon) : fist;
        }
        if (stats.getDrawState() == MWMechanics::DrawState_Spell)
        {
            const ESM::Spell* spell = MWBase::Environment::get().getWorld()->getStore().get<ESM::Spell>()
                .search(stats.getSpells().getSelectedSpell());
            if (spell && !spell->mEffects.mList.empty())
                return getEffectIcon(spell->mEffects.mList.front().mEffectID);
        }
        return std::string();
    }

    // What the player should do something about: a disease, or else damage that doesn't go away by itself
    std::string getAilmentIcon(const MWMechanics::CreatureStats& stats)
    {
        if (stats.getSpells().hasBlightDisease())
            return getEffectIcon(ESM::MagicEffect::CureBlightDisease);
        if (stats.getSpells().hasCommonDisease())
            return getEffectIcon(ESM::MagicEffect::CureCommonDisease);
        for (int i = 0; i < ESM::Attribute::Length; ++i)
        {
            if (stats.getAttribute(i).getDamage() >= 1.f)
                return getEffectIcon(ESM::MagicEffect::DamageAttribute);
        }
        return std::string();
    }
}

mwmp::FollowerBars::FollowerBars()
    : mEnabled(Settings::Manager::getBool("enabled", "Follower Bars"))
{
}

mwmp::FollowerBars::~FollowerBars()
{
    for (Row& row : mRows)
        MyGUI::Gui::getInstance().destroyWidget(row.mRoot);
}

void mwmp::FollowerBars::createRow()
{
    int height = sNameHeight;
    for (int barHeight : sBarHeights)
        height += barHeight;

    Row row;
    row.mRoot = MyGUI::Gui::getInstance().createWidget<MyGUI::Widget>("",
        MyGUI::IntCoord(0, 0, sWidth, height), MyGUI::Align::Default, "HUD");
    row.mRoot->setNeedMouseFocus(false);
    row.mRoot->setVisible(false);

    row.mName = row.mRoot->createWidget<MyGUI::TextBox>("SandText",
        MyGUI::IntCoord(0, 0, sWidth, sNameHeight), MyGUI::Align::Default);
    row.mName->setNeedMouseFocus(false);
    row.mName->setTextAlign(MyGUI::Align::Right | MyGUI::Align::VCenter);
    row.mName->setTextShadow(true);
    row.mName->setTextShadowColour(MyGUI::Colour::Black);
    row.mName->setTextColour(MyGUI::Colour(0.79f, 0.65f, 0.38f)); // not as bright as the names of players

    int top = sNameHeight;
    for (int i = 0; i < sStatCount; ++i)
    {
        MyGUI::ProgressBar* bar = row.mRoot->createWidget<MyGUI::ProgressBar>(sBarSkins[i],
            MyGUI::IntCoord(sWidth - sBarWidth, top, sBarWidth, sBarHeights[i]), MyGUI::Align::Default);
        bar->setNeedMouseFocus(false);
        bar->setProgressRange(sBarRange);
        row.mBars[i] = bar;
        top += sBarHeights[i];
    }
    for (MyGUI::ImageBox*& icon : row.mIcons)
    {
        icon = row.mRoot->createWidget<MyGUI::ImageBox>("ImageBox",
            MyGUI::IntCoord(0, sNameHeight + 1, sIconSize, sIconSize), MyGUI::Align::Default);
        icon->setNeedMouseFocus(false);
        icon->setVisible(false);
    }
    mRows.push_back(row);
}

void mwmp::FollowerBars::hideFrom(size_t firstRow)
{
    for (size_t i = firstRow; i < mRows.size(); ++i)
    {
        if (mRows[i].mRoot->getVisible())
            mRows[i].mRoot->setVisible(false);
    }
}

void mwmp::FollowerBars::readFollowers()
{
    const MWWorld::Ptr player = MWBase::Environment::get().getWorld()->getPlayerPtr();
    std::set<MWWorld::Ptr> ptrs;
    MWBase::Environment::get().getMechanicsManager()->getActorsFollowing(player, ptrs);

    std::vector<Follower> followers;
    std::vector<Follower> newcomers;
    for (const MWWorld::Ptr& ptr : ptrs)
    {
        if (ptr == player || PlayerList::isDedicatedPlayer(ptr) || !ptr.getRefData().getCount()
            || !ptr.getRefData().isEnabled())
            continue;

        MWMechanics::CreatureStats& stats = ptr.getClass().getCreatureStats(ptr);
        if (stats.getAiSequence().isInCombat(player))
            continue;

        Follower follower;
        follower.mActorId = stats.getActorId();
        follower.mName = ptr.getClass().getName(ptr);
        for (int i = 0; i < sStatCount; ++i)
        {
            const MWMechanics::DynamicStat<float>& stat = stats.getDynamic(i);
            const float maximum = stat.getModified();
            follower.mTarget[i] = maximum > 0.f ? std::min(1.f, std::max(0.f, stat.getCurrent() / maximum)) : 0.f;
        }
        follower.mIcons = {{ getCombatIcon(ptr, stats), getAilmentIcon(stats) }};
        follower.mShown = follower.mTarget;
        newcomers.push_back(follower);
    }

    // Everyone keeps their place, with newcomers at the end
    for (const Follower& known : mFollowers)
    {
        const auto found = std::find_if(newcomers.begin(), newcomers.end(),
            [&] (const Follower& other) { return other.mActorId == known.mActorId; });
        if (found == newcomers.end())
            continue;
        found->mShown = known.mShown;
        followers.push_back(*found);
        newcomers.erase(found);
    }
    followers.insert(followers.end(), newcomers.begin(), newcomers.end());
    mFollowers.swap(followers);
}

void mwmp::FollowerBars::update(float dt, int top)
{
    mBottom = top;
    if (!mEnabled)
        return;

    mTimeToCheck -= dt;
    if (mTimeToCheck <= 0.f)
    {
        mTimeToCheck = sCheckInterval;
        readFollowers();
    }

    MWBase::WindowManager* windowManager = MWBase::Environment::get().getWindowManager();
    if (!windowManager->isHudEnabled())
    {
        hideFrom(0);
        return;
    }

    const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();
    if (top <= 0)
        top = sMargin;
    size_t shown = 0;
    for (Follower& follower : mFollowers)
    {
        if (shown == mRows.size())
            createRow();
        Row& row = mRows[shown];

        // Stay clear of the map and the effect icons in the bottom right corner
        if (top + row.mRoot->getHeight() > screen.height * 3 / 4)
            break;

        const std::string caption = MyGUI::TextIterator::toTagsString(follower.mName);
        if (row.mName->getCaption() != MyGUI::UString(caption))
            row.mName->setCaption(caption);

        for (int i = 0; i < sStatCount; ++i)
        {
            float& value = follower.mShown[i];
            value += (follower.mTarget[i] - value) * std::min(1.f, sBarSpeed * dt);
            if (std::abs(follower.mTarget[i] - value) < 0.002f)
                value = follower.mTarget[i];
            const size_t position = static_cast<size_t>(std::lround(value * sBarRange));
            if (row.mBars[i]->getProgressPosition() != position)
                row.mBars[i]->setProgressPosition(position);
        }

        int right = sWidth - sBarWidth;
        for (int i = 0; i < sIconCount; ++i)
        {
            MyGUI::ImageBox* icon = row.mIcons[i];
            const std::string& name = follower.mIcons[i];
            icon->setVisible(!name.empty());
            if (name.empty())
                continue;
            if (row.mIconNames[i] != name)
            {
                row.mIconNames[i] = name;
                icon->setImageTexture(windowManager->correctIconPath(name));
            }
            right -= sIconGap + sIconSize;
            icon->setPosition(right, icon->getTop());
        }

        row.mRoot->setPosition(screen.width - sWidth - sMargin, top);
        if (!row.mRoot->getVisible())
            row.mRoot->setVisible(true);
        top += row.mRoot->getHeight() + sRowGap;
        ++shown;
    }
    if (shown > 0)
        mBottom = top;
    hideFrom(shown);
}
