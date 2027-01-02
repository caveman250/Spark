#include "TreeViewComponent.h"

#include "engine/ui/util/WidgetUtil.h"

namespace se::ui
{
    static constexpr int RowHeight = 22;
    static constexpr int RowIndent = 14;

    static int MeasureAndArrange(ecs::World* world,
        const ecs::Id& entity,
        ecs::System* system,
        const components::TreeViewComponent& treeView,
        const components::TreeNodeComponent* node,
        const components::RectTransformComponent& parentRect,
        const int depth,
        const bool collapsed,
        const bool hidden,
        const int startY)
    {
        const float contentScale = Application::Get()->GetWindow()->GetContentScale();
        const int indent = static_cast<int>(static_cast<float>(depth * RowIndent) * contentScale);
        components::RectTransformComponent contentRect = parentRect;
        contentRect.rect.topLeft.x += indent;
        contentRect.rect.size.x = std::max(0, contentRect.rect.size.x - indent);

        bool hasChildNodes = false;
        components::WidgetComponent* indicatorWidget = nullptr;
        components::RectTransformComponent* indicatorRect = nullptr;

        auto dec = ecs::HeirachyQueryDeclaration()
            .WithComponent<components::RectTransformComponent>()
            .WithComponent<components::WidgetComponent>();
        int currentY = startY;
        util::ForEachWidgetChild(entity, system, dec,
        [&, system, world](const ecs::SystemUpdateData& updateData, auto&& widgetComp)
        {
            const auto& child = updateData.GetEntity();
            auto* widget = updateData.GetComponentArray<components::WidgetComponent>();
            auto* rectTransform = updateData.GetComponentArray<components::RectTransformComponent>();

            using Type = std::decay_t<decltype(widgetComp)>;
            if constexpr (std::is_same_v<Type, components::TreeNodeComponent*>)
            {
                hasChildNodes = true;
                const bool nodeHidden = collapsed || (treeView.filtering && widgetComp->filteredOut);
                widget->dirty |= (widget->visibility == Visibility::Collapsed) != nodeHidden;
                widget->visibility = nodeHidden ? Visibility::Collapsed : Visibility::Visible;

                rectTransform->rect.topLeft.y = static_cast<int>(currentY * contentScale) + parentRect.rect.topLeft.y;
                rectTransform->rect.topLeft.x = parentRect.rect.topLeft.x;
                rectTransform->rect.size.y = nodeHidden ? 0 : static_cast<int>(RowHeight * contentScale);
                rectTransform->rect.size.x = nodeHidden ? 0 : parentRect.rect.size.x;
                rectTransform->layer = parentRect.layer;
                rectTransform->needsLayout = false;

                const bool childrenCollapsed = nodeHidden || (widgetComp->collapsed && !treeView.filtering);
                currentY += MeasureAndArrange(world, child, system, treeView, widgetComp, *rectTransform,
                                              node ? depth + 1 : depth, childrenCollapsed, nodeHidden, RowHeight);
            }
            else if (hidden)
            {
                rectTransform->rect.size = {};
            }
            else if (node && child == node->indicator)
            {
                indicatorWidget = widget;
                indicatorRect = rectTransform;
            }
            else if (widget->visibility == Visibility::Collapsed)
            {
                Layout::CollapseSubtree(system, child, *rectTransform);
            }
            else
            {
                rectTransform->rect = util::CalculateScreenSpaceRect(*rectTransform, contentRect);
                rectTransform->layer = parentRect.layer;
                Layout::LayoutWidgetChildren(world, system, child, *rectTransform, parentRect.layer, widgetComp);
            }

            return false;
        });

        if (indicatorWidget)
        {
            const bool showIndicator = hasChildNodes && !treeView.filtering;
            indicatorWidget->dirty |= (indicatorWidget->visibility == Visibility::Visible) != showIndicator;
            indicatorWidget->visibility = showIndicator ? Visibility::Visible : Visibility::Collapsed;
            indicatorRect->rect = util::CalculateScreenSpaceRect(*indicatorRect, contentRect);
            if (!showIndicator)
            {
                indicatorRect->rect.size = {};
            }
            indicatorRect->layer = parentRect.layer;
            indicatorRect->needsLayout = false;
        }

        if (hidden)
        {
            return 0;
        }
        return collapsed ? RowHeight : currentY;
    }

    template<>
    void Layout::LayoutWidgetChildren<components::TreeViewComponent>(ecs::World* world,
                                                             ecs::System* system,
                                                             const ecs::Id& entity,
                                                             components::RectTransformComponent& rectTransform,
                                                             [[maybe_unused]] int layer,
                                                             components::TreeViewComponent* treeView)
    {
        const int maxY = MeasureAndArrange(world, entity, system, *treeView, nullptr, rectTransform, 0, false, false, 0);
        rectTransform.rect.size.y = static_cast<int>(maxY * Application::Get()->GetWindow()->GetContentScale());
        rectTransform.maxY = static_cast<float>(maxY);
        rectTransform.needsLayout = false;
        treeView->dirty = false;
    }
}
