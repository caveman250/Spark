#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/math/math.h"
#include "engine/ui/DesiredSizeCalculator.h"
#include "engine/ui/Layout.h"

namespace se::editor::ui::profiler::components
{
    struct ProfilerGraphComponent : ecs::Component
    {
        SPARK_WIDGET_COMPONENT(EditorOnly)

        float desiredWidth = 0.f;
        float spacing = 2.f;
        float paddingBottom = 6.f;
    };
}

namespace se::ui
{
    template<>
    math::IntVec2 DesiredSizeCalculator::GetDesiredSize<se::editor::ui::profiler::components::ProfilerGraphComponent>(
        ecs::System* system,
        const ecs::Id& entity,
        components::RectTransformComponent& thisRect,
        const se::editor::ui::profiler::components::ProfilerGraphComponent* context);

    template<>
    void Layout::LayoutWidgetChildren<se::editor::ui::profiler::components::ProfilerGraphComponent>(
        ecs::World* world,
        ecs::System* system,
        const ecs::Id& entity,
        components::RectTransformComponent& rectTransform,
        int layer,
        se::editor::ui::profiler::components::ProfilerGraphComponent* profilerGraph);
}