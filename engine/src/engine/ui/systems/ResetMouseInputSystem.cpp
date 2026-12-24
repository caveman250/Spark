#include "spark.h"

#include "ResetMouseInputSystem.h"

#include "engine/ecs/components/RootComponent.h"
#include "engine/input/InputSystem.h"
#include "engine/input/InputUtil.h"
#include "engine/profiling/Profiler.h"

#include "engine/input/InputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/WidgetUtil.h"

#if SPARK_EDITOR
#include "editor/util/ViewportUtil.h"
#endif

using namespace se;
using namespace se::ecs::components;

namespace se::ui::systems
{
    ecs::SystemDeclaration ResetMouseInputSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Reset Mouse Input System")
                .WithComponent<const ui::components::RectTransformComponent>()
                .WithComponent<ui::components::MouseInputComponent>()
                .WithComponent<const ui::components::WidgetComponent>()
                .WithSingletonComponent<input::InputComponent>()
                .WithDependency<input::InputSystem>();
    }

    void ResetMouseInputSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("ResetMouseInputSystem::OnUpdate");

        bool cursorOverOverlay = false;
        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [&cursorOverOverlay](const ecs::SystemUpdateData& updateData)
        {
            const auto* rectTransforms = updateData.GetComponentArray<const components::RectTransformComponent>();
            const auto* widgets = updateData.GetComponentArray<const components::WidgetComponent>();
            const auto* inputComp = updateData.GetSingletonComponent<input::InputComponent>();

            for (size_t i = 0; i < updateData.GetEntities().size(); ++i)
            {
                cursorOverOverlay |= rectTransforms[i].layer < 0 &&
                    util::IsWidgetUpdateEnabled(widgets[i]) &&
                    rectTransforms[i].rect.Contains(math::IntVec2(inputComp->mouseX, inputComp->mouseY));
            }
        });

        ecs::ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [cursorOverOverlay](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            const auto* rectTransforms = updateData.GetComponentArray<const components::RectTransformComponent>();
            const auto* widgets = updateData.GetComponentArray<const components::WidgetComponent>();
            auto* receivesInputComps = updateData.GetComponentArray<components::MouseInputComponent>();
            auto* inputComp = updateData.GetSingletonComponent<input::InputComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& transform = rectTransforms[i];
                const auto& widget = widgets[i];
                auto& inputReceiver = receivesInputComps[i];
                inputReceiver.mouseEvents.clear();

                const bool blocked = cursorOverOverlay && transform.layer >= 0 &&
                    !Application::Get()->GetWorld()->HasComponent<RootComponent>(entities[i]);

                if (!util::IsWidgetUpdateEnabled(widget) || blocked)
                {
                    inputReceiver.lastHovered = inputReceiver.hovered;
                    inputReceiver.hovered = false;
                    continue;
                }

                if (inputComp->mouseDeltaX == 0 &&
                    inputComp->mouseDeltaY == 0)
                {
                    continue;
                }

                inputReceiver.lastHovered = inputReceiver.hovered;

    #if SPARK_EDITOR
                if (!ecs::IsEditorEntity(entities[i]))
                {
                    auto adjustedMousePos = editor::util::ScreenSpaceToGameViewportSpace(inputComp->mouseX, inputComp->mouseY);
                    inputReceiver.hovered = transform.rect.Contains(adjustedMousePos);
                }
                else
#endif
                {
                    inputReceiver.hovered = transform.rect.Contains(math::IntVec2(inputComp->mouseX, inputComp->mouseY));
                }
            }
        });
    }
}
