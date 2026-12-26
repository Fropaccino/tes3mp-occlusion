#include "WrapText.hpp"

#include <sstream>

#include <MyGUI_TextBox.h>

std::string mwmp::wrapText(MyGUI::TextBox* widget, const std::string& text, int width)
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
