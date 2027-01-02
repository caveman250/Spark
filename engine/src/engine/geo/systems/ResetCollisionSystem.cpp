#include "ResetCollisionSystem.h"

#include "engine/render/Renderer.h"
#include "engine/geo/singleton_components/CollisionComponent.h"

namespace se::geo::systems
{
    ecs::SystemDeclaration ResetCollisionSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("ResetCollisionSystem")
                .WithSingletonComponent<singleton_components::CollisionComponent>();
    }

    void ResetCollisionSystem::OnSimulate(const ecs::QueryResults& results)
    {
        OnFixedUpdate(results);
    }

    void ResetCollisionSystem::OnFixedUpdate(const ecs::QueryResults& results)
    {
        auto* collision = results.updateData.GetSingletonComponent<singleton_components::CollisionComponent>();
        collision->pairs.clear();
        collision->colliders.clear();
    }
}
