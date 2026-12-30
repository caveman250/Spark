#pragma once

#include "ToolWindow.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/ui/Rect.h"

namespace se::editor::ui
{
    class ViewportWindow : public ToolWindow
    {
    public:
        ViewportWindow(Editor* editor, const std::function<void(int, int)>& onViewportSizeChanged)
            : ToolWindow(editor)
            , m_OnViewportSizeChanged (onViewportSizeChanged)
        {}
        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;

        const se::ui::Rect& GetViewportScreenspaceRect() const { return m_ViewportRect; }
        const ecs::Id& GetWindow() const { return m_Window; }
        const ecs::Id& GetViewportImage() const { return m_Viewport; }
        bool IsUIVisible() const { return m_UIVisible; }
        void SetToolbarVisible(bool visible);


    private:
        void HandleDragDrop();
        void UpdateModeVisibility() const;
        void UpdatePlayButtonTexture() const;
        void UpdatePauseButtonTexture() const;

        bool m_Valid = false;
        bool m_PlayPressed = false;
        bool m_MultiplayerPressed = false;
        bool m_UIVisible = true;
        ecs::Id m_Window = {};
        ecs::Id m_Viewport = {};
        ecs::Id m_PlayPauseBg = {};
        ecs::Id m_PlayButton = {};
        ecs::Id m_PauseButton = {};
        ecs::Id m_MultiplayerButton = {};
        ecs::Id m_ExitButton = {};
        ecs::Id m_UIVisibleCheckBox = {};
        std::vector<ecs::Id> m_ToolbarEntities = {};
        se::ui::Rect m_ViewportRect = {};
        std::function<void(int, int)> m_OnViewportSizeChanged = nullptr;
        bool m_LastEditingAsset = false;
        bool m_LastPaused = false;
    };
}
