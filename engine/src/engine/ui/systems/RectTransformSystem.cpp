#include "RectTransformSystem.h"

#include "engine/profiling/Profiler.h"

#include "RootRectTransformSystem.h"
#include "Widgets.generated.h"
#include "engine/Application.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/ui/components/ScrollBoxComponent.h"
#include "engine/ui/util/RectTransformUtil.h"

using namespace se;
using namespace se::ecs::components;

namespace se::ui::systems
{
    ecs::SystemDeclaration RectTransformSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("RectTransformSystem")
                    .WithComponent<ui::components::RectTransformComponent>()
                    .WithVariantComponent<SPARK_WIDGET_TYPES_WITH_NULLTYPE>(ecs::ComponentMutability::Mutable)
                    .WithHeirachyQuery<const components::ScrollBoxComponent>()
                    .WithHeirachyQuery<components::WidgetComponent>()
                    .WithDependency<RootRectTransformSystem>();
    }

    void RectTransformSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("RectTransformSystem::OnUpdate");
        auto world = Application::Get()->GetWorld();

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [this, world](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            auto* transform = updateData.GetComponentArray<components::RectTransformComponent>();

            std::vector<size_t> dirty;
            for (size_t i = 0; i < entities.size(); ++i)
            {
                if (transform[i].needsLayout && world->HasComponent<ParentComponent>(entities[i]))
                {
                    dirty.push_back(i);
                }
            }

            if (dirty.empty())
            {
                return;
            }

            std::visit([this, &dirty, &entities, world, transform](auto&& value)
            {
                ecs::util::ParallelForEachIndex(dirty.size(),
                [this, world, &dirty, &entities, transform, value](size_t dirtyIndex)
                {
                    const auto i = dirty[dirtyIndex];
                    auto& trans = transform[i];

                    // Laying out another entity may have already handled this one.
                    if (trans.needsLayout)
                    {
                        Layout::LayoutWidgetChildren(world, this, entities[i], trans, trans.layer, value + i);
                        trans.needsLayout = false;
                    }
                });
            }, updateData.GetVariantComponentArray<SPARK_WIDGET_TYPES_WITH_NULLTYPE>());
        });
    }
}
