#include "spark.h"

#include "RootTransformSystem.h"
#include "TransformSystem.h"
#include "engine/profiling/Profiler.h"
#include "engine/ecs/components/RootComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/math/Mat4.h"

using namespace se;
using namespace se::ecs::components;

namespace se::ecs::systems
{
    SystemDeclaration RootTransformSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("RootTransformSystem")
                .WithComponent<TransformComponent>()
                .WithComponent<const RootComponent>()
                .WithDependency<TransformSystem>();
    }

    void RootTransformSystem::OnFixedUpdate(const QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("RootTransformSystem::OnFixedUpdate");
        OnUpdate(results);
    }

    void RootTransformSystem::OnSimulate(const QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("RootTransformSystem::OnSimulate");
        OnUpdate(results);
    }

    void RootTransformSystem::OnUpdate(const QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("RootTransformSystem::OnUpdate");

        ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [this](const ecs::SystemUpdateData& updateData)
        {
            const auto entities = updateData.GetEntities();
            auto* transform = updateData.GetComponentArray<TransformComponent>();

            util::ParallelForEachEntity(updateData, [this, &entities, &transform](const size_t i)
            {
                const auto& entity = entities[i];
                auto& trans = transform[i];
                trans.worldTransform = trans.transform;

                if (trans.worldTransform[3].x == std::numeric_limits<float>::max())
                {
                    // Uninitialized
                    return;
                }

                const HeirachyQueryDeclaration dec = HeirachyQueryDeclaration()
                    .WithComponent<TransformComponent>();

                RunRecursiveChildQuery(entity, dec, [&trans](const SystemUpdateData& updateData)
                {
                    auto* childTransform = updateData.GetComponentArray<TransformComponent>();
                    childTransform->worldTransform = trans.worldTransform * childTransform->transform;
                    if (childTransform->parent != &trans) [[unlikely]]
                    {
                        childTransform->parent = &trans;
                    }
                    return false;
                });
            });
        });
    }
}
