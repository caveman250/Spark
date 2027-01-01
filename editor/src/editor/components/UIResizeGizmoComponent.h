#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/ecs/Signal.h"
#include "engine/math/math.h"

namespace se::editor::components
{
    struct UIResizeGizmoComponent : ecs::Component
    {
        SPARK_COMPONENT(EditorOnly)

        static constexpr int LowestPriority = 2;

        math::IntVec2 direction = {};
        math::IntVec2 pressPosition = {};
        int priority = 0;
        bool hovered = false;
        bool mouseDown = false;
        bool wasMouseDown = false;
        ecs::Signal<math::IntVec2> onResize = {};
        ecs::Signal<> onFinishResize = {};
    };
}
