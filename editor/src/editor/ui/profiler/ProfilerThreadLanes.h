#pragma once

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

#include "ProfilerThreadLane.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/profiling/Profiler.h"
#include "engine/ui/Rect.h"

namespace se::editor::ui::profiler
{
    class ProfilerThreadLanes
    {
    public:
        ~ProfilerThreadLanes();

        void ConstructUI(const ecs::Id& root, const ecs::Id& graphContent, const ecs::Id& labelViewport);
        void Build(const profiling::ProfilerSnapshot& snapshot);
        void Clear();
        void DestroyInactive();
        void ResetHeights();
        void Hide();
        bool UpdateResize(bool recording);
        int Place(int left, int top, int width, const se::ui::Rect& viewportRect, int spacing, double contentScale);
        bool HasPendingLayout() const;
        ProfilerThreadLane* Find(uint64_t threadId);
        std::optional<float> GetHeight(uint64_t threadId) const;
        auto begin() { return m_Lanes.begin(); }
        auto end() { return m_Lanes.end(); }

    private:
        void ResetResize();

        ecs::Id m_Pool = ecs::InvalidEntity;
        ecs::Id m_GraphContent = ecs::InvalidEntity;
        ecs::Id m_LabelViewport = ecs::InvalidEntity;
        std::unordered_map<uint64_t, ProfilerThreadLane> m_Lanes;
        std::vector<ProfilerThreadLane> m_InactiveLanes;
        std::unordered_map<uint64_t, float> m_Heights;
        uint64_t m_ResizingThreadId = 0;
        int m_ResizeStartMouseY = 0;
        float m_ResizeStartHeight = 0.f;
        bool m_IsResizingLane = false;
        bool m_IsShowingResizeCursor = false;
    };
}
