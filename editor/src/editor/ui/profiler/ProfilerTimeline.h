#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "EventFilter.h"
#include "EventRange.h"
#include "HoveredItem.h"
#include "ProfilerThreadLanes.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/math/math.h"
#include "engine/profiling/Profiler.h"
#include "engine/ui/Rect.h"
#include "util/GraphScrollUtil.h"

namespace se::editor::ui::profiler
{
    class ProfilerTimeline
    {
    public:
        explicit ProfilerTimeline(const profiling::ProfilerSnapshot& snapshot) : m_Snapshot(snapshot) {}

        void ConstructUI(const ecs::Id& root, const ecs::Id& contentArea, float top);
        void UpdateInput(bool recording);
        void UpdateGeometry();
        void Rebuild();
        void Clear();
        void ResetZoom();
        void ResetLaneHeights();
        void DestroyLanes();
        void JumpToFrame(const profiling::ProfileFrame& frame);
        std::optional<HoveredItem> GetEventAt(const math::IntVec2& mousePosition) const;
        bool ConsumeHoverChange();

    private:
        struct RenderedEventRef
        {
            ecs::Id entity = ecs::InvalidEntity;
            ecs::Id label = ecs::InvalidEntity;
            std::string name = {};
            uint64_t durationNanoseconds = 0;
            uint64_t threadId = 0;
            EventRange range;
            size_t depth = 0;
            bool visible = false;
            bool labelVisible = false;
        };

        double GetInitialVisibleSpan() const;
        bool LoadVisibleFrameBatches();
        void UpdateGraphGeometry(bool updateRectanglesDirectly);
        bool HasPendingLayout() const;
        void UpdateEventDepthVisibility(int graphWidth);
        void UpdateEventLabels(int graphWidth, double contentScale);
        void RequestGraphLayout(int graphWidth);
        void PlaceGraph(int graphWidth, double contentScale);
        void PlaceEvents(int graphWidth, const se::ui::Rect& viewportRect, double contentScale);

        const profiling::ProfilerSnapshot& m_Snapshot;
        ecs::Id m_LabelViewport = ecs::InvalidEntity;
        ecs::Id m_GraphContent = ecs::InvalidEntity;
        ecs::Id m_ScrollView = ecs::InvalidEntity;
        double m_Zoom = util::MinimumZoom;
        EventFilter m_EventIndex;
        ProfilerThreadLanes m_Lanes;
        std::vector<RenderedEventRef> m_RenderedEvents;
        std::vector<size_t> m_VisibleEventIndices;
        std::optional<std::pair<size_t, size_t>> m_ActiveFrameBatches;
        uint64_t m_InitialFrameDurationNanoseconds = 0;
        int m_LastGraphWidth = 0;
        int m_LastGraphLeft = 0;
        int m_LastGraphTop = 0;
        int m_LastGraphContentWidth = 0;
        int m_LastGraphContentHeight = 0;
        int m_LastLabelGraphWidth = 0;
        double m_LastLabelContentScale = 0.0;
        double m_LastHorizontalScrollAmount = 0.0;
        bool m_GraphGeometryDirty = false;
        bool m_EventLabelsDirty = true;
        bool m_HasLastGraphRect = false;
        bool m_HoverChanged = false;
        bool m_HasLastHorizontalScrollAmount = false;
    };
}
