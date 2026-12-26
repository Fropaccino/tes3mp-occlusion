#include "GUIDialogList.hpp"

#include <algorithm>
#include <sstream>

#include <MyGUI_Button.h>
#include <MyGUI_EditBox.h>
#include <MyGUI_ListBox.h>
#include <MyGUI_TextIterator.h>

#include <components/misc/stringops.hpp>
#include <components/openmw-mp/TimedLog.hpp>

#include "apps/openmw/mwbase/environment.hpp"
#include "apps/openmw/mwbase/windowmanager.hpp"
#include "apps/openmw/mwbase/world.hpp"
#include "apps/openmw/mwworld/esmstore.hpp"

#include "../GUIController.hpp"
#include "../Main.hpp"

namespace
{
    const size_t sRowsForSearch = 12;   // shorter lists fit without scrolling
    const size_t sPageRows = 10;
    const std::string sGameDataPrefix = "mt_list:";

    bool isColorCode(const std::string& text, size_t position)
    {
        if (text[position] != '#' || position + 7 > text.size())
            return false;
        return text.find_first_not_of("0123456789abcdefABCDEF", position + 1) >= position + 7;
    }

    std::string toSearchText(const std::string& caption)
    {
        std::string text;
        for (size_t i = 0; i < caption.size(); ++i)
        {
            if (isColorCode(caption, i))
                i += 6;
            else
                text += caption[i];
        }
        return Misc::StringUtils::lowerCase(text);
    }

    bool isMenuRow(const std::string& caption)
    {
        return caption == "Close" || caption.compare(0, 2, "< ") == 0;
    }
}

mwmp::GUIDialogList::GUIDialogList(int id, const std::string &message, const std::vector<std::string> &list)
    : WindowModal("tes3mp_dialog_list.layout")
    , mId(id)
{
    center();

    getWidget(mListBox, "ListBox");
    getWidget(mMessage, "Message");
    getWidget(mSearch, "Search");
    getWidget(mButton, "OkButton");

    for (size_t i = 0; i < list.size(); ++i)
        addServerRow(list[i], i);

    mHasSearch = mRows.size() >= sRowsForSearch;
    if (!mHasSearch)
    {
        MyGUI::Widget* searchRow;
        getWidget(searchRow, "SearchRow");
        searchRow->setVisible(false);
        MyGUI::IntCoord coord = mListBox->getCoord();
        coord.height += coord.top - searchRow->getTop();
        coord.top = searchRow->getTop();
        mListBox->setCoord(coord);
    }

    mButton->eventMouseButtonClick += MyGUI::newDelegate(this, &GUIDialogList::onOkClicked);
    mListBox->eventListSelectAccept += MyGUI::newDelegate(this, &GUIDialogList::onRowAccepted);
    mListBox->eventListMouseItemActivate += MyGUI::newDelegate(this, &GUIDialogList::onRowClicked);
    mSearch->eventEditTextChange += MyGUI::newDelegate(this, &GUIDialogList::onSearchChanged);
    mSearch->eventEditSelectAccept += MyGUI::newDelegate(this, &GUIDialogList::onSearchAccepted);
    mSearch->eventKeyButtonPressed += MyGUI::newDelegate(this, &GUIDialogList::onSearchKey);

    mMessage->setCaptionWithReplacing(message);
    showRows();
}

void mwmp::GUIDialogList::addServerRow(const std::string& caption, size_t index)
{
    if (caption.compare(0, sGameDataPrefix.size(), sGameDataPrefix) == 0)
        addGameData(caption.substr(sGameDataPrefix.size()));
    else
        mRows.push_back({ caption, toSearchText(caption), std::to_string(index), isMenuRow(caption) });
}

void mwmp::GUIDialogList::addRecord(const std::string& id, const std::string& name)
{
    // Records made while playing ($custom_...) and the server's own data (mt_...) aren't in the game's data
    if (name.empty() || id.empty() || id[0] == '$' || id.compare(0, 3, "mt_") == 0)
        return;
    mRows.push_back({ MyGUI::TextIterator::toTagsString(name + "   (" + id + ")"),
        Misc::StringUtils::lowerCase(name + " " + id), "@" + id, false });
}

template <class T>
void mwmp::GUIDialogList::addRecords()
{
    for (const T& record : MWBase::Environment::get().getWorld()->getStore().get<T>())
        addRecord(record.mId, record.mName);
}

void mwmp::GUIDialogList::addGameData(const std::string& kind)
{
    const size_t first = mRows.size();
    if (kind == "items")
    {
        addRecords<ESM::Weapon>();
        addRecords<ESM::Armor>();
        addRecords<ESM::Clothing>();
        addRecords<ESM::Book>();
        addRecords<ESM::Potion>();
        addRecords<ESM::Ingredient>();
        addRecords<ESM::Miscellaneous>();
        addRecords<ESM::Light>();
        addRecords<ESM::Apparatus>();
        addRecords<ESM::Lockpick>();
        addRecords<ESM::Probe>();
        addRecords<ESM::Repair>();
    }
    else if (kind == "spells")
        addRecords<ESM::Spell>();
    else if (kind == "creatures")
        addRecords<ESM::Creature>();
    else if (kind == "quests")
    {
        for (const ESM::Dialogue& dialogue : MWBase::Environment::get().getWorld()->getStore().get<ESM::Dialogue>())
        {
            if (dialogue.mType != ESM::Dialogue::Journal)
                continue;
            for (const ESM::DialInfo& info : dialogue.mInfo)
            {
                if (info.mQuestStatus == ESM::DialInfo::QS_Name)
                {
                    addRecord(dialogue.mId, info.mResponse);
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

void mwmp::GUIDialogList::showRows()
{
    std::vector<std::string> words;
    std::istringstream search(Misc::StringUtils::lowerCase(mSearch->getOnlyText().asUTF8()));
    for (std::string word; search >> word;)
        words.push_back(word);

    mListBox->removeAllItems();
    mShownRows.clear();
    size_t firstMatch = MyGUI::ITEM_NONE;
    for (size_t i = 0; i < mRows.size(); ++i)
    {
        const Row& row = mRows[i];
        const bool matches = std::all_of(words.begin(), words.end(),
            [&] (const std::string& word) { return row.mSearchText.find(word) != std::string::npos; });
        if (!matches && !row.mAlwaysShown)
            continue;
        if (firstMatch == MyGUI::ITEM_NONE && !row.mAlwaysShown)
            firstMatch = mShownRows.size();
        mShownRows.push_back(i);
        mListBox->addItem(row.mCaption);
    }

    // While searching, Enter picks the first match
    if (!words.empty() && firstMatch != MyGUI::ITEM_NONE)
        select(firstMatch);
}

void mwmp::GUIDialogList::select(size_t position)
{
    mListBox->setIndexSelected(position);
    // Keep a few rows above the selected one in view
    mListBox->beginToItemAt(position > sPageRows / 2 ? position - sPageRows / 2 : 0);
}

void mwmp::GUIDialogList::accept()
{
    const size_t selected = mListBox->getIndexSelected();
    const std::string answer = selected < mShownRows.size()
        ? mRows[mShownRows[selected]].mAnswer : MyGUI::utility::toString(MyGUI::ITEM_NONE);

    setVisible(false);
    MWBase::Environment::get().getWindowManager()->popGuiMode();
    Main::get().getGUIController()->sendGuiAnswer(mId, answer);
}

void mwmp::GUIDialogList::onOpen()
{
    WindowModal::onOpen();
    MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(getDefaultKeyFocus());
}

MyGUI::Widget* mwmp::GUIDialogList::getDefaultKeyFocus()
{
    if (mHasSearch)
        return mSearch;
    return mListBox;
}

void mwmp::GUIDialogList::onOkClicked(MyGUI::Widget* /*sender*/)
{
    accept();
}

void mwmp::GUIDialogList::onRowAccepted(MyGUI::ListBox* /*sender*/, size_t position)
{
    if (position != MyGUI::ITEM_NONE)
        accept();
}

void mwmp::GUIDialogList::onRowClicked(MyGUI::ListBox* /*sender*/, size_t /*position*/)
{
    // Typing keeps going to the search after a click on a row
    MWBase::Environment::get().getWindowManager()->setKeyFocusWidget(getDefaultKeyFocus());
}

void mwmp::GUIDialogList::onSearchChanged(MyGUI::EditBox* /*sender*/)
{
    showRows();
}

void mwmp::GUIDialogList::onSearchAccepted(MyGUI::EditBox* /*sender*/)
{
    if (mListBox->getIndexSelected() != MyGUI::ITEM_NONE)
        accept();
}

void mwmp::GUIDialogList::onSearchKey(MyGUI::Widget* /*sender*/, MyGUI::KeyCode key, MyGUI::Char /*character*/)
{
    const int count = static_cast<int>(mShownRows.size());
    if (count == 0)
        return;

    const size_t selected = mListBox->getIndexSelected();
    int position = selected == MyGUI::ITEM_NONE ? -1 : static_cast<int>(selected);
    if (key == MyGUI::KeyCode::ArrowDown)
        position += 1;
    else if (key == MyGUI::KeyCode::ArrowUp)
        position -= 1;
    else if (key == MyGUI::KeyCode::PageDown)
        position += static_cast<int>(sPageRows);
    else if (key == MyGUI::KeyCode::PageUp)
        position -= static_cast<int>(sPageRows);
    else
        return;
    select(static_cast<size_t>(std::min(count - 1, std::max(0, position))));
}
