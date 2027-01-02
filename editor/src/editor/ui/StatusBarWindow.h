#pragma once

#include "ToolWindow.h"
#include "engine/ecs/ecs_fwd.h"

#include <optional>
#include <string>

namespace se::editor::ui
{
    class StatusBarWindow : public ToolWindow
    {
    public:
        static constexpr float Height = 24.f;

        using ToolWindow::ToolWindow;

        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;

    private:
        struct State
        {
            std::string playState = {};
            std::string message = {};
            std::string itemCount = {};

            bool operator==(const State&) const = default;
        };

        State GetState() const;
        std::string GetSelectionMessage() const;
        std::string GetEditingMessage() const;
        void ApplyState(const State& state) const;

        ecs::Id m_Window = ecs::InvalidEntity;
        ecs::Id m_PlayDot = ecs::InvalidEntity;
        ecs::Id m_PlayState = ecs::InvalidEntity;
        ecs::Id m_Message = ecs::InvalidEntity;
        ecs::Id m_ItemCount = ecs::InvalidEntity;
        std::optional<State> m_State = {};
    };
}
