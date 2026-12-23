#include "LaneUtil.h"

#include <algorithm>
#include <cmath>

namespace se::editor::ui::profiler::util
{
    namespace
    {
        constexpr float MinimumLaneHeight = 36.f;
        constexpr float MaximumLaneHeight = 1200.f;
        constexpr float LaneResizeHandleHeight = 3.f;
        // Space above and below the event bars.
        constexpr float LanePadding = 8.f;
    }

    se::ui::Rect ClipLaneResizeHandle(const se::ui::Rect& laneRect,
                                      const se::ui::Rect& viewportRect,
                                      const int handleHeightPixels)
    {
        const auto laneBottom = laneRect.topLeft.y + laneRect.size.y;
        const auto left = std::max(laneRect.topLeft.x, viewportRect.topLeft.x);
        const auto top = std::max({ laneRect.topLeft.y, laneBottom - handleHeightPixels, viewportRect.topLeft.y });
        const auto right = std::min(laneRect.topLeft.x + laneRect.size.x,
                                    viewportRect.topLeft.x + viewportRect.size.x);
        const auto bottom = std::min(laneBottom, viewportRect.topLeft.y + viewportRect.size.y);
        return { .topLeft = { left, top }, .size = { std::max(0, right - left), std::max(0, bottom - top) } };
    }

    int GetLaneResizeHandleHeightPixels(const double contentScale)
    {
        return std::max(1, static_cast<int>(std::lround(LaneResizeHandleHeight * contentScale)));
    }

    float ClampLaneHeight(const float height)
    {
        return std::clamp(height, MinimumLaneHeight, MaximumLaneHeight);
    }

    float LaneHeightFromMouseDelta(const float startHeight,
                                   const int64_t mouseDeltaPixels,
                                   const double contentScale)
    {
        return ClampLaneHeight(startHeight + static_cast<float>(static_cast<double>(mouseDeltaPixels) / contentScale));
    }

    float DefaultLaneHeight(const std::size_t maxDepth, const float barHeight)
    {
        return ClampLaneHeight(static_cast<float>(maxDepth + 1) * barHeight + LanePadding);
    }

    bool IsEventDepthVisible(const std::size_t depth, const float laneHeight, const float barHeight)
    {
        return depth < static_cast<std::size_t>((laneHeight - LanePadding) / barHeight);
    }
}
