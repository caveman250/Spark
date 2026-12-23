#pragma once

#include "spark.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace se::string::util
{
    int constexpr ConstLength(const char* str)
    {
        return *str ? 1 + ConstLength(str + 1) : 0;
    }

    bool Split(const std::string &string,
                     std::string &lhs,
                     std::string &rhs,
                     char deliminator,
                     bool fromEnd);

    std::string ToLower(std::string s);

    std::size_t Utf8CharacterLength(const unsigned char firstByte);

    std::size_t Utf8CharacterCount(const std::string_view text);

    std::string Utf8Prefix(const std::string_view text, const std::size_t characterCount);

    std::string FitTextToWidth(const std::string_view text,
                               const float widthPixels,
                               const float glyphWidthPixels,
                               const float horizontalPaddingPixels = 4.f);
}
