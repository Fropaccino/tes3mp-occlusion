#ifndef OPENMW_WRAPTEXT_HPP
#define OPENMW_WRAPTEXT_HPP

#include <string>

namespace MyGUI
{
    class TextBox;
}

namespace mwmp
{
    /// Breaks lines that are wider than width. The widget is only used to measure, and its caption changes.
    std::string wrapText(MyGUI::TextBox* widget, const std::string& text, int width);
}

#endif
