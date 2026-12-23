#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/profiling/Profiler.h"

namespace se::editor::ui::profiler
{
    class EventFilter
    {
    public:
        void Build(std::span<const profiling::ProfileEvent> events, uint64_t captureDurationNanoseconds);
        std::vector<std::size_t> Query(uint64_t startNanoseconds, uint64_t endNanoseconds) const;

    private:
        struct Entry
        {
            std::size_t eventIndex = 0;
            uint64_t startNanoseconds = 0;
            uint64_t endNanoseconds = 0;
        };

        std::vector<Entry> m_Entries;
        std::vector<uint64_t> m_MaxEnd;
    };
}
