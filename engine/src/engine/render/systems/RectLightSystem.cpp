#include "RectLightSystem.h"

#include "engine/Application.h"
#include "engine/render/Renderer.h"
#include "engine/render/util/LightUtil.h"
#include "engine/render/LightTransform.h"
#include "engine/render/components/RectLightComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/systems/RootTransformSystem.h"
#include "engine/ecs/systems/TransformSystem.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/asset/texture/Texture.h"
#include "engine/geo/util/MeshUtil.h"
#include "engine/render/VertexBuffer.h"
#include "engine/render/IndexBuffer.h"
#include "engine/render/MaterialInstance.h"
#if SPARK_EDITOR
#include "engine/debug/Graphics.h"
#include "engine/render/LightDebugDraw.h"
#endif

namespace se::render::systems
{
    ecs::SystemDeclaration RectLightSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("RectLightSystem")
                .WithComponent<components::RectLightComponent>()
                .WithComponent<const ecs::components::TransformComponent>()
                .WithSingletonComponent<const camera::ActiveCameraComponent>()
                .WithDependency<ecs::systems::TransformSystem>()
                .WithDependency<ecs::systems::RootTransformSystem>();
    }

    void RectLightSystem::OnUpdate(const ecs::QueryResults& results)
    {
        auto renderer = Renderer::Get<Renderer>();

#if SPARK_EDITOR
        auto* editor = Application::Get()->GetEditor();
        if (editor->GetMode() == editor::EditorMode::Prefab)
        {
            return;
        }
#endif

        ecs::ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [renderer](const ecs::SystemUpdateData& updateData)
        {
            const auto* transforms = updateData.GetComponentArray<const ecs::components::TransformComponent>();
            auto* rectLights = updateData.GetComponentArray<components::RectLightComponent>();
            const auto& entities = updateData.GetEntities();
            for (size_t i = 0; i < entities.size(); ++i)
            {
                auto& component = rectLights[i];
                RectLight light = util::CreateRectLight(component, transforms[i]);

                if (light.castShadow)
                {
                    const uint64_t ownerId = entities[i];
                    if (!component.shadowMap || component.shadowMapOwner != ownerId)
                    {
                        component.shadowMapOwner = ownerId;
                        component.shadowMap = renderer->CreateFrameBuffer(asset::texture::Format::None, asset::texture::Format::Depth32, math::IntVec2(RectLightShadowSize));
                    }
                    light.shadowMap = component.shadowMap;
                    light.renderGroup = renderer->AllocRenderGroup(RenderStage::Shadows, 0);
                }

                renderer->AddRectLight(light);
            }
        });
    }

#if SPARK_EDITOR
    void RectLightSystem::OnRender(const ecs::QueryResults& results)
    {
        auto* editor = Application::Get()->GetEditor();
        if (editor->InGameMode())
        {
            return;
        }
        auto renderer = Renderer::Get<Renderer>();
        const auto updateMode = renderer->SupportsMultiThreadedRendering() ? ecs::UpdateMode::MultiThreaded : ecs::UpdateMode::SingleThreaded;
        ecs::ForEachArcheType(results, updateMode, false, [editor, renderer](const ecs::SystemUpdateData& updateData)
        {
            const auto* transforms = updateData.GetComponentArray<const ecs::components::TransformComponent>();
            auto* rectLights = updateData.GetComponentArray<components::RectLightComponent>();
            const auto* activeCamera = updateData.GetSingletonComponent<const camera::ActiveCameraComponent>();
            const auto& entities = updateData.GetEntities();
            for (size_t i = 0; i < entities.size(); ++i)
            {
                auto& component = rectLights[i];
                const auto frame = GetLightTransform(transforms[i].worldTransform);
                if (!component.vertBuffer)
                {
                    auto mesh = geo::util::CreateRectMesh({ -0.5f, -0.5f }, { 0.5f, 0.5f });
                    component.vertBuffer = renderer->CreateVertexBuffer(mesh);
                    component.indexBuffer = renderer->CreateIndexBuffer(mesh);
                    component.iconMaterial = std::make_shared<MaterialInstance>("/engine_assets/materials/M_BillboardPointlight.sass");
                    asset::AssetReference<asset::Texture> icon = "/engine_assets/textures/rect_light.sass";
                    component.iconMaterial->SetUniform("Texture", 1, &icon);
                }

                component.iconMaterial->SetUniform("uniform_color", 1, &component.color);
                component.iconMaterial->SetUniform("pos", 1, &frame.pos);
                component.iconMaterial->SetUniform("view", 1, &activeCamera->view);
                component.iconMaterial->SetUniform("proj", 1, &activeCamera->proj);

                renderer->Submit<commands::SubmitGeo>(editor->GetOffscreenRenderGroup(), component.iconMaterial, component.vertBuffer, component.indexBuffer, frame.pos);

                if (editor->GetSelectedEntity() == entities[i])
                {
                    DrawRectLightDebug(frame, component.range, component.width, component.height, component.barnDoorAngle, component.barnDoorLength);
                }
            }
        });
    }
#endif
}
