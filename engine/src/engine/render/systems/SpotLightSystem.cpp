#include "SpotLightSystem.h"

#include "engine/Application.h"
#include "engine/render/Renderer.h"
#include "engine/render/LightTransform.h"
#include "engine/render/components/SpotLightComponent.h"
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
    ecs::SystemDeclaration SpotLightSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("SpotLightSystem")
                .WithComponent<components::SpotLightComponent>()
                .WithComponent<const ecs::components::TransformComponent>()
                .WithSingletonComponent<const camera::ActiveCameraComponent>()
                .WithDependency<ecs::systems::TransformSystem>()
                .WithDependency<ecs::systems::RootTransformSystem>();
    }

    void SpotLightSystem::OnUpdate(const ecs::QueryResults& results)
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
            auto* spotLights = updateData.GetComponentArray<components::SpotLightComponent>();
            const auto& entities = updateData.GetEntities();
            for (size_t i = 0; i < entities.size(); ++i)
            {
                auto& component = spotLights[i];
                const auto frame = GetLightTransform(transforms[i].worldTransform);

                // Keep the cone a valid perspective frustum, with a non-empty falloff between the two angles
                const float outerAngle = std::clamp(component.outerAngle, 1.f, 89.f);
                const float innerAngle = std::clamp(component.innerAngle, 0.f, outerAngle - 0.5f);

                SpotLight light;
                light.pos = frame.pos;
                light.dir = frame.forward;
                light.color = component.color;
                light.power = component.power;
                light.range = std::max(component.range, SpotLightShadowNearPlane + 0.01f);
                light.cosInner = std::cos(math::Radians(innerAngle));
                light.cosOuter = std::cos(math::Radians(outerAngle));
                light.castShadow = component.castShadow;

                const float fov = math::Radians(outerAngle * 2.f);
                light.viewProj = math::Perspective(fov, 1.f, SpotLightShadowNearPlane, light.range) * GetLightView(frame.pos, frame.forward);
                light.shadowParams = { 2.f * std::tan(fov * 0.5f) / SpotLightShadowSize, SpotLightShadowNearPlane, light.range };

                if (light.castShadow)
                {
                    const uint64_t ownerId = entities[i];
                    if (!component.shadowMap || component.shadowMapOwner != ownerId)
                    {
                        component.shadowMapOwner = ownerId;
                        component.shadowMap = renderer->CreateFrameBuffer(asset::texture::Format::None, asset::texture::Format::Depth16, math::IntVec2(SpotLightShadowSize));
                    }
                    light.shadowMap = component.shadowMap;
                    light.renderGroup = renderer->AllocRenderGroup(RenderStage::Shadows, 0);
                }

                renderer->AddSpotLight(light);
            }
        });
    }

#if SPARK_EDITOR
    void SpotLightSystem::OnRender(const ecs::QueryResults& results)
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
            auto* spotLights = updateData.GetComponentArray<components::SpotLightComponent>();
            const auto* activeCamera = updateData.GetSingletonComponent<const camera::ActiveCameraComponent>();
            const auto& entities = updateData.GetEntities();
            for (size_t i = 0; i < entities.size(); ++i)
            {
                auto& component = spotLights[i];
                const auto frame = GetLightTransform(transforms[i].worldTransform);
                if (!component.vertBuffer)
                {
                    auto mesh = geo::util::CreateRectMesh({ -0.5f, -0.5f }, { 0.5f, 0.5f });
                    component.vertBuffer = renderer->CreateVertexBuffer(mesh);
                    component.indexBuffer = renderer->CreateIndexBuffer(mesh);
                    component.iconMaterial = std::make_shared<MaterialInstance>("/engine_assets/materials/M_BillboardPointlight.sass");
                    asset::AssetReference<asset::Texture> icon = "/engine_assets/textures/spot_light.sass";
                    component.iconMaterial->SetUniform("Texture", 1, &icon);
                }

                component.iconMaterial->SetUniform("uniform_color", 1, &component.color);
                component.iconMaterial->SetUniform("pos", 1, &frame.pos);
                component.iconMaterial->SetUniform("view", 1, &activeCamera->view);
                component.iconMaterial->SetUniform("proj", 1, &activeCamera->proj);

                renderer->Submit<commands::SubmitGeo>(editor->GetOffscreenRenderGroup(), component.iconMaterial, component.vertBuffer, component.indexBuffer, frame.pos);

                if (editor->GetSelectedEntity() == entities[i])
                {
                    DrawSpotLightDebug(frame, component.range, component.innerAngle, component.outerAngle);
                }
            }
        });
    }
#endif
}
