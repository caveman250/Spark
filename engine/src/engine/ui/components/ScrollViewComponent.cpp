#include "ScrollViewComponent.h"

#include "engine/ui/components/ScrollBoxComponent.h"
#include "engine/ui/util/WidgetUtil.h"

#include <algorithm>
#include <climits>
#include <cmath>

namespace se::ui
{
    template<>
    math::IntVec2 DesiredSizeCalculator::GetDesiredSize<components::ScrollViewComponent>(ecs::System*,
                                                                   const ecs::Id&,
                                                                   components::RectTransformComponent& thisRect,
                                                                   const components::ScrollViewComponent*)
    {
        SPARK_PROFILE_BEGIN_BLOCK("GetDesiredSize - ScrollViewComponent");
        auto window = Application::Get()->GetWindow();
        math::IntVec2 rectSize = GetDesiredSizeFromRect(thisRect);
        auto ret = math::IntVec2(std::max(rectSize.x, static_cast<int>(thisRect.minWidth * window->GetContentScale())),
                             std::max(rectSize.y, static_cast<int>(thisRect.minHeight * window->GetContentScale())));
        if (thisRect.maxWidth > 0)
        {
            ret.x = std::min(static_cast<int>(thisRect.maxWidth * window->GetContentScale()), ret.x);
        }
        if (thisRect.maxHeight > 0)
        {
            ret.y = std::min(static_cast<int>(thisRect.maxHeight * window->GetContentScale()), ret.y);
        }
        return ret;
    }

    template<>
    void Layout::LayoutWidgetChildren<components::ScrollViewComponent>(ecs::World* world,
                                                                       ecs::System* system,
                                                                       const ecs::Id& entity,
                                                                       components::RectTransformComponent& rectTransform,
                                                                       int layer,
                                                                       components::ScrollViewComponent* scrollView)
    {
        auto window = Application::Get()->GetWindow();
        const components::ScrollBoxComponent* scrollBox = nullptr;
        if (system)
        {
            auto parentDeclaration = ecs::HeirachyQueryDeclaration()
                .WithComponent<const components::ScrollBoxComponent>();
            system->RunQueryOnParent(entity, parentDeclaration,
                [&scrollBox](const ecs::SystemUpdateData& parentData)
                {
                    scrollBox = parentData.GetComponentArray<const components::ScrollBoxComponent>();
                    return false;
                });
        }
        else
        {
            const auto parent = world->GetParent(entity);
            scrollBox = world->GetComponent<components::ScrollBoxComponent>(parent);
        }
        const bool horizontalScrolling = scrollBox && scrollBox->horizontalScrolling;
        auto declaration = ecs::HeirachyQueryDeclaration()
                .WithComponent<components::RectTransformComponent>()
                .WithComponent<components::WidgetComponent>();
        float totalChildSize = 0.f;
        int minChildX = INT_MAX;
        int maxChildX = INT_MIN;
        util::ForEachWidgetChild(entity, system, declaration,
        [system, world, window, &rectTransform, &totalChildSize, &minChildX, &maxChildX, layer, horizontalScrolling](const ecs::SystemUpdateData& updateData, auto&& widgetComp)
        {
            const auto& child = updateData.GetEntity();
            auto* childTransform = updateData.GetComponentArray<components::RectTransformComponent>();
            auto widget = updateData.GetComponentArray<components::WidgetComponent>();
            if (widget->visibility == Visibility::Collapsed)
            {
                CollapseSubtree(system, child, *childTransform);
                return false;
            }
            childTransform->anchors = horizontalScrolling
                ? Anchors{ 0, 0, 0, 0 }
                : Anchors{ 0, 1, 0, 0 };
            auto desiredSize = DesiredSizeCalculator::GetDesiredSize(system, child, widget, rectTransform, *childTransform, widgetComp);
            if (horizontalScrolling)
            {
                const auto desiredWidth = std::max(desiredSize.x, rectTransform.rect.size.x);
                childTransform->minX = 0.f;
                childTransform->maxX = static_cast<float>(desiredWidth) / window->GetContentScale();
            }
            childTransform->maxY = childTransform->minY + desiredSize.y / window->GetContentScale();
            childTransform->rect = util::CalculateScreenSpaceRect(*childTransform, rectTransform);
            childTransform->layer = layer;
            totalChildSize += childTransform->rect.size.y;
            minChildX = std::min(minChildX, childTransform->rect.topLeft.x);
            maxChildX = std::max(maxChildX, childTransform->rect.topLeft.x + childTransform->rect.size.x);
            LayoutWidgetChildren(world, system, child, *childTransform, layer, widgetComp);
            childTransform->needsLayout = false;

            return false;
        });

        float availableScrollSpaceBottom = std::max(0.f, totalChildSize - rectTransform.rect.size.y);
        if (availableScrollSpaceBottom > 0.f)
        {
            util::TranslateChildren(entity, system, math::IntVec2(0, static_cast<int>(-availableScrollSpaceBottom * scrollView->scrollAmount)));
            scrollView->onScrolled.Broadcast(&rectTransform, scrollView->scrollAmount);
        }

        if (horizontalScrolling && minChildX != INT_MAX)
        {
            const auto viewLeft = rectTransform.rect.topLeft.x;
            const auto viewRight = viewLeft + rectTransform.rect.size.x;
            const auto availableLeft = std::max(0, viewLeft - minChildX);
            const auto availableRight = std::max(0, maxChildX - viewRight);
            const auto totalScrollSpace = availableLeft + availableRight;
            const auto targetAvailableLeft = totalScrollSpace * std::clamp(scrollView->horizontalScrollAmount, 0.0, 1.0);
            const auto childTranslationX = static_cast<int>(std::lround(availableLeft - targetAvailableLeft));
            scrollView->horizontalScrollRemainder = 0.0;
            if (childTranslationX != 0)
            {
                util::TranslateChildren(entity, system, math::IntVec2(childTranslationX, 0));
            }
        }

        rectTransform.needsLayout = false;
    }
}
