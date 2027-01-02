#include "ComboBoxComponent.h"
#include "engine/ui/util/WidgetUtil.h"

namespace se::ui
{
    template <>
    void Layout::LayoutWidgetChildren<components::ComboBoxComponent>(ecs::World* world,
                                     ecs::System* system,
                                     const ecs::Id& entity,
                                     components::RectTransformComponent& comboBoxRect,
                                     int layer,
                                     components::ComboBoxComponent* comboBox)
    {
        auto dec = ecs::HeirachyQueryDeclaration()
                .WithComponent<components::RectTransformComponent>()
                .WithComponent<const components::WidgetComponent>();

        util::ForEachWidgetChild(entity, system, dec, [world, comboBoxRect, comboBox, layer, system](const ecs::SystemUpdateData& updateData, auto&& widgetComp)
        {
            const auto& entity = updateData.GetEntity();
            auto* rectTransform = updateData.GetComponentArray<components::RectTransformComponent>();
            if (updateData.GetComponentArray<const components::WidgetComponent>()->visibility == Visibility::Collapsed)
            {
                CollapseSubtree(system, entity, *rectTransform);
                return;
            }

            int childLayer = 0;
            if (entity == comboBox->collapsedEntity)
            {
                rectTransform->rect.topLeft = comboBoxRect.rect.topLeft;
                rectTransform->rect.size.x = comboBoxRect.rect.size.x;
                rectTransform->rect.size.y = DesiredSizeCalculator::GetDesiredSize(system, entity, *rectTransform, widgetComp).y;
                rectTransform->layer = layer;
                childLayer = layer;
            }
            else if (entity == comboBox->expandedEntity)
            {
                constexpr float expandedGap = 4.f;
                rectTransform->rect.topLeft = comboBoxRect.rect.topLeft;
                rectTransform->rect.topLeft.y += comboBoxRect.rect.size.y + static_cast<int>(expandedGap * Application::Get()->GetWindow()->GetContentScale());
                rectTransform->rect.size.x = comboBoxRect.rect.size.x;
                rectTransform->rect.size.y = DesiredSizeCalculator::GetDesiredSize(system, entity, *rectTransform, widgetComp).y;
                rectTransform->layer = layer - 1;
                childLayer = layer - 1;
            }
            else
            {
                SPARK_ASSERT(false, "Unexpected ComboBox child.");
            }

            LayoutWidgetChildren(world, system, entity, *rectTransform, childLayer, widgetComp);
            rectTransform->needsLayout = false;
        });

        comboBoxRect.needsLayout = false;
    }
}
