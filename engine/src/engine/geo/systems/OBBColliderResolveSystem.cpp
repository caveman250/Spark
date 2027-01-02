#include "OBBColliderResolveSystem.h"

#include "CollisionSystem.h"
#include "ResetCollisionSystem.h"
#include "engine/render/Renderer.h"
#include "engine/render/components/DirLightComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/ecs/Signal.h"
#include "engine/geo/components/OBBColliderComponent.h"
#include "engine/geo/singleton_components/CollisionComponent.h"

namespace se::geo::systems
{
    ecs::SystemDeclaration OBBColliderResolveSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("OBBColliderResolveSystem")
                .WithComponent<components::OBBColliderComponent>()
                .WithComponent<ecs::components::TransformComponent>()
                .WithSingletonComponent<singleton_components::CollisionComponent>()
                .WithDependency<CollisionSystem>();
    }

    void OBBColliderResolveSystem::OnSimulate(const ecs::QueryResults& results)
    {
        OnFixedUpdate(results);
    }

    void OBBColliderResolveSystem::OnFixedUpdate(const ecs::QueryResults& results)
    {
        ecs::ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            auto* obbs = updateData.GetComponentArray<components::OBBColliderComponent>();
            auto* transforms = updateData.GetComponentArray<ecs::components::TransformComponent>();
            auto* collisionComp = updateData.GetSingletonComponent<singleton_components::CollisionComponent>();
            const auto& entities = updateData.GetEntities();
            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                auto& obb = obbs[i];
                auto& transform = transforms[i];

                const auto& collider = collisionComp->colliders.at(entity);
                transform.pos = collider.pos;
                if (updateData.IsReplay())
                {
                    continue;
                }
                for (const auto& collision : collider.collisions)
                {
                    obb.onCollisionEnter.Broadcast(entity, collision);
                }
            }
        });
    }
}
