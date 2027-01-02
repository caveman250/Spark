#include "EditorColliderPickSystem.h"

#include "RotationGizmoSystem.h"
#include "TranslationGizmoSystem.h"
#include "editor/singleton_components/EditorPickComponent.h"
#include "editor/util/ViewportUtil.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/ecs/components/ParentComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/geo/components/OBBColliderComponent.h"
#include "engine/geo/components/SphereColliderComponent.h"
#include "engine/geo/util/CollisionUtil.h"
#include "engine/input/InputComponent.h"
#include "engine/input/InputUtil.h"

namespace se::editor::systems
{
    ecs::SystemDeclaration EditorColliderPickSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration()
            .WithComponent<const ecs::components::TransformComponent>()
            .WithComponent<const ecs::components::ParentComponent>()
            .WithVariantComponent<const geo::components::OBBColliderComponent, const geo::components::SphereColliderComponent>(ecs::ComponentMutability::Immutable)
            .WithSingletonComponent<const camera::ActiveCameraComponent>()
            .WithSingletonComponent<input::InputComponent>()
            .WithSingletonComponent<singleton_components::EditorPickComponent>()
            .WithDependency<TranslationGizmoSystem>()
            .WithDependency<RotationGizmoSystem>();
    }

    static std::optional<geo::util::RayCastHit> RayCast(const geo::Ray& ray,
                                                        const ecs::components::TransformComponent& transform,
                                                        const geo::components::OBBColliderComponent& collider)
    {
        return geo::util::RayCastOBB(ray, geo::OBB::FromExtentsAndTransform(collider.extents, transform.worldTransform, collider.center));
    }

    static std::optional<geo::util::RayCastHit> RayCast(const geo::Ray& ray,
                                                        const ecs::components::TransformComponent& transform,
                                                        const geo::components::SphereColliderComponent& collider)
    {
        return geo::util::RayCastSphere(ray, geo::Sphere::FromRadiusAndTransform(collider.radius, transform.worldTransform, collider.center));
    }

    void EditorColliderPickSystem::OnUpdate(const ecs::QueryResults& results)
    {
        auto editor = Application::Get()->GetEditor();
        if (editor->InGameMode())
        {
            return;
        }

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [editor](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            auto cameraComp = updateData.GetSingletonComponent<const camera::ActiveCameraComponent>();
            auto inputComp = updateData.GetSingletonComponent<input::InputComponent>();
            auto pickComp = updateData.GetSingletonComponent<singleton_components::EditorPickComponent>();
            const auto* transforms = updateData.GetComponentArray<const ecs::components::TransformComponent>();
            const auto colliders = updateData.GetVariantComponentArray<const geo::components::OBBColliderComponent, const geo::components::SphereColliderComponent>();

            auto ray = util::GetEditorMouseRay(inputComp, cameraComp);

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                if (editor->GetModeManager().IsEditingAsset() && *entity.scene != editor->GetModeManager().GetAssetScene())
                {
                    continue;
                }

                if (IsEditorEntity(entity) || IsPrefabChild(entity))
                {
                    continue;
                }

                auto hit = std::visit([&ray, transforms, i](const auto* components) { return RayCast(ray, transforms[i], components[i]); }, colliders);
                if (hit.has_value())
                {
                    input::InputUtil::ProcessMouseEvents(entity, inputComp, [entity, pickComp, hit](const input::MouseEvent& mouseEvent)
                    {
                        if (mouseEvent.button == input::MouseButton::Left && mouseEvent.state == input::KeyState::Down)
                        {
                            pickComp->results.push_back({entity, hit.value().intersectionPoint, false, false, true });
                        }

                        return false;
                    });
                }
            }
        });
    }
}
