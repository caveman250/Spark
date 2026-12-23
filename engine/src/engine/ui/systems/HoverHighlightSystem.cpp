#include "HoverHighlightSystem.h"

#include "UIMouseInputSystem.h"
#include "engine/ui/components/HoverHighlightComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/MouseInputComponent.h"

namespace se::ui::systems
{
    ecs::SystemDeclaration HoverHighlightSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Hover Highlight System")
            .WithComponent<components::ImageComponent>()
            .WithComponent<const components::MouseInputComponent>()
            .WithComponent<const components::HoverHighlightComponent>()
            .WithDependency<UIMouseInputSystem>();
    }

    void HoverHighlightSystem::OnUpdate(const ecs::QueryResults& results)
    {
        ecs::ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            auto* images = updateData.GetComponentArray<components::ImageComponent>();
            const auto* mouseInputs = updateData.GetComponentArray<const components::MouseInputComponent>();
            const auto* highlights = updateData.GetComponentArray<const components::HoverHighlightComponent>();

            for (size_t i = 0; i < updateData.GetEntities().size(); ++i)
            {
                images[i].materialInstance = mouseInputs[i].hovered ? highlights[i].highlighted : highlights[i].normal;
            }
        });
    }
}
