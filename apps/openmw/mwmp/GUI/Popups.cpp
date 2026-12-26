#include "Popups.hpp"

#include <algorithm>
#include <sstream>

#include <MyGUI_Gui.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_TextBox.h>
#include <MyGUI_TextIterator.h>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/windowmanager.hpp"

namespace
{
    const float sSlideTime = 0.3f;
    const float sShowTime = 6.f;
    const float sShortShowTime = 3.f;   // when more are waiting

    const int sMinWidth = 300;
    const int sMaxWidth = 560;
    const int sPadding = 14;
    const int sIconSize = 48;
    const int sLineHeight = 18;
    const int sTop = 24;                // from the top of the screen

    const MyGUI::Colour sHeaderColour(0.79f, 0.65f, 0.38f);
    const MyGUI::Colour sTitleColour(0.95f, 0.84f, 0.54f);
    const MyGUI::Colour sTextColour(0.87f, 0.82f, 0.72f);

    MyGUI::TextBox* createText(MyGUI::Widget* parent, const MyGUI::Colour& colour)
    {
        MyGUI::TextBox* text = parent->createWidget<MyGUI::TextBox>("SandText", MyGUI::IntCoord(), MyGUI::Align::Default);
        text->setNeedMouseFocus(false);
        text->setTextAlign(MyGUI::Align::Left | MyGUI::Align::Top);
        text->setTextColour(colour);
        return text;
    }

    /// Breaks lines that are wider than the popup
    std::string wrap(MyGUI::TextBox* widget, const std::string& text, int width)
    {
        std::string result;
        std::istringstream lines(text);
        for (std::string line; std::getline(lines, line);)
        {
            std::string current;
            std::istringstream words(line);
            for (std::string word; words >> word;)
            {
                const std::string longer = current.empty() ? word : current + " " + word;
                widget->setCaption(longer);
                if (!current.empty() && widget->getTextSize().width > width)
                {
                    result += current + "\n";
                    current = word;
                }
                else
                    current = longer;
            }
            result += current + "\n";
        }
        if (!result.empty())
            result.pop_back();
        return result;
    }
}

mwmp::Popups::~Popups()
{
    if (mRoot)
        MyGUI::Gui::getInstance().destroyWidget(mRoot);
}

void mwmp::Popups::add(const std::string& message)
{
    Popup popup;
    std::istringstream lines(message);
    std::getline(lines, popup.mIcon);
    std::getline(lines, popup.mSound);
    std::getline(lines, popup.mHeader);
    std::getline(lines, popup.mTitle);
    std::getline(lines, popup.mText, '\0');
    if (!popup.mTitle.empty())
        mWaiting.push_back(popup);
}

void mwmp::Popups::createWidgets()
{
    // Above every window, including the conversation window
    mRoot = MyGUI::Gui::getInstance().createWidget<MyGUI::Widget>("HUD_Box_NoTransp",
        MyGUI::IntCoord(), MyGUI::Align::Default, "Notification");
    mRoot->setNeedMouseFocus(false);
    mRoot->setVisible(false);

    mIcon = mRoot->createWidget<MyGUI::ImageBox>("ImageBox",
        MyGUI::IntCoord(sPadding, sPadding, sIconSize, sIconSize), MyGUI::Align::Default);
    mIcon->setNeedMouseFocus(false);
    mHeader = createText(mRoot, sHeaderColour);
    mTitle = createText(mRoot, sTitleColour);
    mText = createText(mRoot, sTextColour);
}

void mwmp::Popups::show(const Popup& popup)
{
    if (!mRoot)
        createWidgets();

    MWBase::WindowManager* windowManager = MWBase::Environment::get().getWindowManager();
    mIcon->setVisible(!popup.mIcon.empty());
    if (!popup.mIcon.empty())
        mIcon->setImageTexture(windowManager->correctIconPath(popup.mIcon));

    const int left = popup.mIcon.empty() ? sPadding : 2 * sPadding + sIconSize;
    const int screenWidth = MyGUI::RenderManager::getInstance().getViewSize().width;
    const int maxTextWidth = std::min(sMaxWidth, screenWidth - 40) - left - sPadding;

    int top = sPadding - 2;
    int textWidth = 0;
    const auto place = [&] (MyGUI::TextBox* widget, const std::string& text)
    {
        widget->setCaption(wrap(widget, MyGUI::TextIterator::toTagsString(text), maxTextWidth));
        const MyGUI::IntSize size = widget->getTextSize();
        const int height = std::max(sLineHeight, size.height);
        widget->setCoord(left, top, maxTextWidth, height);
        textWidth = std::max(textWidth, size.width);
        top += height;
    };
    place(mHeader, popup.mHeader);
    place(mTitle, popup.mTitle);
    place(mText, popup.mText);

    mRoot->setSize(std::max(sMinWidth, left + textWidth + sPadding), std::max(top, sPadding + sIconSize) + sPadding);
    if (!popup.mSound.empty())
        windowManager->playSound(popup.mSound);
}

void mwmp::Popups::update(float dt)
{
    if (!mShowing)
    {
        if (mWaiting.empty())
            return;
        const Popup popup = mWaiting.front();
        mWaiting.pop_front();
        show(popup);
        mShowing = true;
        mTimeShown = 0.f;
    }

    mTimeShown += dt;
    const float timeLeft = (mWaiting.empty() ? sShowTime : sShortShowTime) - mTimeShown;
    if (timeLeft <= 0.f)
    {
        mRoot->setVisible(false);
        mShowing = false;
        return;
    }

    // Slide in from the top and back out
    const float shown = std::min(1.f, std::min(mTimeShown, timeLeft) / sSlideTime);
    const int screenWidth = MyGUI::RenderManager::getInstance().getViewSize().width;
    mRoot->setPosition((screenWidth - mRoot->getWidth()) / 2,
        static_cast<int>(-mRoot->getHeight() + (mRoot->getHeight() + sTop) * shown));
    mRoot->setAlpha(shown);
    mRoot->setVisible(true);
}
