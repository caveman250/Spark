#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "editor/ui/profiler/EventRange.h"
#include "engine/profiling/Profiler.h"

namespace se::editor::ui::profiler::util
{
    // How many frames are loaded into the graph at a time.
    constexpr std::size_t MaxGraphFrameCount = 10;

    uint64_t GetDuration(std::span<const profiling::ProfileFrame> frames);

    std::optional<std::pair<std::size_t, std::size_t>> GetVisibleFrameRange(
        std::span<const profiling::ProfileFrame> frames,
        uint64_t captureDurationNanoseconds,
        const EventRange& visibleRange);

    std::pair<uint64_t, uint64_t> GetFrameTimeRange(std::span<const profiling::ProfileFrame> frames,
                                                         std::size_t firstBatch,
                                                         std::size_t lastBatch);
}
