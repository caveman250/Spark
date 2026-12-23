#include "FrameTimeUtil.h"

#include <algorithm>
#include <cmath>

namespace se::editor::ui::profiler::util
{
    uint64_t GetDuration(const std::span<const profiling::ProfileFrame> frames)
    {
        return frames.empty() ? 0 : frames[std::min(frames.size(), MaxGraphFrameCount) - 1].endNanoseconds;
    }

    std::optional<std::pair<std::size_t, std::size_t>> GetVisibleFrameRange(
        const std::span<const profiling::ProfileFrame> frames,
        const uint64_t captureDurationNanoseconds,
        const EventRange& visibleRange)
    {
        if (!SPARK_VERIFY(visibleRange.end > visibleRange.start))
        {
            return std::nullopt;
        }

        const auto startTimestamp = static_cast<uint64_t>(std::floor(
            std::clamp(visibleRange.start, 0.0, 1.0) * captureDurationNanoseconds));
        const auto endTimestamp = static_cast<uint64_t>(std::ceil(
            std::clamp(visibleRange.end, 0.0, 1.0) * captureDurationNanoseconds));
        const auto firstFrame = std::ranges::upper_bound(frames, startTimestamp, {},
                                                         &profiling::ProfileFrame::endNanoseconds);
        const auto endFrame = std::ranges::lower_bound(frames, endTimestamp, {},
                                                       &profiling::ProfileFrame::startNanoseconds);
        if (!SPARK_VERIFY(firstFrame < endFrame))
        {
            return std::nullopt;
        }

        const auto firstIndex = static_cast<std::size_t>(firstFrame - frames.begin());
        const auto lastIndex = static_cast<std::size_t>(endFrame - frames.begin()) - 1;
        return std::pair(firstIndex / MaxGraphFrameCount, lastIndex / MaxGraphFrameCount);
    }

    std::pair<uint64_t, uint64_t> GetFrameTimeRange(const std::span<const profiling::ProfileFrame> frames,
                                                         const std::size_t firstBatch,
                                                         const std::size_t lastBatch)
    {
        const auto endFrame = std::min((lastBatch + 1) * MaxGraphFrameCount, frames.size());
        return { frames[firstBatch * MaxGraphFrameCount].startNanoseconds, frames[endFrame - 1].endNanoseconds };
    }
}
