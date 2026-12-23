#include "EventProjectionUtil.h"

#include <algorithm>
#include <cmath>

namespace se::editor::ui::profiler::util
{
    EventRange TimestampsToEventRange(const uint64_t startNanoseconds,
                                   const uint64_t endNanoseconds,
                                   const uint64_t durationNanoseconds)
    {
        const auto start = std::min(startNanoseconds, durationNanoseconds);
        const auto end = std::min(endNanoseconds, durationNanoseconds);
        if (end <= start)
        {
            return {};
        }

        const auto duration = static_cast<double>(durationNanoseconds);
        return { static_cast<double>(start) / duration, static_cast<double>(end) / duration };
    }

    EventRange GetVisualRange(const EventRange& eventRange, const int graphWidthPixels)
    {
        if (graphWidthPixels <= 0 || eventRange.end <= eventRange.start)
        {
            return {};
        }

        const auto minimumWidth = 1.0 / graphWidthPixels;
        if (eventRange.end - eventRange.start >= minimumWidth)
        {
            return eventRange;
        }

        const auto center = (eventRange.start + eventRange.end) * 0.5;
        const auto start = std::clamp(center - minimumWidth * 0.5, 0.0, 1.0 - minimumWidth);
        return { start, start + minimumWidth };
    }

    se::ui::Rect ProjectEventRect(const EventRange& eventRange,
                                  const int graphLeftPixels,
                                  const int laneTopPixels,
                                  const int graphWidthPixels,
                                  const std::size_t depth,
                                  const float barHeight,
                                  const double contentScale)
    {
        if (graphWidthPixels <= 0 || eventRange.end <= eventRange.start)
        {
            return {};
        }

        const auto projected = GetVisualRange(eventRange, graphWidthPixels);
        const auto left = graphLeftPixels + static_cast<int>(std::round(projected.start * graphWidthPixels));
        const auto right = graphLeftPixels + static_cast<int>(std::round(projected.end * graphWidthPixels));
        const auto top = laneTopPixels +
            static_cast<int>(std::round((4.f + static_cast<float>(depth) * barHeight) * contentScale));
        return {
            .topLeft = { left, top },
            .size = { std::max(1, right - left),
                      std::max(1, static_cast<int>(std::round((barHeight - 2.f) * contentScale))) }
        };
    }

    se::ui::Rect CalcEventLabelRect(const se::ui::Rect& eventRect, const double contentScale)
    {
        const auto horizontalInset = static_cast<int>(2.0 * contentScale);
        const auto verticalInset = static_cast<int>(4.0 * contentScale);
        return {
            .topLeft = { eventRect.topLeft.x + horizontalInset, eventRect.topLeft.y + verticalInset },
            .size = { std::max(0, eventRect.size.x - horizontalInset * 2),
                      std::max(0, eventRect.size.y - verticalInset) }
        };
    }
}
