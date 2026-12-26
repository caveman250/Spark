#include "Layout.h"
#include "Widgets.generated.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"

namespace se::ui
{
    void Layout::CollapseSubtree(ecs::System* system,
                                 const ecs::Id& entity,
                                 components::RectTransformComponent& rect)
    {
        rect.rect.size = {};
        rect.needsLayout = false;

        const auto declaration = ecs::HeirachyQueryDeclaration()
            .WithComponent<components::RectTransformComponent>();
        system->RunChildQuery(entity, declaration, [system](const ecs::SystemUpdateData& updateData)
        {
            CollapseSubtree(system,
                            updateData.GetEntity(),
                            *updateData.GetComponentArray<components::RectTransformComponent>());
            return false;
        });
    }

    void Layout::DoLayoutChildren(ecs::World* world,
                                     ecs::System* system,
                                     const ecs::Id& entity,
                                     int layer,
                                     components::RectTransformComponent& thisRect)
    {
        auto dec = ecs::HeirachyQueryDeclaration()
                .WithComponent<components::RectTransformComponent>()
                .WithComponent<const components::WidgetComponent>()
                .WithVariantComponent<SPARK_WIDGET_TYPES_WITH_NULLTYPE>(ecs::ComponentMutability::Mutable);
        system->RunChildQuery(entity, dec,
          [world, system, &thisRect, entity, layer](const ecs::SystemUpdateData& updateData)
          {
              std::visit([world, system, updateData, thisRect, entity, layer](auto&& value)
              {
                  const auto& child = updateData.GetEntity();
                  auto transform = updateData.GetComponentArray<components::RectTransformComponent>();
                  transform->layer = layer;

                  if (updateData.GetComponentArray<const components::WidgetComponent>()->visibility == Visibility::Collapsed)
                  {
                      CollapseSubtree(system, child, *transform);
                      return;
                  }

                  transform->rect = util::CalculateScreenSpaceRect(*transform, thisRect);
                  LayoutWidgetChildren(world, system, child, *transform, layer, value);
                  transform->needsLayout = false;
              }, updateData.GetVariantComponentArray<SPARK_WIDGET_TYPES_WITH_NULLTYPE>());

              return false;
          });
    }
}
