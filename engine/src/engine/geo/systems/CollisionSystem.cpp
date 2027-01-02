#include "CollisionSystem.h"

#include "OBBColliderSystem.h"
#include "engine/geo/CollisionSettings.h"
#include "engine/geo/singleton_components/CollisionComponent.h"
#include "engine/geo/util/CollisionUtil.h"
#include "engine/net/singleton_components/NetworkSessionComponent.h"
#include "engine/net/util/SimulationUtil.h"

namespace se::geo::systems
{
    ecs::SystemDeclaration CollisionSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("CollisionSystem")
                .WithSingletonComponent<singleton_components::CollisionComponent>()
                .WithSingletonComponent<const net::singleton_components::NetworkSessionComponent>()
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
        const auto* session = results.updateData.GetSingletonComponent<const net::singleton_components::NetworkSessionComponent>();

        for (auto record = collision->colliders.begin(); record != collision->colliders.end(); ++record)
        {
            for (auto otherRecord = std::next(record); otherRecord != collision->colliders.end(); ++otherRecord)
            {
                auto& a = record->second;
                auto& b = otherRecord->second;
                if (!collisionSettings.matrix.Collides(a.channel, b.channel)) continue;

                if (const auto hit = net::util::SimulationUtil::TestRewound(session, record->first, a.obb, otherRecord->first, b.obb))
                {
                    if (!*hit) continue;
                }
                else
                {
                    if (!a.dynamic && !b.dynamic) continue;
                    if (!util::ResolveCollisionPair(a, b)) continue;
                }

                a.collisions.push_back(otherRecord->first);
                b.collisions.push_back(record->first);
            }
        }
    }
}
