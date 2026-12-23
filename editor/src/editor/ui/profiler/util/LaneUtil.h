#pragma once

#include <cstddef>
#include <cstdint>

#include "engine/ui/Rect.h"

namespace se::editor::ui::profiler::util
{
    se::ui::Rect ClipLaneResizeHandle(const se::ui::Rect& laneRect,
                                      const se::ui::Rect& viewportRect,
                                      int handleHeightPixels);

    int GetLaneResizeHandleHeightPixels(double contentScale);

    float ClampLaneHeight(float height);

    float LaneHeightFromMouseDelta(float startHeight, int64_t mouseDeltaPixels, double contentScale);

    float DefaultLaneHeight(std::size_t maxDepth, float barHeight);

    bool IsEventDepthVisible(std::size_t depth, float laneHeight, float barHeight);
}
