#pragma once

#include <memory>
#include <optional>

#include "../ToolWindow.h"
#include "ProfilerFrameBar.h"
#include "ProfilerTimeline.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/math/math.h"
#include "engine/profiling/Profiler.h"
#include "engine/ui/util/TooltipUtil.h"

namespace se::editor::ui::profiler
{
    class ProfilerWindow : public ToolWindow
    {
    public:
        explicit ProfilerWindow(Editor* editor) : ToolWindow(editor) {}
        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;

    private:
        void RequestCapture();
        void ClearGraph();
        void UpdateTooltip(bool recording);

        profiling::ProfilerSnapshot m_CapturedSnapshot;
        std::unique_ptr<ProfilerTimeline> m_Timeline;
        std::unique_ptr<ProfilerFrameBar> m_FrameBar;
        se::ui::util::Tooltip m_Tooltip;
        ecs::Id m_InputBlocker = ecs::InvalidEntity;
        std::optional<int> m_FramesUntilCapture;
        std::optional<math::IntVec2> m_LastHoverPosition;
        bool m_GraphDirty = true;
        bool m_HasCachedSnapshot = false;
        bool m_WasRecording = false;
    };
}
