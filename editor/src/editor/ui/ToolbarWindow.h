#pragma once

#include "ToolWindow.h"
#include "editor/GizmoManager.h"
#include "engine/ecs/ecs_fwd.h"

namespace se::editor::ui
{
    class ToolbarWindow : public ToolWindow
    {
    public:
        static constexpr float Height = 32.f;

        using ToolWindow::ToolWindow;

        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;

    private:
        struct State
        {
            std::string title = {};
            float inset = 0.f;
            bool editingAsset = false;
            bool showGizmos = false;
            bool showPlayControls = false;
            bool inGameMode = false;
            bool paused = false;
            GizmoType gizmoType = GizmoType::Translate;

            bool operator==(const State&) const = default;
        };

        State GetState() const;
        void ApplyState(const State& state) const;
        void CreatePlayControls();
        void CreatePlayerCountBox();
        void CreateWindowButtons();
        void CreateTitle();

        ecs::Id m_Window = ecs::InvalidEntity;
        ecs::Id m_ExitButton = ecs::InvalidEntity;
        ecs::Id m_Title = ecs::InvalidEntity;
        ecs::Id m_TranslateButton = ecs::InvalidEntity;
        ecs::Id m_RotateButton = ecs::InvalidEntity;
        ecs::Id m_PlayControls = ecs::InvalidEntity;
        ecs::Id m_PlayIcon = ecs::InvalidEntity;
        ecs::Id m_PauseIcon = ecs::InvalidEntity;
        ecs::Id m_PlayerCountBox = ecs::InvalidEntity;
        std::optional<State> m_State = {};
        std::function<void()> m_PendingAction = {};
    };
}
