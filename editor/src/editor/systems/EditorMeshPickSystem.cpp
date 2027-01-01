#include "EditorMeshPickSystem.h"

#include "RotationGizmoSystem.h"
#include "TranslationGizmoSystem.h"
#include "editor/components/TransformGizmoComponent.h"
#include "editor/singleton_components/EditorPickComponent.h"
#include "editor/util/ViewportUtil.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/ecs/components/MeshComponent.h"
#include "engine/ecs/components/SkinnedMeshComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/geo/Plane.h"
#include "engine/input/InputComponent.h"
#include "engine/input/InputUtil.h"
#include "platform/IWindow.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/geo/Ray.h"
#include "engine/geo/util/CollisionUtil.h"
#include "engine/render/systems/MeshRenderSystem.h"

namespace se::editor::systems
{
    ecs::SystemDeclaration EditorMeshPickSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration()
            .WithComponent<ecs::components::TransformComponent>()
            .WithVariantComponent<ecs::components::MeshComponent, ecs::components::SkinnedMeshComponent>(ecs::ComponentMutability::Mutable)
            .WithSingletonComponent<const camera::ActiveCameraComponent>()
            .WithSingletonComponent<input::InputComponent>()
            .WithSingletonComponent<singleton_components::EditorPickComponent>()
            .WithDependency<render::systems::MeshRenderSystem>()
            .WithDependency<TranslationGizmoSystem>()
            .WithDependency<RotationGizmoSystem>();
    }

    void EditorMeshPickSystem::OnUpdate(const ecs::QueryResults& results)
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

            auto ray = util::GetEditorMouseRay(inputComp, cameraComp);

            std::visit([&](auto* meshes)
            {
                for (size_t i = 0; i < entities.size(); ++i)
                {
                    const auto& entity = entities[i];
                    if (editor->GetModeManager().IsEditingAsset() && *entity.scene != editor->GetModeManager().GetAssetScene())
                    {
                        continue;
                    }

                    auto& transform = transforms[i];
                    auto& mesh = meshes[i];

                    // uninitialized
                    if (!mesh.materialInstance)
                    {
                        continue;
                    }

                    if (IsEditorEntity(entity) || IsPrefabChild(entity))
                    {
                        continue;
                    }

                    auto hit = geo::util::RayCastOBB(ray, transform.obb);
                    if (hit.has_value())
                    {
                        input::InputUtil::ProcessMouseEvents(entity, inputComp, [entity, pickComp, hit](const input::MouseEvent& mouseEvent)
                        {
                            if (mouseEvent.button == input::MouseButton::Left)
                            {
                                if (mouseEvent.state == input::KeyState::Down)
                                {
                                    pickComp->results.push_back({entity, hit.value().intersectionPoint, false, true });
                                    return false;
                                }
                            }

                            return false;
                        });
                    }
                }
            }, updateData.GetVariantComponentArray<ecs::components::MeshComponent, ecs::components::SkinnedMeshComponent>());
        });
    }
}
