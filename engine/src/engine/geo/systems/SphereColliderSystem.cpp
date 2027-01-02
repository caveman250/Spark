#include "SphereColliderSystem.h"

#include "ResetCollisionSystem.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/systems/RootTransformSystem.h"
#include "engine/ecs/systems/TransformSystem.h"
#include "engine/geo/components/SphereColliderComponent.h"
#include "engine/geo/singleton_components/CollisionComponent.h"
#include "engine/geo/util/CollisionUtil.h"
#include "engine/net/singleton_components/NetworkSessionComponent.h"

namespace se::geo::systems
{
    ecs::SystemDeclaration SphereColliderSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("SphereColliderSystem")
                .WithComponent<const components::SphereColliderComponent>()
                .WithComponent<const ecs::components::TransformComponent>()
                .WithSingletonComponent<singleton_components::CollisionComponent>()
                .WithSingletonComponent<const net::singleton_components::NetworkSessionComponent>()
                .WithDependency<ResetCollisionSystem>()
                .WithDependency<ecs::systems::TransformSystem>()
                .WithDependency<ecs::systems::RootTransformSystem>();
    }

#if SPARK_EDITOR
    static void DrawSphere(const Sphere& sphere)
    {
        constexpr int Segments = 32;
        const math::Vec4 colour(0.f, 1.f, 0.5f, 1.f);
        const math::Vec3 axes[3] = { { 1.f, 0.f, 0.f }, { 0.f, 1.f, 0.f }, { 0.f, 0.f, 1.f } };
        for (int axis = 0; axis < 3; ++axis)
        {
            const auto getPoint = [&sphere, &u = axes[axis], &v = axes[(axis + 1) % 3]](const int segment)
            {
                const float angle = math::Radians(360.f * static_cast<float>(segment) / static_cast<float>(Segments));
                return sphere.center + (u * std::cos(angle) + v * std::sin(angle)) * (sphere.radius + 0.01f);
            };
            for (int i = 0; i < Segments; ++i)
            {
                debug::Graphics::Get().AddLine(getPoint(i), getPoint(i + 1), colour);
            }
        }
    }
#endif

    void SphereColliderSystem::OnSimulate(const ecs::QueryResults& results)
    {
        OnFixedUpdate(results);
    }

    void SphereColliderSystem::OnFixedUpdate(const ecs::QueryResults& results)
    {
        ecs::ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            const auto* transforms = updateData.GetComponentArray<const ecs::components::TransformComponent>();
            const auto* colliders = updateData.GetComponentArray<const components::SphereColliderComponent>();
            auto* collision = updateData.GetSingletonComponent<singleton_components::CollisionComponent>();
            const auto* session = updateData.GetSingletonComponent<const net::singleton_components::NetworkSessionComponent>();
            const auto& entities = updateData.GetEntities();
            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& collider = colliders[i];
                const auto sphere = Sphere::FromRadiusAndTransform(collider.radius, transforms[i].worldTransform, collider.center);

                util::AddCollider(*collision, session, updateData, entities[i], transforms[i], collider.pushable, {
                    .isStatic = !collider.dynamic,
                    .shape = singleton_components::ColliderShape::Sphere,
                    .obb = { .center = sphere.center, .extents = math::Vec3(sphere.radius) },
                    .sphere = sphere,
                    .channel = collider.collisionChannel.channel
                });
#if SPARK_EDITOR
                const auto* editor = Application::Get()->GetEditor();
                if (!editor->InGameMode() && editor->GetSelectedEntity() == entities[i])
                {
                    DrawSphere(sphere);
                }
#endif
            }
        });
    }
}
