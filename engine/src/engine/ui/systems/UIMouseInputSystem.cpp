#include "spark.h"

#include "UIMouseInputSystem.h"
#include "engine/profiling/Profiler.h"
#include "ResetMouseInputSystem.h"
#include "RootRectTransformSystem.h"
#include "editor/util/ViewportUtil.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/input/InputUtil.h"
#include "engine/ui/components/RectTransformComponent.h"

using namespace se;
using namespace se::ecs::components;

namespace se::ui::systems
{
    ecs::SystemDeclaration UIMouseInputSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("UIMouseInputSystem")
                    .WithComponent<const RootComponent>()
                    .WithComponent<const components::RectTransformComponent>()
                    .WithComponent<components::MouseInputComponent>()
                    .WithSingletonComponent<input::InputComponent>()
                    .WithDependency<ResetMouseInputSystem>()
                    .WithDependency<RootRectTransformSystem>();
    }



    void UIMouseInputSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("UIMouseInputSystem::OnUpdate");

        input::InputComponent* inputComp = nullptr;
        struct InputRootEntity
        {
            ecs::Id id = {};
            components::MouseInputComponent* mouseInput = nullptr;
            const components::RectTransformComponent* rectTransform = nullptr;
            bool popupsOnly = false;
        };
        std::vector<InputRootEntity> rootEntities = {};

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [&rootEntities, &inputComp](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            if (!inputComp)
            {
                inputComp = updateData.GetSingletonComponent<input::InputComponent>();
            }
            auto* receivesInputComps = updateData.GetComponentArray<components::MouseInputComponent>();
            const auto* rectTransforms = updateData.GetComponentArray<const components::RectTransformComponent>();

            if (inputComp->mouseDeltaX == 0 &&
                inputComp->mouseDeltaY == 0 &&
                inputComp->mouseEvents.empty())
            {
                return;
            }

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto entity = entities[i];
                auto& inputReceiver = receivesInputComps[i];
                const auto& rectTransform = rectTransforms[i];

                if (!inputReceiver.enabled)
                {
                    continue;
                }

                bool popupsOnly = !inputReceiver.hovered;
#if SPARK_EDITOR
                const auto editor = Application::Get()->GetEditor();
                // Over the viewport only popups, which have negative layers, may take the mouse from it.
                popupsOnly |= *entity.scene == editor->GetEditorScene() &&
                    rectTransform.layer >= 0 &&
                    editor::util::PosWithinViewport(inputComp->mouseX, inputComp->mouseY);

                if (*entity.scene != editor->GetEditorScene() && !editor->InGameMode())
                {
                    continue;
                }
#endif

                rootEntities.push_back({ entity, &inputReceiver, &rectTransform, popupsOnly });
            }
        });

        std::ranges::sort(rootEntities, [](const auto& a, const auto& b)
        {
            if (a.rectTransform->layer != b.rectTransform->layer)
            {
                return a.rectTransform->layer < b.rectTransform->layer;
            }
            return a.popupsOnly && !b.popupsOnly;
        });

        for (const auto& entity : rootEntities)
        {
            input::InputUtil::ProcessMouseEvents(entity.id, inputComp, [this, &entity](const input::MouseEvent& mouseEvent)
            {
                bool consumed = false;
                const auto declaration = ecs::HeirachyQueryDeclaration()
                        .WithComponent<components::MouseInputComponent>()
                        .WithComponent<const components::RectTransformComponent>();
                RunRecursiveChildQuery(entity.id, declaration,
                [&consumed, mouseEvent, popupsOnly = entity.popupsOnly](const ecs::SystemUpdateData& updateData)
                {
                    if (consumed)
                    {
                        return true;
                    }

                    [[maybe_unused]] const auto& child = updateData.GetEntity();
                    auto* childInputComp = updateData.GetComponentArray<components::MouseInputComponent>();

                    const bool blocked = popupsOnly && updateData.GetComponentArray<const components::RectTransformComponent>()->layer >= 0;
                    if (!blocked && childInputComp->hovered && childInputComp->enabled)
                    {
                        if (TryConsumeEvent(mouseEvent, *childInputComp))
                        {
                            consumed = true;
                            return true;
                        }
                    }

                    return false;
                });

                if (!consumed && !entity.popupsOnly)
                {
                    if (TryConsumeEvent(mouseEvent, *entity.mouseInput))
                    {
                        return true;
                    }
                }

                return consumed;
            });
        }
    }

    bool UIMouseInputSystem::TryConsumeEvent(const input::MouseEvent& mouseEvent, components::MouseInputComponent& inputReceiver)
    {
        if (mouseEvent.button == input::MouseButton::None || static_cast<int>(mouseEvent.button) & inputReceiver.buttonMask)
        {
            if (static_cast<int>(mouseEvent.state) & inputReceiver.stateMask)
            {
                const bool isScrollEvent = mouseEvent.scrollDelta != 0 || mouseEvent.horizontalScrollDelta != 0.f;
                if (!isScrollEvent || inputReceiver.receivesScrollEvents)
                {
                    inputReceiver.mouseEvents.push_back(mouseEvent);
                    return true;
                }
            }
        }

        return false;
    }
}
