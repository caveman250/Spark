#pragma once

#include "engine/ecs/Signal.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/Layout.h"
#include "engine/ui/DesiredSizeCalculator.h"

namespace se::ui::components
{
    struct ScrollViewComponent : ecs::Component
    {
        SPARK_WIDGET_COMPONENT()

        ecs::Signal<const RectTransformComponent*, float> onScrolled = {};
        float scrollAmount = 0.f;
        // View rect, scroll amount and whether the content overflows. Sent every frame while scrolling horizontally.
        ecs::Signal<const RectTransformComponent*, double, bool> onHorizontalScrollUpdated = {};

        SPARK_MEMBER()
        double horizontalScrollAmount = 0.0;

        SPARK_MEMBER()
        double horizontalScrollRemainder = 0.0;

        SPARK_MEMBER()
        bool usesDominantWheelAxis = false;
    };
}

namespace se::ui
{
    template<>
    math::IntVec2 DesiredSizeCalculator::GetDesiredSize<components::ScrollViewComponent>(ecs::System* system,
                                                                       const ecs::Id&,
                                                                       components::RectTransformComponent& thisRect,
                                                                       const components::ScrollViewComponent* context);

    template<>
    void Layout::LayoutWidgetChildren<components::ScrollViewComponent>(ecs::World*,
                                                         ecs::System* system,
                                                         const ecs::Id& entity,
                                                         components::RectTransformComponent& rectTransform,
                                                         int layer,
                                                         components::ScrollViewComponent* treeView);
}
