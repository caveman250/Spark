#pragma once

#include "engine/ecs/Component.h"
#include "engine/math/math.h"

namespace se::ui::components
{
    struct SslHighlightComponent : ecs::Component
    {
        SPARK_COMPONENT()

        uint32_t highlightedRevision = 0;
        math::Vec3 textColour = { 0.85f, 0.85f, 0.85f };
        math::Vec3 keywordColour = { 0.34f, 0.61f, 0.84f };
        math::Vec3 typeColour = { 0.31f, 0.79f, 0.69f };
        math::Vec3 functionColour = { 0.86f, 0.86f, 0.67f };
        math::Vec3 numberColour = { 0.71f, 0.81f, 0.66f };
        math::Vec3 directiveColour = { 0.77f, 0.53f, 0.75f };
    };
}
