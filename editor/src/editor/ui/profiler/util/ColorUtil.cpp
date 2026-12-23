#include "ColorUtil.h"

namespace se::editor::ui::profiler::util
{
    Color LaneBackgroundColor(const std::size_t laneIndex)
    {
        return laneIndex % 2 == 0 ? Color{ 0.2f, 0.2f, 0.2f } : Color{ 0.27f, 0.27f, 0.27f };
    }

    Color LaneResizeHandleColor()
    {
        return { 0.45f, 0.45f, 0.45f };
    }

    Color EventColor(const std::size_t depth)
    {
        return depth % 2 == 0 ? Color{ 0.14f, 0.34f, 0.64f } : Color{ 0.31f, 0.51f, 0.74f };
    }

    Color EventTextColor(const std::size_t depth)
    {
        return depth % 2 == 0 ? Color{ 1.f, 1.f, 1.f } : Color{ 0.04f, 0.07f, 0.12f };
    }
}
