#include "UIResizeGizmoSystem.h"

#include "editor/components/UIResizeGizmoComponent.h"
#include "engine/Application.h"
#include "engine/input/InputComponent.h"
#include "engine/input/InputSystem.h"
#include "engine/input/InputUtil.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"

namespace se::editor::systems
{
    ecs::SystemDeclaration UIResizeGizmoSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration()
            .WithComponent<components::UIResizeGizmoComponent>()
            .WithComponent<const se::ui::components::RectTransformComponent>()
            .WithComponent<const se::ui::components::WidgetComponent>()
            .WithSingletonComponent<input::InputComponent>()
            .WithDependency<input::InputSystem>();
    }

    void UIResizeGizmoSystem::OnUpdate(const ecs::QueryResults& results)
    {
        auto editor = Application::Get()->GetEditor();
        if (editor->InGameMode())
        {
            return;
        }

        int priority = 0;
        const auto updateGizmos = [&priority](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            auto* inputComp = updateData.GetSingletonComponent<input::InputComponent>();
            auto* gizmos = updateData.GetComponentArray<components::UIResizeGizmoComponent>();
            const auto* transforms = updateData.GetComponentArray<const se::ui::components::RectTransformComponent>();
            const auto* widgets = updateData.GetComponentArray<const se::ui::components::WidgetComponent>();

            const math::IntVec2 mouse(inputComp->mouseX, inputComp->mouseY);

            for (size_t i = 0; i < entities.size(); ++i)
            {
                auto& gizmo = gizmos[i];
                const bool isMoveArea = gizmo.direction.x == 0 && gizmo.direction.y == 0;
                if (gizmo.priority != priority)
                {
                    continue;
                }

                const auto& rect = transforms[i].rect;

                gizmo.wasMouseDown = gizmo.mouseDown;
                gizmo.mouseDown &= input::InputUtil::IsMouseButtonDown(inputComp, input::MouseButton::Left);

                const math::IntVec2 hitPadding = isMoveArea ? math::IntVec2(0, 0) : rect.size / 4;
                const se::ui::Rect hitRect = { rect.topLeft - hitPadding, rect.size + hitPadding * 2 };
                gizmo.hovered = widgets[i].visibility == se::ui::Visibility::Visible && hitRect.Contains(mouse);

                if (gizmo.hovered)
                {
                    input::InputUtil::ProcessMouseEvents(entities[i], inputComp, [&gizmo, &mouse](const input::MouseEvent& mouseEvent)
                    {
                        if (mouseEvent.button == input::MouseButton::Left && mouseEvent.state == input::KeyState::Down)
                        {
                            gizmo.mouseDown = true;
                            gizmo.pressPosition = mouse;
                            return true;
                        }

                        return false;
                    });
                }

                if (gizmo.mouseDown)
                {
                    gizmo.onResize.Broadcast(mouse - gizmo.pressPosition);
                }
                else if (gizmo.wasMouseDown)
                {
                    gizmo.onFinishResize.Broadcast();
                }
            }
        };

        for (priority = 0; priority <= components::UIResizeGizmoComponent::LowestPriority; ++priority)
        {
            ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, updateGizmos);
        }
    }
}
