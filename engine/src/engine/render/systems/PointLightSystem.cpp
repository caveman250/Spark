#include "PointLightSystem.h"

#include "engine/render/Renderer.h"
#include "engine/render/components/PointLightComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/geo/util/MeshUtil.h"
#include "engine/render/VertexBuffer.h"
#include "engine/render/IndexBuffer.h"
#include "engine/render/MaterialInstance.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/render/PointLightShadow.h"
#include "engine/asset/texture/Texture.h"
#if SPARK_EDITOR
#include "engine/render/LightDebugDraw.h"
#endif

namespace se::render::systems
{
    ecs::SystemDeclaration PointLightSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("PointLightSystem")
                .WithComponent<components::PointLightComponent>()
                .WithComponent<const ecs::components::TransformComponent>()
                .WithSingletonComponent<const camera::ActiveCameraComponent>();
    }

    void PointLightSystem::OnUpdate(const ecs::QueryResults& results)
    {
        auto renderer = Renderer::Get<Renderer>();

#if SPARK_EDITOR
        auto* editor = Application::Get()->GetEditor();
        if (editor->GetMode() == editor::EditorMode::Prefab)
        {
            PointLight light;
            light.pos = math::Vec3(-5, 5, 5);
            light.color = math::Vec3(1.f);
            light.power = 25.f;
            renderer->AddPointLight(light);
            light.pos = math::Vec3(5, 5, 5);
            renderer->AddPointLight(light);
            light.pos = math::Vec3(0, 5, -5);
            renderer->AddPointLight(light);
            return;
        }
#endif

        ecs::ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [renderer](const ecs::SystemUpdateData& updateData)
        {
            const auto* transforms = updateData.GetComponentArray<const ecs::components::TransformComponent>();
            auto* pointLights = updateData.GetComponentArray<components::PointLightComponent>();
            const auto& entities = updateData.GetEntities();
            for (size_t i = 0; i < entities.size(); ++i)
            {
                auto& pointLight = pointLights[i];
                PointLight light;
                light.pos = transforms[i].pos;
                light.color = pointLight.color;
                light.power = pointLight.power;
                light.castShadow = pointLight.castShadow;
                light.range = std::max(pointLight.range, PointLightShadowNearPlane + 0.01f);

                if (light.castShadow)
                {
                    const uint64_t ownerId = entities[i];
                    if (!pointLight.shadowMap || pointLight.shadowMapOwner != ownerId)
                    {
                        pointLight.shadowMapOwner = ownerId;
                        pointLight.shadowMap = asset::Texture::CreateCube(
                            PointLightShadowFaceSize,
                            asset::texture::Format::Depth32,
                            asset::texture::Usage::Read_RenderTarget);
                        pointLight.shadowFaceFrameBuffers = {};
                        for (size_t faceIndex = 0; faceIndex < PointLightShadowFaceCount; ++faceIndex)
                        {
                            pointLight.shadowFaceFrameBuffers[faceIndex] = renderer->CreateFrameBuffer(
                                asset::texture::Format::None,
                                asset::texture::Format::None,
                                math::IntVec2(PointLightShadowFaceSize),
                                pointLight.shadowMap,
                                faceIndex);
                        }
                    }
                    light.shadowMap = pointLight.shadowMap;

                    const math::Mat4 lightProj = math::Perspective(
                        math::Radians(90.f), 1.f, PointLightShadowNearPlane, light.range);
                    const math::Mat4 shadowProjection = GetPointLightShadowProjection(
                        lightProj, renderer->GetRenderAPIType() != RenderAPI::OpenGL);
                    for (size_t faceIndex = 0; faceIndex < PointLightShadowFaceCount; ++faceIndex)
                    {
                        const math::Vec3 direction = GetPointLightShadowFaceDirection(faceIndex);
                        const math::Mat4 lightView = math::LookAt(
                            light.pos, light.pos + direction, GetPointLightShadowFaceUp(faceIndex));
                        light.viewProj[faceIndex] = shadowProjection * lightView;
                        light.renderGroups[faceIndex] = renderer->AllocRenderGroup(RenderStage::Shadows, 0);
                        renderer->SetFrameBuffer(light.renderGroups[faceIndex], pointLight.shadowFaceFrameBuffers[faceIndex]);
                    }
                }

                renderer->AddPointLight(light);
            }
        });
    }
#if SPARK_EDITOR
    void PointLightSystem::OnRender(const ecs::QueryResults& results)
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
            auto* pointLights = updateData.GetComponentArray<components::PointLightComponent>();
            const auto* activeCamera = updateData.GetSingletonComponent<const camera::ActiveCameraComponent>();
            const auto& entities = updateData.GetEntities();
            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& transform = transforms[i];
                auto& pointLight = pointLights[i];
                if (!pointLight.vertBuffer)
                {
                    auto mesh = geo::util::CreateRectMesh({ -0.5f, -0.5f }, { 0.5f, 0.5f });
                    pointLight.vertBuffer = renderer->CreateVertexBuffer(mesh);
                    pointLight.indexBuffer = renderer->CreateIndexBuffer(mesh);
                    pointLight.iconMaterial = std::make_shared<MaterialInstance>("/engine_assets/materials/M_BillboardPointlight.sass");
                    asset::AssetReference<asset::Texture> pointLightIcon = "/engine_assets/textures/point_light.sass";
                    pointLight.iconMaterial->SetUniform("Texture", 1, &pointLightIcon);
                }

                pointLight.iconMaterial->SetUniform("uniform_color", 1, &pointLight.color);
                pointLight.iconMaterial->SetUniform("pos", 1, &transform.pos);
                pointLight.iconMaterial->SetUniform("view", 1, &activeCamera->view);
                pointLight.iconMaterial->SetUniform("proj", 1, &activeCamera->proj);

                renderer->Submit<commands::SubmitGeo>(editor->GetOffscreenRenderGroup(), pointLight.iconMaterial, pointLight.vertBuffer, pointLight.indexBuffer, transform.pos);

                if (editor->GetSelectedEntity() == entities[i])
                {
                    DrawPointLightDebug(transform.pos, pointLight.range);
                }
            }
        });
    }
#endif
}
