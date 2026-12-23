#pragma once

#include <cstddef>

namespace se::editor::ui::profiler::util
{
    struct Color
    {
        float red = 0.f;
        float green = 0.f;
        float blue = 0.f;
    };

    Color LaneBackgroundColor(const std::size_t laneIndex);

    Color LaneResizeHandleColor();

    Color EventColor(const std::size_t depth);

    Color EventTextColor(const std::size_t depth);
}
