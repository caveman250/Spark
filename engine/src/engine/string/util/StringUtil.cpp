#include "StringUtil.h"

#include <algorithm>
#include <cmath>

namespace se::string::util
{
    bool Split(const std::string &string,
                                       std::string &lhs,
                                       std::string &rhs,
                                       char deliminator,
                                       bool fromEnd)
    {
        size_t i = fromEnd ? string.rfind(deliminator) : string.find(deliminator);
        if (i != std::string::npos)
        {
            if (i < string.size() - 1)
            {
                rhs = string.substr(i + 1, string.size());
            }
            else
            {
                rhs = {};
            }

            lhs = string.substr(0, i);
            return true;
        }

        return false;
    }

    std::string ToLower(std::string s)
    {
        std::ranges::transform(s, s.begin(), [](int c){ return static_cast<char>(std::tolower(c)); });
        return s;
    }

    std::size_t Utf8CharacterLength(const unsigned char firstByte)
    {
        if ((firstByte & 0x80) == 0)
        {
            return 1;
        }
        if ((firstByte & 0xE0) == 0xC0)
        {
            return 2;
        }
        if ((firstByte & 0xF0) == 0xE0)
        {
            return 3;
        }
        if ((firstByte & 0xF8) == 0xF0)
        {
            return 4;
        }
        return 1;
    }

    std::size_t Utf8CharacterCount(const std::string_view text)
    {
        std::size_t count = 0;
        for (std::size_t offset = 0; offset < text.size(); ++count)
        {
            const auto length = Utf8CharacterLength(static_cast<unsigned char>(text[offset]));
            offset += offset + length <= text.size() ? length : 1;
        }
        return count;
    }

    std::string Utf8Prefix(const std::string_view text, const std::size_t characterCount)
    {
        std::size_t offset = 0;
        std::size_t count = 0;
        while (offset < text.size() && count < characterCount)
        {
            const auto length = Utf8CharacterLength(static_cast<unsigned char>(text[offset]));
            offset += offset + length <= text.size() ? length : 1;
            ++count;
        }
        return std::string(text.substr(0, offset));
    }

    std::string FitTextToWidth(const std::string_view text,
                               const float widthPixels,
                               const float glyphWidthPixels,
                               const float horizontalPaddingPixels)
    {
        if (text.empty() || !std::isfinite(widthPixels) || !std::isfinite(glyphWidthPixels) ||
            !std::isfinite(horizontalPaddingPixels) || glyphWidthPixels <= 0.f)
        {
            return {};
        }

        const auto availableWidth = std::max(0.f, widthPixels - horizontalPaddingPixels);
        const auto maxCharacters = static_cast<std::size_t>(availableWidth / glyphWidthPixels);
        const auto textCharacterCount = Utf8CharacterCount(text);
        if (textCharacterCount <= maxCharacters)
        {
            return std::string(text);
        }
        if (maxCharacters < 4)
        {
            return {};
        }

        return Utf8Prefix(text, maxCharacters - 1) + "…";
    }
}
