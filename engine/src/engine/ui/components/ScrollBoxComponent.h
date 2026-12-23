#pragma once

#include "engine/ecs/Component.h"

namespace se::ui::components
{
    struct RectTransformComponent;
    struct ScrollBoxComponent : ecs::Component
    {
        SPARK_WIDGET_COMPONENT()

        static constexpr bool DefaultVerticalScrolling = true;
        static constexpr bool DefaultHorizontalScrolling = false;

        SPARK_MEMBER(Serialized)
        bool verticalScrolling = DefaultVerticalScrolling;

        SPARK_MEMBER(Serialized)
        bool horizontalScrolling = DefaultHorizontalScrolling;
    };
}