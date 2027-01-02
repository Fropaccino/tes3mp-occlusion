#include "EmoteWheel.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <sstream>

#include <MyGUI_Gui.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_RenderManager.h>
#include <MyGUI_TextBox.h>
#include <MyGUI_TextIterator.h>

#include <osg/Vec3f>

#include <components/esm/loadmisc.hpp>
#include <components/myguiplatform/myguitexture.hpp>

#include "../../mwbase/environment.hpp"
#include "../../mwbase/windowmanager.hpp"
#include "../../mwbase/world.hpp"

#include "../../mwworld/class.hpp"
#include "../../mwworld/esmstore.hpp"

#include "../../mwmechanics/actorutil.hpp"
#include "../../mwmechanics/creaturestats.hpp"

#include "../GUIController.hpp"
#include "../Main.hpp"

namespace
{
    const std::string sEmotesRecord = "mt_emotes";
    // What this build can show: 1 = popups, the wheel and searchable lists, 2 = also menus with icons (MenuContents.hpp),
    // 3 = also build 14: spell effects of party members, our own emotes, trading and inspecting players,
    // 4 = also inspecting yourself, 5 = also the wheel with two rings and pictures,
    // 6 = also our own name above our head in third person, 7 = also the quest menu, 8 = asks where to recall to,
    // 9 = also small buttons on the rows of a menu, 10 = also the emotes by dubiousNPC and a third ring on the wheel,
    // 11 = also continues global scripts after a login (RunningScripts.hpp),
    // 12 = also keeps the journal's topics after a login (HeardTopics.hpp),
    // 13 = also moves the player together with their followers when the server says so (Followers.hpp)
    const std::string sFeatures = "13";
    const std::string sIconFolder = "mt/emotes/";
    const std::array<int, 3> sMaxSlots{{12, 18, 24}};
    const float sCheckInterval = 0.5f;
    const float sPi = 3.14159265f;

    // Sizes at full size, in pixels of the interface
    const std::array<float, 4> sRingEdge{{88.f, 160.f, 250.f, 345.f}}; // where each ring starts, and the end of the last
    const float sFrameWidth = 9.f;
    const float sScreenGap = 12.f;                              // left free above and below on low resolutions
    const std::array<float, 3> sIconRadius{{124.f, 206.f, 298.f}}; // where the emotes are
    const std::array<int, 3> sIconSize{{38, 48, 52}};
    const float sSelectedGrowth = 1.15f;
    const int sLabelWidth = 120;
    const int sLabelHeight = 18;
    const int sLabelFontHeight = 14;
    const float sSmallestWithLabels = 0.85f;
    const int sCenterIconSize = 64;
    const int sPointerSize = 14;

    const float sPointerSpeed = 1.5f;
    const float sPointerRange = 45.f;                           // how far into the outer ring it goes, so a flick is enough

    const osg::Vec3f sBronze(0.70f, 0.55f, 0.32f);
    const MyGUI::Colour sNormalColour(0.79f, 0.65f, 0.38f);
    const MyGUI::Colour sSelectedColour(1.f, 0.95f, 0.75f);
    const float sNormalAlpha = 0.85f;

    float clamp(float value) { return std::min(1.f, std::max(0.f, value)); }

    /// How much of a pixel a line of this width covers
    float cover(float distance, float width) { return clamp(width / 2.f + 0.5f - std::abs(distance)); }

    /// A color with its opacity, and other colors drawn over it
    struct Paint
    {
        osg::Vec3f mColour;
        float mAlpha = 0.f;

        void over(const osg::Vec3f& colour, float amount)
        {
            mColour = mColour * (1.f - amount) + colour * amount;
            mAlpha = std::max(mAlpha, amount);
        }
    };

    /// Draws every pixel. The position is that of its middle, with y pointing down the screen.
    void drawTexture(osgMyGUI::OSGTexture& texture, int width, int height, const std::function<Paint(float, float)>& draw)
    {
        texture.createManual(width, height, MyGUI::TextureUsage::Static, MyGUI::PixelFormat::R8G8B8A8);
        unsigned char* pixel = static_cast<unsigned char*>(texture.lock(MyGUI::TextureUsage::Write));
        for (int row = 0; row < height; ++row)
        {
            for (int column = 0; column < width; ++column, pixel += 4)
            {
                const Paint paint = draw(column + 0.5f, row + 0.5f);
                for (int i = 0; i < 3; ++i)
                    pixel[i] = static_cast<unsigned char>(255.f * clamp(paint.mColour[i]) + 0.5f);
                pixel[3] = static_cast<unsigned char>(255.f * clamp(paint.mAlpha) + 0.5f);
            }
        }
        texture.unlock();
    }

    /// Give the picture its texture before widgets that belong on top of it are made: MyGUI draws the textures of a
    /// layer in the order in which they came into use. So the texture also stays the same when it's drawn again.
    std::unique_ptr<osgMyGUI::OSGTexture> createTexture(MyGUI::ImageBox* image)
    {
        std::unique_ptr<osgMyGUI::OSGTexture> texture(new osgMyGUI::OSGTexture("", nullptr));
        drawTexture(*texture, 1, 1, [] (float, float) { return Paint(); });
        image->setRenderItemTexture(texture.get());
        image->getSubWidgetMain()->_setUVSet(MyGUI::FloatRect(0.f, 0.f, 1.f, 1.f));
        return texture;
    }

    /// Clockwise from the top
    float getAngle(float x, float y) { return std::atan2(x, -y); }

    /// The distance to the nearest line between two of a ring's slots, the first of which has its middle at the top
    float distanceToSpoke(float angle, float radius, int slots)
    {
        if (slots < 2)
            return radius;
        const float slot = 2.f * sPi / slots;
        const float fromMiddle = std::abs(angle - slot * std::round(angle / slot));
        return radius * std::sin(slot / 2.f - fromMiddle);
    }

    /// Rough bronze like the frames of the game's windows, lit from the upper left. It has a dark edge.
    void drawRim(Paint& paint, float distance, float width, float light, float grain)
    {
        const float dark = 0.85f * clamp(width / 2.f + 2.5f - std::abs(distance));
        if (dark <= 0.f)
            return;
        paint.over(osg::Vec3f(), dark);
        const float across = std::min(1.f, std::max(-1.f, distance / (width / 2.f)));
        const float groove = width < 6.f ? 0.f : 0.45f * clamp(1.f - std::abs(std::abs(across) - 0.55f) * width / 3.f);
        const float shade = 1.f + 0.65f * light * std::sin(across * sPi / 2.f) + 0.16f * (1.f - across * across)
            + 0.22f * (grain - 0.5f);
        paint.over(sBronze * (shade * (1.f - groove)), cover(distance, width));
    }

    float getGrain(int x, int y)
    {
        unsigned int value = static_cast<unsigned int>(x) * 374761393u + static_cast<unsigned int>(y) * 668265263u;
        value = (value ^ (value >> 13)) * 1274126177u;
        return ((value ^ (value >> 16)) & 0xff) / 255.f;
    }

    MyGUI::ImageBox* createImage(MyGUI::Widget* parent)
    {
        MyGUI::ImageBox* image = parent->createWidget<MyGUI::ImageBox>("ImageBox", MyGUI::IntCoord(0, 0, 16, 16),
            MyGUI::Align::Default);
        image->setNeedMouseFocus(false);
        return image;
    }

    MyGUI::TextBox* createText(MyGUI::Widget* parent)
    {
        MyGUI::TextBox* text = parent->createWidget<MyGUI::TextBox>("SandText", MyGUI::IntCoord(0, 0, 16, 16),
            MyGUI::Align::Default);
        text->setNeedMouseFocus(false);
        text->setTextAlign(MyGUI::Align::Center);
        text->setTextShadow(true);
        text->setTextShadowColour(MyGUI::Colour::Black);
        return text;
    }

    bool isIconName(const std::string& name)
    {
        return !name.empty() && std::all_of(name.begin(), name.end(), [] (char c)
            { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
    }
}

mwmp::EmoteWheel::EmoteWheel()
{
}

mwmp::EmoteWheel::~EmoteWheel()
{
    destroyWidgets();
}

void mwmp::EmoteWheel::readEmotes()
{
    const ESM::Miscellaneous* record = MWBase::Environment::get().getWorld()->getStore()
        .get<ESM::Miscellaneous>().search(sEmotesRecord);
    const std::string text = record ? record->mName : std::string();
    if (text == mText)
        return;

    const bool isFirst = mText.empty();
    mText = text;
    close();
    destroyWidgets();
    mEmotes.clear();
    mSlotCounts = {{0, 0, 0}};
    mRingCount = 0;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);)
    {
        Emote emote;
        emote.mRing = 1;
        emote.mImage = nullptr;
        emote.mText = nullptr;
        if (line.find('|') == std::string::npos)
            emote.mLabel = emote.mName = line;
        else
        {
            std::istringstream fields(line);
            std::string ring;
            std::getline(fields, ring, '|');
            std::getline(fields, emote.mIcon, '|');
            std::getline(fields, emote.mLabel, '|');
            std::getline(fields, emote.mName);
            if (ring == "1")
                emote.mRing = 0;
            else if (ring == "3")
                emote.mRing = 2;
            if (!isIconName(emote.mIcon))
                emote.mIcon.clear();
        }
        int& count = mSlotCounts[emote.mRing];
        if (count >= sMaxSlots[emote.mRing])
            break; // the numbers of the lines must stay right
        emote.mSlot = count++;
        mRingCount = std::max(mRingCount, emote.mRing + 1);
        mEmotes.push_back(emote);
    }

    if (isFirst)
        Main::get().getGUIController()->sendGuiAnswer(sHelloId, sFeatures);
}

void mwmp::EmoteWheel::update(float dt)
{
    mTimeToCheck -= dt;
    if (mTimeToCheck <= 0.f)
    {
        mTimeToCheck = sCheckInterval;
        readEmotes();
    }

    if (mOpen)
    {
        if (MWBase::Environment::get().getWindowManager()->isGuiMode())
            close();
        else
            layout();
    }
}

void mwmp::EmoteWheel::setKeyHeld(bool held)
{
    if (held == mKeyHeld)
        return;
    mKeyHeld = held;

    if (held)
    {
        open();
        return;
    }

    if (!mOpen)
        return;
    const int picked = mSelected;
    close();
    if (picked >= 0)
        Main::get().getGUIController()->sendGuiAnswer(sEmoteId, std::to_string(picked + 1));
}

void mwmp::EmoteWheel::open()
{
    const MWBase::WindowManager* windowManager = MWBase::Environment::get().getWindowManager();
    if (mEmotes.empty() || windowManager->isGuiMode() || Main::get().getGUIController()->getChatEditState())
        return;
    const MWWorld::Ptr player = MWMechanics::getPlayer();
    if (player.getClass().getCreatureStats(player).isDead())
        return;

    if (!mRoot)
        createWidgets();
    mOpen = true;
    mPointerX = mPointerY = 0.f;
    mSelected = -1;
    layout();
    select(-1);
    mRoot->setVisible(true);
}

void mwmp::EmoteWheel::close()
{
    if (!mOpen)
        return;
    mOpen = false;
    mRoot->setVisible(false);
}

void mwmp::EmoteWheel::createWidgets()
{
    mRoot = MyGUI::Gui::getInstance().createWidget<MyGUI::Widget>("", MyGUI::IntCoord(0, 0, 16, 16),
        MyGUI::Align::Default, "Notification");
    mRoot->setNeedMouseFocus(false);
    mRoot->setVisible(false);

    // In the order they are drawn
    mWheel = createImage(mRoot);
    mWheelTexture = createTexture(mWheel);
    mHighlight = createImage(mRoot);
    mHighlightTexture = createTexture(mHighlight);
    for (Emote& emote : mEmotes)
    {
        if (!emote.mIcon.empty())
        {
            emote.mImage = createImage(mRoot);
            emote.mImage->setImageTexture(sIconFolder + emote.mIcon + ".png");
        }
        emote.mText = createText(mRoot);
        emote.mText->setFontHeight(sLabelFontHeight);
        emote.mText->setCaption(MyGUI::TextIterator::toTagsString(emote.mLabel));
    }
    mCenterIcon = createImage(mRoot);
    mCenterName = createText(mRoot);
    mCenterName->setTextColour(sSelectedColour);
    mCenterHint = createText(mRoot);
    mCenterHint->setFontHeight(sLabelFontHeight);
    mCenterHint->setTextColour(sNormalColour);
    mPointer = createImage(mRoot);

    mPointerTexture = createTexture(mPointer);
    drawTexture(*mPointerTexture, 32, 32, [] (float x, float y)
    {
        x = x / 16.f - 1.f;
        y = y / 16.f - 1.f;
        const float distance = std::hypot(x, y);
        Paint paint;
        paint.mAlpha = 0.8f * clamp((1.f - distance) * 16.f);
        paint.over(osg::Vec3f(1.f, 0.9f, 0.65f) * (0.85f - 0.25f * (x + y)), clamp((0.75f - distance) * 16.f));
        return paint;
    });
}

void mwmp::EmoteWheel::destroyWidgets()
{
    if (mRoot)
    {
        // The textures are ours, not MyGUI's
        for (MyGUI::ImageBox* image : { mWheel, mHighlight, mPointer })
            image->setRenderItemTexture(nullptr);
        MyGUI::Gui::getInstance().destroyWidget(mRoot);
    }
    mRoot = nullptr;
    mWheel = mHighlight = mPointer = mCenterIcon = nullptr;
    mCenterName = mCenterHint = nullptr;
    for (Emote& emote : mEmotes)
    {
        emote.mImage = nullptr;
        emote.mText = nullptr;
    }
    mWheelTexture.reset();
    mHighlightTexture.reset();
    mPointerTexture.reset();
    mSize = mPixels = 0.f;
}

float mwmp::EmoteWheel::getWheelRadius() const
{
    return sRingEdge[mRingCount] + sFrameWidth + 3.f;
}

void mwmp::EmoteWheel::drawWheel()
{
    const float scale = mSize * mPixels;
    const int size = static_cast<int>(std::ceil(2.f * getWheelRadius() * scale));
    const float inner = sRingEdge[0] * scale;
    const float outer = sRingEdge[mRingCount] * scale;
    const float frame = sFrameWidth * scale;

    drawTexture(*mWheelTexture, size, size, [&] (float column, float row)
    {
        const float x = column - size / 2.f;
        const float y = row - size / 2.f;
        const float radius = std::hypot(x, y);
        Paint paint;
        const float inside = clamp(outer + 1.f - radius);
        if (radius > outer + frame + 3.f)
            return paint;

        float edge = outer - radius;
        for (int ring = 0; ring < mRingCount; ++ring)
            edge = std::min(edge, std::abs(radius - sRingEdge[ring] * scale));
        float spoke = 100.f * scale;
        if (radius > inner && radius < outer)
        {
            int ring = 0;
            while (ring + 1 < mRingCount && radius > sRingEdge[ring + 1] * scale)
                ++ring;
            if (mSlotCounts[ring] > 1)
                spoke = distanceToSpoke(getAngle(x, y), radius, mSlotCounts[ring]);
            edge = std::min(edge, spoke);
        }

        // Dark glass, a little lighter towards the edges of each slot
        const float glow = clamp(1.f - edge / (26.f * scale));
        paint.mColour = osg::Vec3f(0.055f, 0.045f, 0.03f) + osg::Vec3f(1.f, 0.8f, 0.45f) * (0.1f * glow * glow);
        paint.mAlpha = 0.8f * inside;
        paint.mColour *= 1.f - 0.5f * inside * cover(spoke - 1.6f * scale, 1.5f * scale);
        paint.over(sBronze * 0.62f, 0.95f * inside * cover(spoke, 1.4f * scale));

        const float light = radius > 1.f ? (-0.6f * x - 0.8f * y) / radius : 0.f;
        const float grain = getGrain(static_cast<int>(column / scale), static_cast<int>(row / scale));
        drawRim(paint, radius - outer - frame / 2.f, frame, light, grain);
        for (int ring = 1; ring < mRingCount; ++ring)
            drawRim(paint, radius - sRingEdge[ring] * scale, 3.4f * scale, light, grain);
        drawRim(paint, radius - inner, 5.f * scale, light, grain);
        return paint;
    });
}

void mwmp::EmoteWheel::drawHighlight()
{
    mHighlight->setVisible(mSelected >= 0);
    if (mSelected < 0)
        return;

    const Emote& emote = mEmotes[mSelected];
    const int slots = mSlotCounts[emote.mRing];
    const float slot = 2.f * sPi / slots;
    const float middle = slot * emote.mSlot;
    const float inner = sRingEdge[emote.mRing] + 2.f;
    const float outer = sRingEdge[emote.mRing + 1] - 1.f;
    const float wheelRadius = getWheelRadius();

    // Only the part of the wheel that the slot is in
    float left = wheelRadius, right = -wheelRadius, top = wheelRadius, bottom = -wheelRadius;
    const int steps = 32;
    for (int i = 0; i <= steps; ++i)
    {
        const float angle = middle + slot * (static_cast<float>(i) / steps - 0.5f);
        for (const float radius : { inner, outer })
        {
            left = std::min(left, radius * std::sin(angle));
            right = std::max(right, radius * std::sin(angle));
            top = std::min(top, -radius * std::cos(angle));
            bottom = std::max(bottom, -radius * std::cos(angle));
        }
    }
    const MyGUI::IntCoord coord(static_cast<int>(std::floor((wheelRadius + left) * mSize)) - 2,
        static_cast<int>(std::floor((wheelRadius + top) * mSize)) - 2,
        static_cast<int>(std::ceil((right - left) * mSize)) + 4, static_cast<int>(std::ceil((bottom - top) * mSize)) + 4);

    const float scale = mSize * mPixels;
    drawTexture(*mHighlightTexture, static_cast<int>(std::ceil(coord.width * mPixels)),
        static_cast<int>(std::ceil(coord.height * mPixels)), [&] (float column, float row)
    {
        const float x = column + (coord.left - wheelRadius * mSize) * mPixels;
        const float y = row + (coord.top - wheelRadius * mSize) * mPixels;
        const float radius = std::hypot(x, y);
        float distance = std::min(radius - inner * scale, outer * scale - radius);
        if (slots > 1)
        {
            const float fromMiddle = std::abs(std::remainder(getAngle(x, y) - middle, 2.f * sPi));
            distance = std::min(distance, radius * std::sin(std::max(-sPi / 2.f, std::min(sPi / 2.f, slot / 2.f - fromMiddle))));
        }
        Paint paint;
        const float glow = clamp(1.f - distance / (16.f * scale));
        paint.mColour = osg::Vec3f(0.95f, 0.72f, 0.34f);
        paint.mAlpha = clamp(distance) * (0.16f + 0.5f * glow * glow);
        paint.over(osg::Vec3f(1.f, 0.88f, 0.6f), clamp(1.3f * scale - std::abs(distance - 1.2f * scale)));
        return paint;
    });
    mHighlight->setCoord(coord);
}

void mwmp::EmoteWheel::placeEmote(const Emote& emote, bool isSelected)
{
    const float angle = 2.f * sPi * emote.mSlot / mSlotCounts[emote.mRing];
    const float middleX = (getWheelRadius() + sIconRadius[emote.mRing] * std::sin(angle)) * mSize;
    const float middleY = (getWheelRadius() - sIconRadius[emote.mRing] * std::cos(angle)) * mSize;
    const bool hasLabel = !emote.mImage || mSize >= sSmallestWithLabels;
    const float iconY = middleY - (hasLabel ? 7.f * mSize : 0.f);
    if (emote.mImage)
    {
        const int size = static_cast<int>(sIconSize[emote.mRing] * mSize * (isSelected ? sSelectedGrowth : 1.f));
        emote.mImage->setCoord(static_cast<int>(middleX) - size / 2, static_cast<int>(iconY) - size / 2, size, size);
        emote.mImage->setAlpha(isSelected || mSelected < 0 ? 1.f : sNormalAlpha);
    }
    const float labelY = emote.mImage ? iconY + (sIconSize[emote.mRing] / 2.f + 8.f) * mSize : middleY;
    emote.mText->setCoord(static_cast<int>(middleX) - sLabelWidth / 2, static_cast<int>(labelY) - sLabelHeight / 2,
        sLabelWidth, sLabelHeight);
    emote.mText->setTextColour(isSelected ? sSelectedColour : sNormalColour);
    emote.mText->setVisible(hasLabel);
}

void mwmp::EmoteWheel::layout()
{
    // In the middle of the screen, which can change size while the wheel is open
    const MyGUI::IntSize& screen = MyGUI::RenderManager::getInstance().getViewSize();
    const float size = std::min(1.f, (std::min(screen.width, screen.height) - 2.f * sScreenGap) / (2.f * getWheelRadius()));
    const float pixels = std::max(1.f, MWBase::Environment::get().getWindowManager()->getScalingFactor());
    const int width = static_cast<int>(std::ceil(2.f * getWheelRadius() * size));
    mRoot->setCoord((screen.width - width) / 2, (screen.height - width) / 2, width, width);

    if (size != mSize || pixels != mPixels)
    {
        mSize = size;
        mPixels = pixels;
        mWheel->setCoord(0, 0, width, width);
        drawWheel();

        const int middle = width / 2;
        const int textWidth = static_cast<int>(2.f * sRingEdge[0] * size) - 12;
        const int iconSize = static_cast<int>(sCenterIconSize * size);
        mCenterIcon->setCoord(middle - iconSize / 2, middle - iconSize - static_cast<int>(2.f * size), iconSize, iconSize);
        mCenterName->setCoord(middle - textWidth / 2, middle + 2, textWidth, 22);
        mCenterHint->setCoord(middle - textWidth / 2, middle + 22, textWidth, 34);
        select(mSelected);
    }
    mPointer->setCoord(static_cast<int>((getWheelRadius() + mPointerX) * size) - sPointerSize / 2,
        static_cast<int>((getWheelRadius() + mPointerY) * size) - sPointerSize / 2, sPointerSize, sPointerSize);
}

void mwmp::EmoteWheel::select(int selected)
{
    mSelected = selected;
    for (size_t i = 0; i < mEmotes.size(); ++i)
        placeEmote(mEmotes[i], static_cast<int>(i) == selected);
    drawHighlight();

    const Emote* emote = selected < 0 ? nullptr : &mEmotes[selected];
    mCenterIcon->setVisible(emote && !emote->mIcon.empty());
    if (emote && !emote->mIcon.empty())
        mCenterIcon->setImageTexture(sIconFolder + emote->mIcon + ".png");
    mCenterName->setCaption(emote ? MyGUI::TextIterator::toTagsString(emote->mName) : MyGUI::UString("Emotes"));
    mCenterHint->setCaption(emote ? "Let go to play" : "Move the mouse\nto pick one");
}

int mwmp::EmoteWheel::findEmote(float x, float y) const
{
    const float radius = std::hypot(x, y);
    if (radius < sRingEdge[0] || mRingCount == 0)
        return -1;
    int ring = 0;
    while (ring + 1 < mRingCount && radius > sRingEdge[ring + 1])
        ++ring;
    // An empty ring counts as part of the next one
    while (ring + 1 < mRingCount && mSlotCounts[ring] == 0)
        ++ring;
    const int slots = mSlotCounts[ring];
    if (slots == 0)
        return -1;
    const int slot = (static_cast<int>(std::lround(getAngle(x, y) * slots / (2.f * sPi))) + slots) % slots;
    for (size_t i = 0; i < mEmotes.size(); ++i)
        if (mEmotes[i].mRing == ring && mEmotes[i].mSlot == slot)
            return static_cast<int>(i);
    return -1;
}

void mwmp::EmoteWheel::mouseMoved(int x, int y)
{
    mPointerX += x * sPointerSpeed;
    mPointerY += y * sPointerSpeed;
    const float distance = std::hypot(mPointerX, mPointerY);
    const float range = sRingEdge[std::max(1, mRingCount) - 1] + sPointerRange;
    if (distance > range)
    {
        mPointerX *= range / distance;
        mPointerY *= range / distance;
    }

    const int selected = findEmote(mPointerX, mPointerY);
    if (selected != mSelected)
        select(selected);
}
