#include "EditorRectLightPickSystem.h"
#include "EditorMeshPickSystem.h"
#include "RotationGizmoSystem.h"
#include "TranslationGizmoSystem.h"
#include "editor/singleton_components/EditorPickComponent.h"
#include "editor/util/ViewportUtil.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/geo/Plane.h"
#include "engine/geo/Ray.h"
#include "engine/geo/util/CollisionUtil.h"
#include "engine/input/InputComponent.h"
#include "engine/input/InputUtil.h"
#include "engine/render/LightTransform.h"
#include "engine/render/components/RectLightComponent.h"

namespace se::editor::systems
{
    ecs::SystemDeclaration EditorRectLightPickSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration()
            .WithComponent<ecs::components::TransformComponent>()
            .WithComponent<render::components::RectLightComponent>()
            .WithSingletonComponent<const camera::ActiveCameraComponent>()
            .WithSingletonComponent<input::InputComponent>()
            .WithSingletonComponent<singleton_components::EditorPickComponent>()
            .WithDependency<TranslationGizmoSystem>()
            .WithDependency<RotationGizmoSystem>();
    }

    void EditorRectLightPickSystem::OnUpdate(const ecs::QueryResults& results)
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
            auto* transforms = updateData.GetComponentArray<ecs::components::TransformComponent>();
            auto* lights = updateData.GetComponentArray<render::components::RectLightComponent>();

            auto ray = util::GetEditorMouseRay(inputComp, cameraComp);

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                if (editor->GetModeManager().IsEditingAsset() && *entity.scene != editor->GetModeManager().GetAssetScene())
                {
                    continue;
                }

                auto& transform = transforms[i];
                auto& light = lights[i];

                // uninitialized
                if (!light.iconMaterial)
                {
                    continue;
                }

                if (IsEditorEntity(entity) || IsPrefabChild(entity))
                {
                    continue;
                }

                // World position, to match where the icon is drawn for parented lights
                const math::Vec3 position = render::GetLightTransform(transform.worldTransform).pos;

                geo::Plane plane = {
                    .normal = math::Normalized(position - cameraComp->pos),
                    .center = position
                };

                auto hit = geo::util::RayCastPlane(ray, plane);
                if (hit.has_value() && math::Magnitude(hit.value().intersectionPoint - position) < 0.5f)
                {
                    input::InputUtil::ProcessMouseEvents(entity, inputComp, [entity, pickComp, hit](const input::MouseEvent& mouseEvent)
                    {
                        if (mouseEvent.button == input::MouseButton::Left)
                        {
                            if (mouseEvent.state == input::KeyState::Down)
                            {
                                pickComp->results.push_back({entity, hit.value().intersectionPoint });
                                return false;
                            }
                        }

                        return false;
                    });
                }
            }
        });
    }
}
