#include "MenuContents.hpp"

#include <algorithm>
#include <sstream>

#include <MyGUI_TextIterator.h>
#include <MyGUI_Types.h>

#include <components/misc/stringops.hpp>
#include <components/openmw-mp/TimedLog.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/world.hpp"

#include "../../mwworld/esmstore.hpp"

namespace
{
    const std::string sMenuHeader = "mt_menu";
    const std::string sGameDataPrefix = "mt_list:";
    const std::string sItemIconPrefix = "item:";
    const std::string sSpellIconPrefix = "spell:";
    const std::string sActionIconFolder = "mt/menu/";
    const std::string sQuestIcon = "m\\tx_book_02.dds";

    bool isColorCode(const std::string& text, size_t position)
    {
        if (text[position] != '#' || position + 7 > text.size())
            return false;
        return text.find_first_not_of("0123456789abcdefABCDEF", position + 1) >= position + 7;
    }

    std::vector<std::string> split(const std::string& text, char separator)
    {
        std::vector<std::string> parts;
        size_t start = 0;
        for (size_t end; (end = text.find(separator, start)) != std::string::npos; start = end + 1)
            parts.push_back(text.substr(start, end - start));
        parts.push_back(text.substr(start));
        return parts;
    }

    int toPercent(const std::string& text)
    {
        if (text.empty())
            return -1;
        return std::min(100, std::max(0, MyGUI::utility::parseInt(text)));
    }

    void addLine(std::string& text, const std::string& line)
    {
        if (!text.empty())
            text += '\n';
        text += line;
    }

    bool startsWith(const std::string& text, const std::string& start)
    {
        return text.compare(0, start.size(), start) == 0;
    }

    const MWWorld::ESMStore& getStore()
    {
        return MWBase::Environment::get().getWorld()->getStore();
    }

    template <class T>
    bool findItemIcon(const std::string& id, std::string& icon)
    {
        const T* record = getStore().get<T>().search(id);
        if (record)
            icon = record->mIcon;
        return record != nullptr;
    }

    std::string getItemIcon(const std::string& id)
    {
        std::string icon;
        findItemIcon<ESM::Weapon>(id, icon) || findItemIcon<ESM::Armor>(id, icon) || findItemIcon<ESM::Clothing>(id, icon)
            || findItemIcon<ESM::Book>(id, icon) || findItemIcon<ESM::Potion>(id, icon) || findItemIcon<ESM::Ingredient>(id, icon)
            || findItemIcon<ESM::Miscellaneous>(id, icon) || findItemIcon<ESM::Light>(id, icon)
            || findItemIcon<ESM::Apparatus>(id, icon) || findItemIcon<ESM::Lockpick>(id, icon)
            || findItemIcon<ESM::Probe>(id, icon) || findItemIcon<ESM::Repair>(id, icon);
        return icon;
    }

    std::string getSpellIcon(const ESM::Spell& spell)
    {
        if (spell.mEffects.mList.empty())
            return "";
        const ESM::MagicEffect* effect = getStore().get<ESM::MagicEffect>().search(spell.mEffects.mList.front().mEffectID);
        if (!effect)
            return "";
        // The bigger version of the icon, as in the quick keys menu
        std::string icon = effect->mIcon;
        return icon.insert(icon.find_last_of("\\/") + 1, "b_");
    }

    /// An icon from the server is a file, or "item:<id>" or "spell:<id>" for the icon of that item or spell
    std::string readIcon(const std::string& text)
    {
        if (startsWith(text, sItemIconPrefix))
            return getItemIcon(text.substr(sItemIconPrefix.size()));
        if (startsWith(text, sSpellIconPrefix))
        {
            const ESM::Spell* spell = getStore().get<ESM::Spell>().search(text.substr(sSpellIconPrefix.size()));
            return spell ? getSpellIcon(*spell) : "";
        }
        return text;
    }
}

mwmp::MenuContents::MenuContents(const std::string& label, const std::string& data)
{
    const bool isMenu = label == sMenuHeader || startsWith(label, sMenuHeader + "\n");
    if (isMenu)
        readHeader(label);
    else
    {
        const size_t titleEnd = label.find('\n');
        mTitle = label.substr(0, titleEnd);
        if (titleEnd != std::string::npos)
            mText = label.substr(titleEnd + 1);
    }

    const std::vector<std::string> lines = split(data, '\n');
    for (size_t i = 0; i < lines.size(); ++i)
    {
        const std::string answer = std::to_string(i);
        if (startsWith(lines[i], sGameDataPrefix))
            addGameData(lines[i].substr(sGameDataPrefix.size()));
        else if (isMenu)
            readRow(lines[i], answer);
        else
            readPlainRow(lines[i], answer);
    }

    // There always has to be a way out
    if (mButtons.empty())
        mButtons.push_back({ "Close", MyGUI::utility::toString(MyGUI::ITEM_NONE) });
}

void mwmp::MenuContents::readHeader(const std::string& label)
{
    for (const std::string& line : split(label, '\n'))
    {
        const size_t separator = line.find('=');
        if (separator == std::string::npos)
            continue;
        const std::string key = line.substr(0, separator);
        const std::string value = line.substr(separator + 1);
        if (key == "title")
            mTitle = value;
        else if (key == "icon")
            mIcon = readIcon(value);
        else if (key == "text")
            addLine(mText, value);
        else if (key == "note")
            addLine(mNote, value);
        else if (key == "progress")
            mProgress = toPercent(value);
        else if (key == "progresstext")
            mProgressText = value;
    }
}

void mwmp::MenuContents::readRow(const std::string& line, const std::string& answer)
{
    std::vector<std::string> fields = split(line, '\t');
    fields.resize(7);
    const std::string& kind = fields[0];
    if (kind == "s")
        mSections.push_back({ readIcon(fields[1]), fields[2], fields[4] });
    else if (kind == "b")
        mButtons.push_back({ fields[2], answer });
    else
    {
        Row row;
        row.mCanPick = kind != "i" && kind != "n";
        row.mIsDim = kind == "d" || kind == "n";
        row.mIcon = readIcon(fields[1]);
        row.mName = fields[2];
        row.mDescription = fields[3];
        row.mRight = fields[4];
        row.mProgress = toPercent(fields[5]);
        row.mAnswer = answer;
        if (!fields[6].empty())
        {
            for (const std::string& action : split(fields[6], '|'))
            {
                std::vector<std::string> parts = split(action, ',');
                parts.resize(3);
                row.mActions.push_back({ sActionIconFolder + parts[0] + ".png", answer + ":" + parts[1], parts[2] });
            }
        }
        addRow(row);
    }
}

void mwmp::MenuContents::readPlainRow(const std::string& line, const std::string& answer)
{
    if (line == "Close" || startsWith(line, "< "))
    {
        mButtons.push_back({ line, answer });
        return;
    }
    Row row;
    row.mName = line;
    row.mAnswer = answer;
    addRow(row);
}

void mwmp::MenuContents::addRow(Row row)
{
    row.mSection = static_cast<int>(mSections.size()) - 1;
    row.mSearchText = toSearchText(row.mName + " " + row.mDescription);
    mRows.push_back(std::move(row));
}

void mwmp::MenuContents::addRecord(const std::string& id, const std::string& name, const std::string& icon)
{
    // Records made while playing ($custom_...) and the server's own data (mt_...) aren't in the game's data
    if (name.empty() || id.empty() || id[0] == '$' || startsWith(id, "mt_"))
        return;
    Row row;
    row.mIcon = icon;
    row.mName = MyGUI::TextIterator::toTagsString(name).asUTF8();
    row.mDescription = MyGUI::TextIterator::toTagsString(id).asUTF8();
    row.mAnswer = "@" + id;
    row.mSection = static_cast<int>(mSections.size()) - 1;
    row.mSearchText = Misc::StringUtils::lowerCase(name + " " + id);
    mRows.push_back(std::move(row));
}

template <class T>
void mwmp::MenuContents::addItems()
{
    for (const T& record : getStore().get<T>())
        addRecord(record.mId, record.mName, record.mIcon);
}

void mwmp::MenuContents::addGameData(const std::string& kind)
{
    const size_t first = mRows.size();
    if (kind == "items")
    {
        addItems<ESM::Weapon>();
        addItems<ESM::Armor>();
        addItems<ESM::Clothing>();
        addItems<ESM::Book>();
        addItems<ESM::Potion>();
        addItems<ESM::Ingredient>();
        addItems<ESM::Miscellaneous>();
        addItems<ESM::Light>();
        addItems<ESM::Apparatus>();
        addItems<ESM::Lockpick>();
        addItems<ESM::Probe>();
        addItems<ESM::Repair>();
    }
    else if (kind == "spells")
    {
        for (const ESM::Spell& spell : getStore().get<ESM::Spell>())
            addRecord(spell.mId, spell.mName, getSpellIcon(spell));
    }
    else if (kind == "creatures")
    {
        for (const ESM::Creature& creature : getStore().get<ESM::Creature>())
            addRecord(creature.mId, creature.mName, "");
    }
    else if (kind == "quests")
    {
        for (const ESM::Dialogue& dialogue : getStore().get<ESM::Dialogue>())
        {
            if (dialogue.mType != ESM::Dialogue::Journal)
                continue;
            for (const ESM::DialInfo& info : dialogue.mInfo)
            {
                if (info.mQuestStatus == ESM::DialInfo::QS_Name)
                {
                    addRecord(dialogue.mId, info.mResponse, sQuestIcon);
                    break;
                }
            }
        }
    }
    else
        LOG_MESSAGE_SIMPLE(TimedLog::LOG_WARN, "The server asked for an unknown kind of list: %s", kind.c_str());

    std::sort(mRows.begin() + first, mRows.end(),
        [] (const Row& left, const Row& right) { return left.mSearchText < right.mSearchText; });
}

std::string mwmp::MenuContents::toSearchText(const std::string& text)
{
    std::string result;
    for (size_t i = 0; i < text.size(); ++i)
    {
        if (isColorCode(text, i))
            i += 6;
        else
            result += text[i];
    }
    return Misc::StringUtils::lowerCase(result);
}
