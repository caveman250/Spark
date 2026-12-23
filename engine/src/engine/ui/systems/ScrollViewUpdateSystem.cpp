#include "ScrollViewUpdateSystem.h"

#include "RectTransformSystem.h"
#include "Widgets.generated.h"
#include "engine/profiling/Profiler.h"
#include "engine/ui/components/ScrollBoxComponent.h"
#include "engine/ui/systems/UIMouseInputSystem.h"
#include "engine/ui/util/RectTransformUtil.h"
#include "engine/ui/util/ScrollViewMath.h"

#include <climits>

using namespace se;
using namespace se::ecs::components;

namespace se::ui::systems
{
    ecs::SystemDeclaration ScrollViewUpdateSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("ScrollViewUpdateSystem")
                    .WithComponent<components::ScrollViewComponent>()
                    .WithComponent<components::RectTransformComponent>()
                    .WithComponent<const components::MouseInputComponent>()
                    .WithSingletonComponent<const input::InputComponent>()
                    .WithDependency<UIMouseInputSystem>()
                    .WithDependency<RectTransformSystem>()
                    .WithHeirachyQuery<const components::ScrollBoxComponent>()
                    .WithHeirachyQuery<components::WidgetComponent>();
    }

    void ScrollViewUpdateSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("ScrollViewUpdateSystem::OnUpdate");

        ecs::ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [this](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            auto* scrollViews = updateData.GetComponentArray<components::ScrollViewComponent>();
            const auto* rectTransforms = updateData.GetComponentArray<components::RectTransformComponent>();
            const auto* mouseComps = updateData.GetComponentArray<const components::MouseInputComponent>();
            const auto* inputComp = updateData.GetSingletonComponent<const input::InputComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                auto& scrollView = scrollViews[i];
                const auto& rectTransform = rectTransforms[i];
                const auto& mouseComp = mouseComps[i];
                const components::ScrollBoxComponent* scrollBox = nullptr;
                auto parentDeclaration = ecs::HeirachyQueryDeclaration()
                    .WithComponent<const components::ScrollBoxComponent>();
                RunQueryOnParent(entity, parentDeclaration, [&scrollBox](const ecs::SystemUpdateData& parentData)
                {
                    scrollBox = parentData.GetComponentArray<const components::ScrollBoxComponent>();
                    return false;
                });
                const bool verticalScrolling = !scrollBox || scrollBox->verticalScrolling;
                const bool horizontalScrolling = scrollBox && scrollBox->horizontalScrolling;

                const auto getHorizontalExtents = [this, &entity](int& minChildX, int& maxChildX)
                {
                    auto declaration = ecs::HeirachyQueryDeclaration()
                        .WithComponent<const components::RectTransformComponent>()
                        .WithComponent<const components::WidgetComponent>();
                    RunChildQuery(
                        entity,
                        declaration,
                        [&maxChildX, &minChildX](const ecs::SystemUpdateData& childData)
                        {
                            const auto* widget = childData.GetComponentArray<const components::WidgetComponent>();
                            if (widget->visibility == Visibility::Collapsed ||
                                widget->parentVisibility == Visibility::Collapsed)
                            {
                                return false;
                            }
                            const auto* childTransform = childData.GetComponentArray<const components::RectTransformComponent>();

                            minChildX = std::min(childTransform->rect.topLeft.x, minChildX);
                            maxChildX = std::max(childTransform->rect.topLeft.x + childTransform->rect.size.x,
                                                maxChildX);

                            return false;
                        });
                };

                if (mouseComp.hovered)
                {
                    if (verticalScrolling &&
                        !input::InputUtil::IsCtrlDown(inputComp) &&
                        util::HasVerticalScrollEvent(mouseComp.mouseEvents,
                                                     scrollView.usesDominantWheelAxis))
                    {
                        int minChildY = INT_MAX;
                        int maxChildY = 0;
                        auto declaration = ecs::HeirachyQueryDeclaration()
                            .WithComponent<const components::RectTransformComponent>()
                            .WithComponent<const components::WidgetComponent>();
                        RunChildQuery(
                            entity,
                            declaration,
                            [&maxChildY, &minChildY](const ecs::SystemUpdateData& childData)
                            {
                                const auto* widget = childData.GetComponentArray<const components::WidgetComponent>();
                                if (widget->visibility == Visibility::Collapsed ||
                                    widget->parentVisibility == Visibility::Collapsed)
                                {
                                    return false;
                                }
                                const auto* childTransform = childData.GetComponentArray<const components::RectTransformComponent>();

                                minChildY = std::min(childTransform->rect.topLeft.y, minChildY);
                                maxChildY = std::max(childTransform->rect.topLeft.y + childTransform->rect.size.y,
                                                    maxChildY);

                                return false;
                            });

                        const int scrollBoxMaxY = rectTransform.rect.topLeft.y + rectTransform.rect.size.y;
                        const int availableScrollSpaceTop = std::max(0, rectTransform.rect.topLeft.y - minChildY);
                        const int availableScrollSpaceBottom = std::max(0, maxChildY - scrollBoxMaxY);
                        const auto nextPosition = util::ApplyVerticalScrollEvents(
                            availableScrollSpaceTop,
                            availableScrollSpaceBottom,
                            mouseComp.mouseEvents,
                            scrollView.usesDominantWheelAxis);
                        const auto childTranslationY = availableScrollSpaceTop - nextPosition.availableTop;
                        if (childTranslationY != 0)
                        {
                            util::TranslateChildren(entity, this, math::IntVec2(0, childTranslationY));
                            const auto totalScrollSpace = nextPosition.availableTop + nextPosition.availableBottom;
                            scrollView.scrollAmount = totalScrollSpace > 0
                                ? static_cast<float>(nextPosition.availableTop) / static_cast<float>(totalScrollSpace)
                                : 0.f;
                            scrollView.onScrolled.Broadcast(&rectTransform, scrollView.scrollAmount);
                        }
                    }

                    if (horizontalScrolling &&
                        !input::InputUtil::IsCtrlDown(inputComp) &&
                        util::HasHorizontalScrollEvent(mouseComp.mouseEvents, scrollView.usesDominantWheelAxis))
                    {
                        int minChildX = INT_MAX;
                        int maxChildX = INT_MIN;
                        getHorizontalExtents(minChildX, maxChildX);

                        if (minChildX != INT_MAX)
                        {
                            const int scrollBoxMaxX = rectTransform.rect.topLeft.x + rectTransform.rect.size.x;
                            const int availableScrollSpaceLeft = std::max(0, rectTransform.rect.topLeft.x - minChildX);
                            const int availableScrollSpaceRight = std::max(0, maxChildX - scrollBoxMaxX);
                            const auto nextPosition = util::ApplyHorizontalScrollEvents(
                                availableScrollSpaceLeft,
                                availableScrollSpaceRight,
                                mouseComp.mouseEvents,
                                scrollView.usesDominantWheelAxis);
                            const auto totalScrollSpace = nextPosition.availableLeft + nextPosition.availableRight;
                            if (nextPosition.availableLeft == availableScrollSpaceLeft)
                            {
                                scrollView.horizontalScrollRemainder = 0.0;
                            }
                            const auto childTranslationX = util::GetHorizontalScrollTranslation(
                                availableScrollSpaceLeft,
                                nextPosition.availableLeft,
                                scrollView.horizontalScrollRemainder);
                            if (childTranslationX != 0)
                            {
                                util::TranslateChildren(entity, this, math::IntVec2(childTranslationX, 0));
                                scrollView.horizontalScrollAmount = util::GetHorizontalScrollAmountAfterTranslation(
                                    availableScrollSpaceLeft, childTranslationX, totalScrollSpace);
                                if (scrollView.horizontalScrollAmount == 0.0 ||
                                    scrollView.horizontalScrollAmount == 1.0)
                                {
                                    scrollView.horizontalScrollRemainder = 0.0;
                                }
                            }
                        }
                    }
                }

                if (horizontalScrolling)
                {
                    int minChildX = INT_MAX;
                    int maxChildX = INT_MIN;
                    getHorizontalExtents(minChildX, maxChildX);
                    const int scrollRange = minChildX != INT_MAX ? maxChildX - minChildX - rectTransform.rect.size.x : 0;
                    const double amount = scrollRange > 0
                        ? std::clamp(static_cast<double>(rectTransform.rect.topLeft.x - minChildX) / scrollRange, 0.0, 1.0)
                        : 0.0;
                    scrollView.onHorizontalScrollUpdated.Broadcast(&rectTransform, amount, scrollRange > 0);
                }
            }
        });
    }
}
