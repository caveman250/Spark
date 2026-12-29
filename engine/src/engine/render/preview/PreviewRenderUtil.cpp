#include "PreviewRenderUtil.h"

#include "engine/asset/AssetManager.h"
#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/Renderer.h"

namespace se::render::preview
{
    static size_t SubmitShadowCasters(PreviewScene& scene,
                                      size_t materialIndex,
                                      const FrameBufferHandle& shadowMap,
                                      const math::Mat4& lightView,
                                      const math::Mat4& lightProj)
    {
        auto* renderer = Renderer::Get<Renderer>();
        const size_t group = renderer->AllocRenderGroup(RenderStage::Shadows, 0);
        renderer->SetFrameBuffer(group, shadowMap);

        for (auto& mesh : scene.meshes)
        {
            if (mesh.shadowMaterialInstances.size() <= materialIndex)
            {
                mesh.shadowMaterialInstances.resize(materialIndex + 1);
            }

            auto& material = mesh.shadowMaterialInstances[materialIndex];
            if (!material)
            {
                material = std::make_shared<MaterialInstance>(asset::AssetManager::Get()->GetAsset<Material>(mesh.boneMatrices.empty()
                    ? "/engine_assets/materials/M_DefaultShadow.sass"
                    : "/engine_assets/materials/M_SkinnedShadow.sass"));
            }

            const math::Mat4 inverseModel = math::Inverse(mesh.transform);
            material->SetUniform("inverseModel", 1, &inverseModel, true);
            material->SetUniform("model", 1, &mesh.transform, true);
            material->SetUniform("view", 1, &lightView, true);
            material->SetUniform("proj", 1, &lightProj, true);
            if (!mesh.boneMatrices.empty())
            {
                material->SetUniform("boneMatrices", static_cast<int>(mesh.boneMatrices.size()), mesh.boneMatrices.data(), true);
            }

            renderer->Submit<commands::SubmitGeo>(group, material, mesh.vertexBuffer, mesh.indexBuffer, math::Vec3(0.f, 0.f, 0.f));
        }

        return group;
    }

    static LightSetup RenderShadowMaps(PreviewScene& scene)
    {
        LightSetup lights = scene.lights;
        size_t materialIndex = 0;

        for (auto& light : lights.dirLights)
        {
            if (light.castShadow)
            {
                light.renderGroup = SubmitShadowCasters(scene, materialIndex++, light.shadowMap, light.view, light.proj);
            }
        }

        for (size_t i = 0; i < lights.pointLights.size(); ++i)
        {
            auto& light = lights.pointLights[i];
            if (light.castShadow)
            {
                for (size_t face = 0; face < PointLightShadowFaceCount; ++face)
                {
                    light.renderGroups[face] = SubmitShadowCasters(scene, materialIndex++, scene.pointShadowFrameBuffers[i][face], math::Mat4(1.f), light.viewProj[face]);
                }
            }
        }

        for (auto& light : lights.spotLights)
        {
            if (light.castShadow)
            {
                light.renderGroup = SubmitShadowCasters(scene, materialIndex++, light.shadowMap, math::Mat4(1.f), light.viewProj);
            }
        }

        for (auto& light : lights.rectLights)
        {
            if (light.castShadow)
            {
                light.renderGroup = SubmitShadowCasters(scene, materialIndex++, light.shadowMap, math::Mat4(1.f), light.viewProj);
            }
        }

        return lights;
    }

    void RenderPreviewScene(PreviewScene& scene, const FrameBufferHandle& frameBuffer)
    {
        auto* renderer = Renderer::Get<Renderer>();
        const size_t group = renderer->AllocRenderGroup(RenderStage::Main3D, 0);
        renderer->SetFrameBuffer(group, frameBuffer);
        renderer->Submit<commands::Clear>(group, true, true, scene.clearColour);
        SubmitPreviewScene(scene, group);
    }

    void SubmitPreviewScene(PreviewScene& scene, const size_t renderGroup)
    {
        auto* renderer = Renderer::Get<Renderer>();
        renderer->SetRenderGroupLights(renderGroup, RenderShadowMaps(scene));

        for (const auto& mesh : scene.meshes)
        {
            const auto& material = mesh.materialInstance;
            if (mesh.isUI)
            {
                renderer->Submit<commands::SubmitUI>(renderGroup, material, mesh.vertexBuffer, mesh.indexBuffer);
                continue;
            }
            const math::Mat4 inverseModel = math::Inverse(mesh.transform);
            material->SetUniform("inverseModel", 1, &inverseModel, true);
            material->SetUniform("model", 1, &mesh.transform, true);
            material->SetUniform("view", 1, &scene.camera.view, true);
            material->SetUniform("proj", 1, &scene.camera.proj, true);
            if (material->GetMaterial()->GetRenderState().lit)
            {
                material->SetUniform("viewPos", 1, &scene.camera.pos);
            }
            if (!mesh.boneMatrices.empty())
            {
                material->SetUniform("boneMatrices", static_cast<int>(mesh.boneMatrices.size()), mesh.boneMatrices.data(), true);
            }

            renderer->Submit<commands::SubmitGeo>(renderGroup, material, mesh.vertexBuffer, mesh.indexBuffer, math::Vec3(0.f, 0.f, 0.f), mesh.indexRange);
        }
    }
}
