#include "spark.h"

#include "ShadowRenderSystem.h"

#include "MeshRenderSystem.h"
#include "MeshUpdateSystem.h"
#include "engine/Application.h"
#include "engine/asset/AssetManager.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/ecs/components/MeshComponent.h"
#include "engine/ecs/components/SkinnedMeshComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/Renderer.h"
#include "engine/render/singleton_components/MeshRenderComponent.h"

using namespace se;
using namespace se::ecs::components;

namespace
{
    void SubmitShadowCasters(render::Renderer* renderer,
                             const ecs::QueryResults& results,
                             const ecs::UpdateMode updateMode,
                             const size_t materialIndex,
                             const size_t renderGroup,
                             const math::Mat4& lightView,
                             const math::Mat4& lightProj)
    {
        ecs::ForEachArcheType(results, updateMode, false, [renderer, materialIndex, renderGroup, &lightView, &lightProj](const ecs::SystemUpdateData& updateData)
        {
            const auto* transforms = updateData.GetComponentArray<const TransformComponent>();
            const auto& entities = updateData.GetEntities();
            std::visit([&](auto* meshes)
            {
                constexpr bool skinned = std::is_same_v<std::remove_pointer_t<decltype(meshes)>, SkinnedMeshComponent>;

                for (size_t i = 0; i < entities.size(); ++i)
                {
                    const auto& transform = transforms[i];
                    auto& meshComp = meshes[i];

#if SPARK_EDITOR
                    if (*entities[i].scene == Application::Get()->GetEditor()->GetEditorScene())
                    {
                        continue;
                    }
#endif

                    if (!meshComp.visible || !meshComp.vertexBuffer || !meshComp.indexBuffer)
                    {
                        continue;
                    }

                    if (meshComp.shadowMaterialInstances.size() <= materialIndex)
                    {
                        meshComp.shadowMaterialInstances.resize(materialIndex + 1);
                    }

                    auto& shadowMaterial = meshComp.shadowMaterialInstances[materialIndex];
                    if (!shadowMaterial)
                    {
                        shadowMaterial = std::make_shared<render::MaterialInstance>(
                            asset::AssetManager::Get()->GetAsset<render::Material>(skinned
                                ? "/engine_assets/materials/M_SkinnedShadow.sass"
                                : "/engine_assets/materials/M_DefaultShadow.sass"));
                    }

                    math::Mat4 inverseModel = math::Inverse(transform.worldTransform);
                    shadowMaterial->SetUniform("inverseModel", 1, &inverseModel, true);
                    shadowMaterial->SetUniform("model", 1, &transform.worldTransform, true);
                    shadowMaterial->SetUniform("view", 1, &lightView, true);
                    shadowMaterial->SetUniform("proj", 1, &lightProj, true);

                    if constexpr (skinned)
                    {
                        if (!meshComp.boneMatrices.empty())
                        {
                            shadowMaterial->SetUniform("boneMatrices", static_cast<int>(meshComp.boneMatrices.size()), meshComp.boneMatrices.data(), true);
                        }
                    }

                    renderer->Submit<render::commands::SubmitGeo>(renderGroup, shadowMaterial, meshComp.vertexBuffer,
                                                                  meshComp.indexBuffer, transform.pos);
                }
            }, updateData.GetVariantComponentArray<MeshComponent, SkinnedMeshComponent>());
        });
    }
}

namespace se::render::systems
{
    ecs::SystemDeclaration ShadowRenderSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("ShadowRenderSystem")
                    .WithComponent<const TransformComponent>()
                    .WithVariantComponent<MeshComponent, SkinnedMeshComponent>(ecs::ComponentMutability::Mutable)
                    .WithSingletonComponent<const camera::ActiveCameraComponent>()
                    .WithSingletonComponent<singleton_components::MeshRenderComponent>();
    }

    void ShadowRenderSystem::OnRender(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("ShadowRenderSystem::OnRender");
        auto renderer = Renderer::Get<Renderer>();
        const auto updateMode = renderer->SupportsMultiThreadedRendering() ? ecs::UpdateMode::MultiThreaded : ecs::UpdateMode::SingleThreaded;

        const auto& lightSetup = renderer->GetLightSetup();
        for (size_t lightIndex = 0; lightIndex < lightSetup.dirLights.size(); ++lightIndex)
        {
            const auto& dirLight = lightSetup.dirLights[lightIndex];
            if (!dirLight.castShadow)
            {
                continue;
            }

            renderer->SetFrameBuffer(dirLight.renderGroup, dirLight.shadowMap);

            const math::Mat4 lightView = dirLight.view;
            const math::Mat4 lightProj = dirLight.proj;

            SubmitShadowCasters(renderer, results, updateMode, lightIndex, dirLight.renderGroup, lightView, lightProj);
        }

        const size_t pointLightMaterialBase = lightSetup.dirLights.size();
        for (size_t lightIndex = 0; lightIndex < lightSetup.pointLights.size(); ++lightIndex)
        {
            const auto& pointLight = lightSetup.pointLights[lightIndex];
            if (!pointLight.castShadow || !pointLight.shadowMap)
            {
                continue;
            }

            for (size_t faceIndex = 0; faceIndex < PointLightShadowFaceCount; ++faceIndex)
            {
                const math::Mat4& lightViewProj = pointLight.viewProj[faceIndex];
                const math::Mat4 lightView(1.f);
                const math::Mat4 lightProj = lightViewProj;

                const size_t materialIndex = pointLightMaterialBase + lightIndex * PointLightShadowFaceCount + faceIndex;
                SubmitShadowCasters(renderer, results, updateMode, materialIndex,
                                    pointLight.renderGroups[faceIndex], lightView, lightProj);
            }
        }

        const size_t spotLightMaterialBase = pointLightMaterialBase + lightSetup.pointLights.size() * PointLightShadowFaceCount;
        for (size_t lightIndex = 0; lightIndex < lightSetup.spotLights.size(); ++lightIndex)
        {
            const auto& spotLight = lightSetup.spotLights[lightIndex];
            if (!spotLight.castShadow)
            {
                continue;
            }

            renderer->SetFrameBuffer(spotLight.renderGroup, spotLight.shadowMap);
            SubmitShadowCasters(renderer, results, updateMode, spotLightMaterialBase + lightIndex,
                                spotLight.renderGroup, math::Mat4(1.f), spotLight.viewProj);
        }

        const size_t rectLightMaterialBase = spotLightMaterialBase + lightSetup.spotLights.size();
        for (size_t lightIndex = 0; lightIndex < lightSetup.rectLights.size(); ++lightIndex)
        {
            const auto& rectLight = lightSetup.rectLights[lightIndex];
            if (!rectLight.castShadow)
            {
                continue;
            }

            renderer->SetFrameBuffer(rectLight.renderGroup, rectLight.shadowMap);
            SubmitShadowCasters(renderer, results, updateMode, rectLightMaterialBase + lightIndex,
                                rectLight.renderGroup, math::Mat4(1.f), rectLight.viewProj);
        }
    }
}