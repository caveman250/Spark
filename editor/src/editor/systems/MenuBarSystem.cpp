#include "MenuBarSystem.h"

#include "editor/components/MenuBarMenuComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/systems/UIMouseInputSystem.h"

namespace se::editor::systems
{
    ecs::SystemDeclaration MenuBarSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Menu Bar System")
            .WithComponent<components::MenuBarMenuComponent>()
            .WithComponent<const se::ui::components::MouseInputComponent>()
            .WithDependency<se::ui::systems::UIMouseInputSystem>();
    }

    void MenuBarSystem::OnUpdate(const ecs::QueryResults& results)
    {
        std::vector<ecs::Id> openMenuBars = {};
        components::MenuBarMenuComponent* switchTo = nullptr;

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [&openMenuBars, &switchTo](const ecs::SystemUpdateData& updateData)
        {
            auto* menus = updateData.GetComponentArray<components::MenuBarMenuComponent>();
            const auto* mouseInputs = updateData.GetComponentArray<const se::ui::components::MouseInputComponent>();

            for (size_t i = 0; i < updateData.GetEntities().size(); ++i)
            {
                if (*menus[i].isOpen)
                {
                    openMenuBars.push_back(menus[i].menuBar);
                }
                else if (mouseInputs[i].hovered && !mouseInputs[i].lastHovered)
                {
                    switchTo = &menus[i];
                }
            }
        });

        if (switchTo && std::ranges::contains(openMenuBars, switchTo->menuBar))
        {
            switchTo->onSwitchRequested.Broadcast();
        }
    }
}
