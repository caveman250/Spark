#include "ContextMenuSystem.h"

#include "ResetMouseInputSystem.h"
#include "RootRectTransformSystem.h"
#include "engine/input/InputComponent.h"
#include "engine/input/InputUtil.h"
#include "engine/ui/components/ContextMenuComponent.h"
#include "engine/ui/components/MouseInputComponent.h"

namespace se::ui::systems
{
    ecs::SystemDeclaration ContextMenuSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration()
            .WithComponent<const components::MouseInputComponent>()
            .WithComponent<const components::ContextMenuComponent>()
            .WithSingletonComponent<const input::InputComponent>()
            .WithDependency<RootRectTransformSystem>()
            .WithDependency<ResetMouseInputSystem>();
    }

    void ContextMenuSystem::OnUpdate(const ecs::QueryResults& results)
    {
        ecs::ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            const auto* inputComp = updateData.GetSingletonComponent<const input::InputComponent>();
            if (input::InputUtil::IsMouseButtonDown(inputComp, input::MouseButton::Left) ||
                input::InputUtil::IsMouseButtonDown(inputComp, input::MouseButton::Right))
            {
                auto world = Application::Get()->GetWorld();

                const auto& entities = updateData.GetEntities();
                const auto* mouseInputComps = updateData.GetComponentArray<const components::MouseInputComponent>();
                const auto* contextMenus = updateData.GetComponentArray<const components::ContextMenuComponent>();
                const math::IntVec2 mousePos = { inputComp->mouseX, inputComp->mouseY };

                for (size_t i = 0; i < entities.size(); ++i)
                {
                    const auto& mouseInputComp = mouseInputComps[i];

                    const auto& contextMenu = contextMenus[i];
                    const bool overOwner = contextMenu.ownerRect && contextMenu.ownerRect->Contains(mousePos);

                    if (!mouseInputComp.hovered && !overOwner)
                    {
                        if (contextMenu.isOpen)
                        {
                            *contextMenu.isOpen = false;
                        }
                        world->DestroyEntity(entities[i]);
                    }
                }
            }
        });
    }
}
