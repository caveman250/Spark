#pragma once

#include <future>
#include <memory>
#include <optional>
#include <vector>

#include "../ToolWindow.h"
#include "CaptureSource.h"
#include "ProfilerFrameBar.h"
#include "ProfilerTimeline.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/math/math.h"
#include "engine/profiling/Profiler.h"
#include "engine/ui/util/TooltipUtil.h"
#include "platform/NativeFileDialog.h"

namespace se::editor::ui::profiler
{
    class ProfilerWindow : public ToolWindow
    {
    public:
        explicit ProfilerWindow(Editor* editor, bool standalone = false);
        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;

    private:
        void RequestCapture();
        void ClearGraph();
        void ResetGraph();
        void UpdateToolbar();
        void RequestFileDialog(NativeFileDialogMode mode);
        void UpdateFileDialog();
        void UpdateTooltip(bool recording);

        profiling::ProfilerSnapshot m_CapturedSnapshot;
        std::unique_ptr<ProfilerTimeline> m_Timeline;
        std::unique_ptr<ProfilerFrameBar> m_FrameBar;
        se::ui::util::Tooltip m_Tooltip;
        ecs::Id m_InputBlocker = ecs::InvalidEntity;
        std::optional<int> m_FramesUntilCapture;
        std::optional<profiling::ProfilerSnapshot> m_PendingLoad;
        int m_FramesUntilLoad = 0;
        std::optional<math::IntVec2> m_LastHoverPosition;
        bool m_GraphDirty = true;
        bool m_HasCachedSnapshot = false;
        bool m_WasRecording = false;
        bool m_Standalone = false;
        std::unique_ptr<CaptureSource> m_Source;
        std::vector<ecs::Id> m_CaptureButtons;
        ecs::Id m_LoadButton = ecs::InvalidEntity;
        ecs::Id m_SaveButton = ecs::InvalidEntity;
        NativeFileDialog m_FileDialog;
        std::string m_FileMessage;
        ecs::Id m_StatusText = ecs::InvalidEntity;
    };
}
