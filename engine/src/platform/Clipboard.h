#pragma once

#include <string>

namespace se
{
    class Clipboard
    {
    public:
        static std::string GetText();
        static void SetText(const std::string& text);
    };
}
