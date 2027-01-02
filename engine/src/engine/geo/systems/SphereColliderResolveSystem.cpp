#include "SphereColliderResolveSystem.h"

#include "CollisionSystem.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/Signal.h"
#include "engine/geo/components/SphereColliderComponent.h"
#include "engine/geo/singleton_components/CollisionComponent.h"

namespace se::geo::systems
{
    ecs::SystemDeclaration SphereColliderResolveSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("SphereColliderResolveSystem")
                .WithComponent<components::SphereColliderComponent>()
                .WithComponent<ecs::components::TransformComponent>()
                .WithSingletonComponent<singleton_components::CollisionComponent>()
                .WithDependency<CollisionSystem>();
    }

    void SphereColliderResolveSystem::OnSimulate(const ecs::QueryResults& results)
    {
        OnFixedUpdate(results);
    }

    void SphereColliderResolveSystem::OnFixedUpdate(const ecs::QueryResults& results)
    {
        ecs::ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            auto* colliders = updateData.GetComponentArray<components::SphereColliderComponent>();
            auto* transforms = updateData.GetComponentArray<ecs::components::TransformComponent>();
            auto* collisionComp = updateData.GetSingletonComponent<singleton_components::CollisionComponent>();
            const auto& entities = updateData.GetEntities();
            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                auto& sphere = colliders[i];
                auto& transform = transforms[i];

                const auto& collider = collisionComp->colliders.at(entity);
                transform.pos = collider.pos;
                if (updateData.IsReplay())
                {
                    continue;
                }
                for (const auto& collision : collider.entered)
                {
                    sphere.onCollisionEnter.Broadcast(entity, collision);
                }
            }
        });
    }
}
