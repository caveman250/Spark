#include "EventFilter.h"

#include <algorithm>

namespace se::editor::ui::profiler
{
    void EventFilter::Build(const std::span<const profiling::ProfileEvent> events,
                            const uint64_t captureDurationNanoseconds)
    {
        m_Entries.clear();
        m_MaxEnd.clear();
        m_Entries.reserve(events.size());
        for (std::size_t index = 0; index < events.size(); ++index)
        {
            const auto& event = events[index];
            if (event.startNanoseconds >= captureDurationNanoseconds ||
                event.endNanoseconds <= event.startNanoseconds)
            {
                continue;
            }
            m_Entries.push_back({ index, event.startNanoseconds,
                                  std::min(event.endNanoseconds, captureDurationNanoseconds) });
        }
        std::ranges::sort(m_Entries, [](const auto& lhs, const auto& rhs)
        {
            if (lhs.startNanoseconds != rhs.startNanoseconds)
            {
                return lhs.startNanoseconds < rhs.startNanoseconds;
            }
            if (lhs.endNanoseconds != rhs.endNanoseconds)
            {
                return lhs.endNanoseconds < rhs.endNanoseconds;
            }
            return lhs.eventIndex < rhs.eventIndex;
        });

        m_MaxEnd.reserve(m_Entries.size());
        uint64_t maximumEnd = 0;
        for (const auto& entry : m_Entries)
        {
            maximumEnd = std::max(maximumEnd, entry.endNanoseconds);
            m_MaxEnd.push_back(maximumEnd);
        }
    }

    std::vector<std::size_t> EventFilter::Query(const uint64_t startNanoseconds,
                                                const uint64_t endNanoseconds) const
    {
        std::vector<std::size_t> indices;
        if (endNanoseconds <= startNanoseconds || m_Entries.empty())
        {
            return indices;
        }

        const auto firstPrefix = std::upper_bound(m_MaxEnd.begin(), m_MaxEnd.end(), startNanoseconds);
        const auto firstIndex = static_cast<std::size_t>(std::distance(m_MaxEnd.begin(), firstPrefix));
        const auto end = std::lower_bound(m_Entries.begin(), m_Entries.end(), endNanoseconds,
            [](const auto& entry, const uint64_t timestamp)
            {
                return entry.startNanoseconds < timestamp;
            });

        if (m_Entries.begin() + firstIndex >= end)
        {
            return indices;
        }
        indices.reserve(static_cast<std::size_t>(std::distance(m_Entries.begin() + firstIndex, end)));
        for (auto entry = m_Entries.begin() + firstIndex; entry != end; ++entry)
        {
            if (entry->endNanoseconds > startNanoseconds)
            {
                indices.push_back(entry->eventIndex);
            }
        }
        return indices;
    }
}
