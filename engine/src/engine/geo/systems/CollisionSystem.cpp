#include "CollisionSystem.h"

#include "OBBColliderSystem.h"
#include "engine/geo/CollisionSettings.h"
#include "engine/geo/singleton_components/CollisionComponent.h"
#include "engine/geo/util/CollisionUtil.h"

namespace se::geo::systems
{
    ecs::SystemDeclaration CollisionSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("CollisionSystem")
                .WithSingletonComponent<singleton_components::CollisionComponent>()
                .WithDependency<OBBColliderSystem>();
    }

    void CollisionSystem::OnSimulate(const ecs::QueryResults& results)
    {
        OnFixedUpdate(results);
    }

    void CollisionSystem::OnFixedUpdate(const ecs::QueryResults& results)
    {
        auto* collision = results.updateData.GetSingletonComponent<singleton_components::CollisionComponent>();
        const auto& collisionSettings = CollisionSettings::Get();

        for (auto record = collision->colliders.begin(); record != collision->colliders.end(); ++record)
        {
            for (auto otherRecord = std::next(record); otherRecord != collision->colliders.end(); ++otherRecord)
            {
                if (!record->second.dynamic && !otherRecord->second.dynamic)
                {
                    continue;
                }

                auto& a = record->second;
                auto& b = otherRecord->second;
                if (!collisionSettings.matrix.Collides(a.channel, b.channel)) continue;
                if (!util::ResolveCollisionPair(a, b)) continue;

                a.collisions.push_back(otherRecord->first);
                b.collisions.push_back(record->first);
            }
        }
    }
}
