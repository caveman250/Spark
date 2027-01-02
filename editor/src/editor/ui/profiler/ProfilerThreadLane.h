#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "editor/ui/Style.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/profiling/Profiler.h"
#include "engine/ui/Rect.h"

namespace se::editor::ui::profiler
{
    class ProfilerThreadLane
    {
    public:
        static constexpr float BarHeight = 18.f;
        static constexpr int EventLabelFontSize = style::FontSizeSmall;

        struct EventWidgetSlot
        {
            ecs::Id entity = ecs::InvalidEntity;
            ecs::Id label = ecs::InvalidEntity;
        };

        void Create(const ecs::Id& graphContent, const ecs::Id& labelViewport, size_t index);
        void Attach(const ecs::Id& pool, const ecs::Id& graphContent, const ecs::Id& labelViewport);
        void Detach(const ecs::Id& pool, const ecs::Id& graphContent, const ecs::Id& labelViewport);
        void Destroy();
        void Assign(uint64_t threadId, size_t index, const std::string& name, float height);
        void SetHeight(float height);
        void Hide();
        void ClearEventSlots();
        std::span<const EventWidgetSlot> BindEvents(std::span<const profiling::ProfileEvent> events,
                                                    std::span<const size_t> indices);
        bool Place(int left, int top, int width, int height,
                   const se::ui::Rect& viewportRect,
                   const se::ui::Rect& labelViewportRect,
                   int labelLayer,
                   double contentScale);
        bool HasPendingLayout() const;

        uint64_t GetThreadId() const { return m_ThreadId; }
        size_t GetIndex() const { return m_Index; }
        const ecs::Id& GetEntity() const { return m_Entity; }
        const ecs::Id& GetResizeHandle() const { return m_ResizeHandle; }
        const ecs::Id& GetEventResizeHandle() const { return m_EventResizeHandle; }

    private:
        void CreateEventSlots(size_t count);
        void HideEventSlotsFrom(size_t first);

        ecs::Id m_Entity = ecs::InvalidEntity;
        ecs::Id m_LabelBackground = ecs::InvalidEntity;
        ecs::Id m_Label = ecs::InvalidEntity;
        ecs::Id m_ResizeHandle = ecs::InvalidEntity;
        ecs::Id m_EventResizeHandle = ecs::InvalidEntity;
        std::vector<EventWidgetSlot> m_EventSlots;
        uint64_t m_ThreadId = 0;
        size_t m_Index = 0;
    };
}
