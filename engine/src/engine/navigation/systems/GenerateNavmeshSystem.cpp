#include "GenerateNavmeshSystem.h"

#include "spark.h"
#include "engine/profiling/Profiler.h"
#include "engine/Application.h"
#include "engine/ecs/components/MeshComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/systems/RootTransformSystem.h"
#include "engine/ecs/util/MeshUtil.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/geo/components/OBBColliderComponent.h"
#include "engine/geo/components/SphereColliderComponent.h"
#include "engine/math/Mat4.h"
#include "engine/navigation/RecastNavMesh.h"
#include "engine/navigation/singleton_components/NavMeshComponent.h"

using namespace se;
using namespace se::ecs::components;

namespace se::navigation::systems
{
    ecs::SystemDeclaration GenerateNavmeshSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("GenerateNavmeshSystem")
                .WithComponent<const TransformComponent>()
                .WithVariantComponent<const geo::components::OBBColliderComponent, const geo::components::SphereColliderComponent>(ecs::ComponentMutability::Immutable)
                .WithSingletonComponent<singleton_components::NavMeshComponent>()
                .WithDependency<ecs::systems::RootTransformSystem>();
    }

    void GenerateNavmeshSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("GenerateNavmeshSystem::OnUpdate");

        std::vector<geo::OBB> obbs = {};
        auto* navMesh = results.updateData.GetSingletonComponent<singleton_components::NavMeshComponent>();

        ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [&obbs](const ecs::SystemUpdateData& updateData)
        {
            const auto* transforms = updateData.GetComponentArray<const TransformComponent>();
            const auto colliders = updateData.GetVariantComponentArray<const geo::components::OBBColliderComponent, const geo::components::SphereColliderComponent>();

            std::visit([&obbs, &updateData, transforms](const auto* components)
            {
                for (size_t i = 0; i < updateData.GetEntities().size(); ++i)
                {
                    const auto& collider = components[i];
                    if (collider.dynamic)
                    {
                        continue;
                    }
                    if constexpr (std::is_same_v<std::decay_t<decltype(collider)>, geo::components::OBBColliderComponent>)
                    {
                        obbs.push_back(geo::OBB::FromExtentsAndTransform(collider.extents, transforms[i].worldTransform, collider.center));
                    }
                    else
                    {
                        const auto sphere = geo::Sphere::FromRadiusAndTransform(collider.radius, transforms[i].worldTransform, collider.center);
                        obbs.push_back({ .center = sphere.center, .extents = math::Vec3(sphere.radius) });
                    }
                }
            }, colliders);
        });

        if (!navMesh->navMesh)
        {
            navMesh->navMesh = util::BuildNavMeshFromOBBs(obbs);
        }
    }
}
