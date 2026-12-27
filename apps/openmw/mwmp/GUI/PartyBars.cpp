#include "PartyBars.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

#include <MyGUI_Gui.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_ProgressBar.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_TextBox.h>
#include <MyGUI_TextIterator.h>

#include <components/esm/loadgmst.hpp>
#include <components/esm/loadmgef.hpp>
#include <components/esm/loadmisc.hpp>
#include <components/settings/settings.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/windowmanager.hpp"
#include "../../mwbase/world.hpp"

#include "../../mwworld/esmstore.hpp"

namespace
{
    const std::string sPartyRecord = "mt_party";
    const std::string sEffectsRecord = "mt_partyfx";

    const float sCheckInterval = 0.1f;
    const float sBarSpeed = 8.f;
    const int sBarRange = 1000;

    const int sWidth = 320;         // room for long names, which end above the right end of the bars
    const int sBarWidth = 140;
    const int sMargin = 12;         // from the edges of the screen
    const int sNameHeight = 18;
    const int sRowGap = 8;
    const char* const sBarSkins[] = { "MW_EnergyBar_Red", "MW_EnergyBar_Blue", "MW_EnergyBar_Green" };
    const int sBarHeights[] = { 12, 10, 10 };

    const int sIconSize = 16;           // two rows are as high as the bars
    const int sIconsPerRow = 10;
    const size_t sMaxIcons = 2 * sIconsPerRow;
    const int sIconGap = 6;             // between the icons and the bars

    std::string readRecord(const std::string& id)
    {
        const ESM::Miscellaneous* record = MWBase::Environment::get().getWorld()->getStore()
            .get<ESM::Miscellaneous>().search(id);
        return record ? record->mName : std::string();
    }
}

mwmp::PartyBars::PartyBars()
    : mEnabled(Settings::Manager::getBool("enabled", "Party Bars"))
{
}

mwmp::PartyBars::~PartyBars()
{
    for (Row& row : mRows)
        MyGUI::Gui::getInstance().destroyWidget(row.mRoot);
}

void mwmp::PartyBars::createRow()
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
    mRows.push_back(row);
}

void mwmp::PartyBars::hideFrom(size_t firstRow)
{
    for (size_t i = firstRow; i < mRows.size(); ++i)
    {
        if (mRows[i].mRoot->getVisible())
            mRows[i].mRoot->setVisible(false);
    }
}

void mwmp::PartyBars::readParty()
{
    const std::string text = readRecord(sPartyRecord);
    if (text == mText)
        return;
    mText = text;

    std::vector<Member> members;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line))
    {
        int percent[sStatCount];
        int nameStart = 0;
        if (std::sscanf(line.c_str(), "%d,%d,%d,%n", &percent[0], &percent[1], &percent[2], &nameStart) != sStatCount
            || nameStart <= 0 || static_cast<size_t>(nameStart) >= line.size())
            continue;

        Member member;
        member.mName = line.substr(nameStart);
        for (int i = 0; i < sStatCount; ++i)
            member.mTarget[i] = std::min(100, std::max(0, percent[i])) / 100.f;

        // Bars of someone who just joined start at the right place, the others move there
        const auto known = std::find_if(mMembers.begin(), mMembers.end(),
            [&] (const Member& other) { return other.mName == member.mName; });
        member.mShown = known != mMembers.end() ? known->mShown : member.mTarget;
        members.push_back(member);
    }
    mMembers.swap(members);
}

void mwmp::PartyBars::readEffects()
{
    const std::string text = readRecord(sEffectsRecord);
    if (text == mEffectsText)
        return;
    mEffectsText = text;
    mEffects.clear();

    const auto& magicEffects = MWBase::Environment::get().getWorld()->getStore().get<ESM::MagicEffect>();
    const auto isHarmful = [&] (const Effect& effect)
    {
        return (magicEffects.find(effect.mId)->mData.mFlags & ESM::MagicEffect::Harmful) != 0;
    };

    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line))
    {
        const size_t comma = line.find(',');
        if (comma == std::string::npos)
            continue;

        std::vector<Effect>& effects = mEffects[line.substr(comma + 1)];
        std::istringstream entries(line.substr(0, comma));
        std::string entry;
        while (entries >> entry)
        {
            Effect effect;
            if (std::sscanf(entry.c_str(), "%d:%f", &effect.mId, &effect.mTimeLeft) == 2
                && magicEffects.search(effect.mId) != nullptr)
                effects.push_back(effect);
        }
        std::stable_partition(effects.begin(), effects.end(), isHarmful);
    }
}

void mwmp::PartyBars::showEffects(Row& row, const std::string& name)
{
    size_t shown = 0;
    const auto known = mEffects.find(name);
    if (known != mEffects.end())
    {
        const MWWorld::ESMStore& store = MWBase::Environment::get().getWorld()->getStore();
        // The player's own effect icons fade out over the same time
        static const float fadeTime = store.get<ESM::GameSetting>().find("fMagicStartIconBlink")->mValue.getFloat();

        for (const Effect& effect : known->second)
        {
            if (effect.mTimeLeft <= 0.f)
                continue;
            if (shown == sMaxIcons)
                break;

            if (shown == row.mIcons.size())
            {
                const int column = static_cast<int>(shown) % sIconsPerRow;
                const int line = static_cast<int>(shown) / sIconsPerRow;
                MyGUI::ImageBox* icon = row.mRoot->createWidget<MyGUI::ImageBox>("ImageBox",
                    MyGUI::IntCoord(sWidth - sBarWidth - sIconGap - (column + 1) * sIconSize,
                        sNameHeight + line * sIconSize, sIconSize, sIconSize), MyGUI::Align::Default);
                icon->setNeedMouseFocus(false);
                row.mIcons.push_back(icon);
                row.mIconEffects.push_back(-1);
            }

            MyGUI::ImageBox* icon = row.mIcons[shown];
            if (row.mIconEffects[shown] != effect.mId)
            {
                row.mIconEffects[shown] = effect.mId;
                icon->setImageTexture(MWBase::Environment::get().getWindowManager()->correctIconPath(
                    store.get<ESM::MagicEffect>().find(effect.mId)->mIcon));
            }
            icon->setAlpha(fadeTime > 0.f ? std::min(1.f, effect.mTimeLeft / fadeTime) : 1.f);
            icon->setVisible(true);
            ++shown;
        }
    }
    for (size_t i = shown; i < row.mIcons.size(); ++i)
        row.mIcons[i]->setVisible(false);
}

void mwmp::PartyBars::update(float dt)
{
    mBottom = 0;
    if (!mEnabled)
        return;

    mTimeToCheck -= dt;
    if (mTimeToCheck <= 0.f)
    {
        mTimeToCheck = sCheckInterval;
        readParty();
        readEffects();
    }
    for (auto& effectsOfMember : mEffects)
    {
        for (Effect& effect : effectsOfMember.second)
            effect.mTimeLeft -= dt;
    }

    if (!MWBase::Environment::get().getWindowManager()->isHudEnabled())
    {
        hideFrom(0);
        return;
    }

    const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();
    int top = sMargin;
    size_t shown = 0;
    for (Member& member : mMembers)
    {
        if (shown == mRows.size())
            createRow();
        Row& row = mRows[shown];

        // Stay clear of the map and the effect icons in the bottom right corner
        if (top + row.mRoot->getHeight() > screen.height * 3 / 4)
            break;

        const std::string caption = MyGUI::TextIterator::toTagsString(member.mName);
        if (row.mName->getCaption() != MyGUI::UString(caption))
            row.mName->setCaption(caption);
        row.mName->setTextColour(member.mTarget[0] > 0.f
            ? MyGUI::Colour(1.f, 0.97f, 0.88f) : MyGUI::Colour(0.88f, 0.34f, 0.25f)); // red when down

        for (int i = 0; i < sStatCount; ++i)
        {
            float& value = member.mShown[i];
            value += (member.mTarget[i] - value) * std::min(1.f, sBarSpeed * dt);
            if (std::abs(member.mTarget[i] - value) < 0.002f)
                value = member.mTarget[i];
            const size_t position = static_cast<size_t>(std::lround(value * sBarRange));
            if (row.mBars[i]->getProgressPosition() != position)
                row.mBars[i]->setProgressPosition(position);
        }

        showEffects(row, member.mName);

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
