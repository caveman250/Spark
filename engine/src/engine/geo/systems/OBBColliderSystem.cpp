#include "OBBColliderSystem.h"

#include "ResetCollisionSystem.h"
#include "engine/render/Renderer.h"
#include "engine/render/components/DirLightComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/ecs/systems/RootTransformSystem.h"
#include "engine/ecs/systems/TransformSystem.h"
#include "engine/geo/components/OBBColliderComponent.h"
#include "engine/geo/singleton_components/CollisionComponent.h"
#include "engine/net/singleton_components/NetworkSessionComponent.h"
#include "engine/net/util/NetworkUtil.h"
#include "engine/net/util/SimulationUtil.h"

namespace se::geo::systems
{
    ecs::SystemDeclaration OBBColliderSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("OBBColliderSystem")
                .WithComponent<components::OBBColliderComponent>()
                .WithComponent<const ecs::components::TransformComponent>()
                .WithSingletonComponent<singleton_components::CollisionComponent>()
                .WithSingletonComponent<const net::singleton_components::NetworkSessionComponent>()
                .WithDependency<ResetCollisionSystem>()
                .WithDependency<ecs::systems::TransformSystem>()
                .WithDependency<ecs::systems::RootTransformSystem>();
    }

    void OBBColliderSystem::OnSimulate(const ecs::QueryResults& results)
    {
        OnFixedUpdate(results);
    }

    void OBBColliderSystem::OnFixedUpdate(const ecs::QueryResults& results)
    {
        ecs::ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            const auto* transforms = updateData.GetComponentArray<const ecs::components::TransformComponent>();
            const auto* colliders = updateData.GetComponentArray<components::OBBColliderComponent>();
            auto* collisionComp = updateData.GetSingletonComponent<singleton_components::CollisionComponent>();
            const auto& entities = updateData.GetEntities();
            const auto* session = updateData.GetSingletonComponent<const net::singleton_components::NetworkSessionComponent>();
            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                const auto& transform = transforms[i];
                const auto& collider = colliders[i];

                OBB obb = OBB::FromExtentsAndTransform(collider.extents, transform.worldTransform, collider.center);

                const math::Mat4 parentWorldTransform = transform.parent
                    ? transform.parent->worldTransform
                    : math::Mat4(1.f);

                // What a simulation step does not move is only an obstacle to it, as it will not be rewound.
                const bool dynamic = collider.dynamic &&
                    (!updateData.GetPass().isSimulating || net::util::NetworkUtil::HasAuthority(session, updateData, entity) ||
                     (collider.pushable && net::util::SimulationUtil::CanPush(session, updateData, entity)));

                collisionComp->mutex.lock();
                collisionComp->colliders[entity] = singleton_components::ColliderRecord{
                    dynamic,
                    obb,
                    transform.pos,
                    transform.worldTransform,
                    parentWorldTransform,
                    collider.collisionChannel.channel
                };
                collisionComp->mutex.unlock();
#if SPARK_EDITOR
                auto* editor = Application::Get()->GetEditor();
                if (editor->InGameMode())
                {
                    continue;
                }

                if (editor->GetSelectedEntity() == entity)
                {
                    auto& dg = debug::Graphics::Get();
                    const math::Vec4 colour = math::Vec4(0.f, 1.f, 0.5f, 1.f);

                    math::Vec3 extX = (obb.axes[0] * obb.extents.x) + math::Vec3(0.01f, 0.f, 0.f);
                    math::Vec3 extY = (obb.axes[1] * obb.extents.y) + math::Vec3(0.f, 0.01f, 0.f);
                    math::Vec3 extZ = (obb.axes[2] * obb.extents.z) + math::Vec3(0.f, 0.f, 0.01f);

                    math::Vec3 c[8] = {
                        obb.center - extX - extY - extZ,
                        obb.center + extX - extY - extZ,
                        obb.center + extX - extY + extZ,
                        obb.center - extX - extY + extZ,
                        obb.center - extX + extY - extZ,
                        obb.center + extX + extY - extZ,
                        obb.center + extX + extY + extZ,
                        obb.center - extX + extY + extZ
                    };

                    dg.AddLine(c[0], c[1], colour);
                    dg.AddLine(c[1], c[2], colour);
                    dg.AddLine(c[2], c[3], colour);
                    dg.AddLine(c[3], c[0], colour);

                    dg.AddLine(c[4], c[5], colour);
                    dg.AddLine(c[5], c[6], colour);
                    dg.AddLine(c[6], c[7], colour);
                    dg.AddLine(c[7], c[4], colour);

                    dg.AddLine(c[0], c[4], colour);
                    dg.AddLine(c[1], c[5], colour);
                    dg.AddLine(c[2], c[6], colour);
                    dg.AddLine(c[3], c[7], colour);
                }
#endif
            }
        });
    }
}
