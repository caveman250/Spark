#pragma once

#include <cstddef>
#include <cstdint>

#include "editor/ui/profiler/EventRange.h"
#include "engine/ui/Rect.h"

namespace se::editor::ui::profiler::util
{
    EventRange TimestampsToEventRange(uint64_t startNanoseconds, uint64_t endNanoseconds, uint64_t durationNanoseconds);
    EventRange GetVisualRange(const EventRange& eventRange, int graphWidthPixels);
    se::ui::Rect ProjectEventRect(const EventRange& eventRange,
                                  int graphLeftPixels,
                                  int laneTopPixels,
                                  int graphWidthPixels,
                                  std::size_t depth,
                                  float barHeight,
                                  double contentScale);

    se::ui::Rect CalcEventLabelRect(const se::ui::Rect& eventRect, double contentScale);
}
