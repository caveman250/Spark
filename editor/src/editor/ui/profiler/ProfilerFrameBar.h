#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "HoveredItem.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/profiling/Profiler.h"
#include "engine/ui/util/ScrollBoxUtil.h"

namespace se::editor::ui::profiler
{
    class ProfilerFrameBar
    {
    public:
        static constexpr float AreaHeight = 48.f;
        static constexpr float AreaMargin = 6.f;
        static constexpr float ReservedHeight = AreaHeight + AreaMargin * 2.f + se::ui::util::ScrollBarGutterSize;

        explicit ProfilerFrameBar(const profiling::ProfilerSnapshot& snapshot) : m_Snapshot(snapshot) {}

        void ConstructUI(const ecs::Id& parent);
        std::optional<size_t> Update(bool recording);
        void Clear();
        void DestroyBars();
        std::optional<HoveredItem> GetHoveredItem() const;
        bool ConsumeHoverChange();

    private:
        struct FrameBar
        {
            ecs::Id entity = ecs::InvalidEntity;
            std::optional<size_t> frameIndex = std::nullopt;
            bool highlighted = false;
        };

        const profiling::ProfilerSnapshot& m_Snapshot;
        ecs::Id m_FrameBarScrollBox = ecs::InvalidEntity;
        ecs::Id m_FrameBarScrollView = ecs::InvalidEntity;
        ecs::Id m_FrameBarContent = ecs::InvalidEntity;
        ecs::Id m_FrameBarViewport = ecs::InvalidEntity;
        std::vector<FrameBar> m_FrameBars;
        std::optional<size_t> m_HoveredFrame;
        std::optional<size_t> m_FrameBarContentFrameCount;
        uint64_t m_LongestFrameNanoseconds = 0;
        bool m_HoverChanged = false;
    };
}
