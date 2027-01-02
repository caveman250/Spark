#include "PhysicsUtil.h"

#include "engine/ecs/System.h"
#include "engine/ecs/World.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/geo/singleton_components/CollisionComponent.h"
#include "engine/net/singleton_components/NetworkSessionComponent.h"
#include "engine/net/util/NetworkUtil.h"
#include "engine/net/util/SimulationUtil.h"
#include "engine/physics/components/RigidBodyComponent.h"
#include "engine/physics/singleton_components/PhysicsComponent.h"

namespace se::physics::util
{
    using components::RigidBodyComponent;
    using geo::singleton_components::ColliderRecord;

    static constexpr float SleepDelay = 0.5f;
    static constexpr float MinMass = 1e-3f;

    bool IsDynamic(const RigidBodyComponent& body)
    {
        return body.type == components::RigidBodyType::Dynamic;
    }

    bool IsAsleep(const RigidBodyComponent& body)
    {
        return body.sleepTime >= SleepDelay;
    }

    math::Vec3 GetInverseInertia(const RigidBodyComponent& body, const ColliderRecord& collider)
    {
        if (body.freezeRotation)
        {
            return {};
        }

        const float mass = std::max(body.mass, MinMass);
        if (collider.shape == geo::singleton_components::ColliderShape::Sphere)
        {
            const float radius = std::max(collider.sphere.radius, 1e-3f);
            return math::Vec3(1.f / (0.4f * mass * radius * radius));
        }

        const math::Vec3 squared = math::Max(collider.obb.extents * collider.obb.extents, math::Vec3(1e-6f));
        return { 3.f / (mass * (squared.y + squared.z)),
                 3.f / (mass * (squared.x + squared.z)),
                 3.f / (mass * (squared.x + squared.y)) };
    }

    math::Vec3 ApplyInverseInertia(const math::Vec3& inverseInertia, const ColliderRecord& collider, const math::Vec3& torque)
    {
        math::Vec3 result;
        for (size_t i = 0; i < 3; ++i)
        {
            const auto& axis = collider.obb.axes[i];
            result += axis * (math::Dot(axis, torque) * inverseInertia[i]);
        }
        return result;
    }

    static const ColliderRecord* FindDynamicCollider(ecs::World& world, const ecs::Id& entity)
    {
        if (!world.IsAlive(entity) || !world.HasComponent<RigidBodyComponent>(entity) ||
            !IsDynamic(*world.GetComponent<RigidBodyComponent>(entity)))
        {
            return nullptr;
        }
        const auto& colliders = world.GetSingletonComponent<geo::singleton_components::CollisionComponent>()->colliders;
        const auto collider = colliders.find(entity);
        return collider != colliders.end() ? &collider->second : nullptr;
    }

    void ApplyImpulse(ecs::World& world, const ecs::Id& entity, const math::Vec3& impulse, const math::Vec3& position)
    {
        const auto* collider = FindDynamicCollider(world, entity);
        if (!collider)
        {
            return;
        }

        const math::Vec3 offset = position - collider->obb.center;
        const auto* session = world.GetSingletonComponent<net::singleton_components::NetworkSessionComponent>();
        if (net::util::NetworkUtil::HasAuthority(session) ||
            net::util::SimulationUtil::PredictImpulse(world, { entity, impulse, offset }))
        {
            ApplyImpulseAtOffset(world, entity, impulse, offset);
        }
    }

    void ApplyImpulseAtOffset(ecs::World& world, const ecs::Id& entity, const math::Vec3& impulse, const math::Vec3& offset)
    {
        const auto* collider = FindDynamicCollider(world, entity);
        if (!collider)
        {
            return;
        }

        auto* body = world.GetComponent<RigidBodyComponent>(entity);
        body->linearVelocity += impulse / std::max(body->mass, MinMass);
        body->angularVelocity += ApplyInverseInertia(GetInverseInertia(*body, *collider), *collider, math::Cross(offset, impulse));
        body->sleepTime = 0.f;
    }

    void CaptureKinematicPositions(ecs::World& world)
    {
        auto& positions = world.GetSingletonComponent<singleton_components::PhysicsComponent>()->kinematicPositions;
        positions.clear();
        const auto declaration = ecs::SystemDeclaration()
            .WithComponent<const RigidBodyComponent>()
            .WithComponent<const ecs::components::TransformComponent>();
        world.RunQuery(declaration.componentUsage, declaration.variantComponentUsage, declaration.singletonComponentUsage,
                       [&positions](const ecs::QueryResults& results)
        {
            ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [&positions](const ecs::SystemUpdateData& updateData)
            {
                const auto& entities = updateData.GetEntities();
                const auto* bodies = updateData.GetComponentArray<const RigidBodyComponent>();
                const auto* transforms = updateData.GetComponentArray<const ecs::components::TransformComponent>();
                for (size_t i = 0; i < entities.size(); ++i)
                {
                    if (!IsDynamic(bodies[i]))
                    {
                        positions[entities[i].id] = transforms[i].pos;
                    }
                }
            });
        });
    }
}
