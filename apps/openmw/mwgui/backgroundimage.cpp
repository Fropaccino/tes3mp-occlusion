#include "backgroundimage.hpp"

#include <algorithm>
#include <cmath>

#include <MyGUI_Gui.h>

namespace MWGui
{

void BackgroundImage::setBackgroundImage (const std::string& image, bool fixedRatio, bool stretch)
{
    mCover = false;
    if (mChild)
    {
        MyGUI::Gui::getInstance().destroyWidget(mChild);
        mChild = nullptr;
    }
    if (!stretch)
    {
        setImageTexture("black");

        if (fixedRatio)
            mAspect = 4.0/3.0;
        else
            mAspect = 0; // TODO

        mChild = createWidgetReal<MyGUI::ImageBox>("ImageBox",
            MyGUI::FloatCoord(0,0,1,1), MyGUI::Align::Default);
        mChild->setImageTexture(image);

        adjustSize();
    }
    else
    {
        mAspect = 0;
        setImageTexture(image);
    }
}

/*
    Start of tes3mp addition
*/
void BackgroundImage::setCoveringImage (const std::string& image, double aspect)
{
    setBackgroundImage(image, true, false);
    mAspect = aspect;
    mCover = true;
    adjustSize();
}
/*
    End of tes3mp addition
*/

void BackgroundImage::adjustSize()
{
    if (mAspect == 0)
        return;

    MyGUI::IntSize screenSize = getSize();

    /*
        Start of tes3mp addition
    */
    if (mCover)
    {
        const int width = std::max(screenSize.width, static_cast<int>(std::ceil(screenSize.height * mAspect)));
        const int height = std::max(screenSize.height, static_cast<int>(std::ceil(screenSize.width / mAspect)));
        mChild->setCoord((screenSize.width - width) / 2, (screenSize.height - height) / 2, width, height);
        return;
    }
    /*
        End of tes3mp addition
    */

    int leftPadding = std::max(0, static_cast<int>(screenSize.width - screenSize.height * mAspect) / 2);
    int topPadding = std::max(0, static_cast<int>(screenSize.height - screenSize.width / mAspect) / 2);

    mChild->setCoord(leftPadding, topPadding, screenSize.width - leftPadding*2, screenSize.height - topPadding*2);
}

void BackgroundImage::setSize (const MyGUI::IntSize& _value)
{
    MyGUI::Widget::setSize (_value);
    adjustSize();
}

void BackgroundImage::setCoord (const MyGUI::IntCoord& _value)
{
    MyGUI::Widget::setCoord (_value);
    adjustSize();
}


}
