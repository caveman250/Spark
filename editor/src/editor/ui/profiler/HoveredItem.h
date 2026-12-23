#pragma once

#include <cstdint>
#include <string>

namespace se::editor::ui::profiler
{
    struct HoveredItem
    {
        std::string name = {};
        uint64_t durationNanoseconds = 0;
    };
}
