#include <Widgets.generated.h>
#include "editor/ui/profiler/components/ProfilerGraphComponent.h"

#include "engine/ui/components/VerticalBoxComponent.h"
#include "engine/Application.h"
#include "platform/IWindow.h"

#include <algorithm>

namespace se::ui
{
    template<>
    math::IntVec2 DesiredSizeCalculator::GetDesiredSize<se::editor::ui::profiler::components::ProfilerGraphComponent>(
        ecs::System* system,
        const ecs::Id& entity,
        components::RectTransformComponent& thisRect,
        const se::editor::ui::profiler::components::ProfilerGraphComponent* context)
    {
        components::VerticalBoxComponent verticalBox;
        verticalBox.spacing = context->spacing;
        verticalBox.paddingBottom = context->paddingBottom;
        auto desiredSize = GetVerticalBoxChildrenDesiredSize(system, entity, thisRect, &verticalBox);
        const auto window = Application::Get()->GetWindow();
        desiredSize.x = std::max(desiredSize.x,
                                 static_cast<int>(context->desiredWidth * window->GetContentScale()));
        return desiredSize;
    }

    template<>
    void Layout::LayoutWidgetChildren<se::editor::ui::profiler::components::ProfilerGraphComponent>(
        ecs::World* world,
        ecs::System* system,
        const ecs::Id& entity,
        components::RectTransformComponent& rectTransform,
        const int layer,
        se::editor::ui::profiler::components::ProfilerGraphComponent* profilerGraph)
    {
        components::VerticalBoxComponent verticalBox;
        verticalBox.spacing = profilerGraph->spacing;
        verticalBox.paddingBottom = profilerGraph->paddingBottom;
        LayoutWidgetChildren(world, system, entity, rectTransform, layer, &verticalBox);
    }
}