#include "CollisionSystem.h"

#include "engine/geo/singleton_components/CollisionComponent.h"
#include "engine/geo/util/CollisionUtil.h"
#include "engine/physics/systems/PhysicsSystem.h"

namespace se::geo::systems
{
    ecs::SystemDeclaration CollisionSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("CollisionSystem")
                .WithSingletonComponent<singleton_components::CollisionComponent>()
                .WithDependency<physics::systems::PhysicsSystem>();
    }

    void CollisionSystem::OnSimulate(const ecs::QueryResults& results)
    {
        OnFixedUpdate(results);
    }

    void CollisionSystem::OnFixedUpdate(const ecs::QueryResults& results)
    {
        auto* collision = results.updateData.GetSingletonComponent<singleton_components::CollisionComponent>();
        const bool isSimulating = results.updateData.GetPass().isSimulating;
        for (const auto& pair : collision->pairs)
        {
            auto& a = *pair.a;
            auto& b = *pair.b;
            if ((!a.dynamic && !b.dynamic) || util::IsPhysicsPair(a, b) || !util::ResolveCollisionPair(a, b))
            {
                continue;
            }
            if (!results.updateData.IsReplay())
            {
                util::AddCollision(*collision, pair);
            }
        }

        if (!isSimulating)
        {
            collision->previousContacts = std::exchange(collision->contacts, {});
        }
    }
}
