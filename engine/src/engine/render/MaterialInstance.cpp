#include "MaterialInstance.h"
#include "Material.h"
#include "MaterialInstancePlatformResources.h"
#include "Renderer.h"
#include "engine/profiling/Profiler.h"

namespace se::render
{
    MaterialInstance::~MaterialInstance()
    {
        if (m_PlatformResources)
        {
            m_PlatformResources->DestroyPlatformResources();
        }
    }

    void MaterialInstance::Bind(const VertexBuffer& vb)
    {
        SPARK_PROFILE_FUNCTION();

        const auto& material = GetMaterial();
        material->Bind(vb);

        if (material->GetRenderState().lit)
        {
            if (m_PlatformResources && material->GetCachedLightSetup() != m_CachedLightSetup)
            {
                m_PlatformResources->DestroyPlatformResources();
                m_PlatformResources = nullptr;
            }
            m_CachedLightSetup = material->GetCachedLightSetup();

            SPARK_PROFILE_BEGIN_BLOCK("Apply Lights");

            const auto& lightSetup = Renderer::Get<Renderer>()->GetLightSetup();
            std::vector<math::Vec3> dir;
            dir.resize(lightSetup.dirLights.size());
            std::ranges::transform(lightSetup.dirLights, dir.begin(), [](const DirLight& light){ return light.dir; });

            std::vector<math::Vec3> color;
            color.resize(lightSetup.dirLights.size());
            std::ranges::transform(lightSetup.dirLights, color.begin(), [](const DirLight& light){ return light.color; });

            std::vector<std::shared_ptr<asset::Texture>> shadowMaps;
            shadowMaps.resize(lightSetup.dirLights.size());
            std::ranges::transform(lightSetup.dirLights, shadowMaps.begin(), [](const DirLight& light){ return light.shadowMap ? light.shadowMap->GetDepthTexture() : nullptr; });

            std::vector<math::Mat4> shadowViewProj;
            shadowViewProj.resize(lightSetup.dirLights.size());
            std::ranges::transform(lightSetup.dirLights, shadowViewProj.begin(), [](const DirLight& light){ return light.viewProj; });

            std::vector<math::Vec3> shadowParams;
            shadowParams.resize(lightSetup.dirLights.size());
            std::ranges::transform(lightSetup.dirLights, shadowParams.begin(), [](const DirLight& light){ return math::Vec3(light.texelWorldSize, light.depthPerWorldUnit, 0.f); });

            std::vector<int> castShadow;
            castShadow.resize(lightSetup.dirLights.size());
            std::ranges::transform(lightSetup.dirLights, castShadow.begin(), [](const DirLight& light){ return light.castShadow ? 1 : 0; });

            SetUniform("dirLightCastShadow", static_cast<int>(castShadow.size()), castShadow.data(), true);
            SetUniform("dirShadowParams", static_cast<int>(shadowParams.size()), shadowParams.data(), true);
            SetUniform("dirLights", static_cast<int>(dir.size()), dir.data(), true);
            SetUniform("dirLightColors", static_cast<int>(color.size()), color.data(), true);
            SetUniform("dirShadowMap", static_cast<int>(shadowMaps.size()), shadowMaps.data(), true);
            SetUniform("dirLightViewProj", static_cast<int>(shadowViewProj.size()), shadowViewProj.data(), true);

            std::vector<math::Vec3> pos;
            pos.resize(lightSetup.pointLights.size());
            std::ranges::transform(lightSetup.pointLights, pos.begin(), [](const PointLight& light){ return light.pos; });

            color.clear();
            color.resize(lightSetup.pointLights.size());
            std::ranges::transform(lightSetup.pointLights, color.begin(), [](const PointLight& light){ return light.color; });

            std::vector<float> power;
            power.resize(lightSetup.pointLights.size());
            std::ranges::transform(lightSetup.pointLights, power.begin(), [](const PointLight& light){ return light.power; });

            std::vector<int> pointCastShadow;
            pointCastShadow.resize(lightSetup.pointLights.size());
            std::ranges::transform(lightSetup.pointLights, pointCastShadow.begin(), [](const PointLight& light){ return light.castShadow ? 1 : 0; });

            std::vector<float> pointShadowDistance;
            pointShadowDistance.resize(lightSetup.pointLights.size());
            std::ranges::transform(lightSetup.pointLights, pointShadowDistance.begin(), [](const PointLight& light){ return light.shadowDistance; });

            std::vector<std::shared_ptr<asset::Texture>> pointShadowMaps;
            pointShadowMaps.resize(lightSetup.pointLights.size());
            std::ranges::transform(lightSetup.pointLights, pointShadowMaps.begin(), [](const PointLight& light)
            {
                return light.shadowMap ? light.shadowMap : Renderer::Get<Renderer>()->GetEmptyPointShadowMap();
            });

            SetUniform("pointLightPos", static_cast<int>(pos.size()), pos.data(), true);
            SetUniform("pointLightColors", static_cast<int>(color.size()), color.data(), true);
            SetUniform("pointLightPowers", static_cast<int>(power.size()), power.data(), true);
            SetUniform("pointLightCastShadow", static_cast<int>(pointCastShadow.size()), pointCastShadow.data(), true);
            SetUniform("pointShadowDistance", static_cast<int>(pointShadowDistance.size()), pointShadowDistance.data(), true);
            SetUniform("pointShadowMap", static_cast<int>(pointShadowMaps.size()), pointShadowMaps.data(), true);
        }

        if (!m_PlatformResources)
        {
            m_PlatformResources = CreateMaterialInstancePlatformResources(material);
        }

        if (m_UniformStorage.IsStale())
        {
            SPARK_PROFILE_BEGIN_BLOCK("Apply Uniforms");
            m_UniformStorage.Apply(this);
        }

        m_PlatformResources->Bind(vb);
    }

    const std::shared_ptr<Material>& MaterialInstance::GetMaterial()
    {
        if (m_MaterialHandle)
        {
            return m_MaterialHandle;
        }

        return m_Material.IsSet() ? m_Material.GetAsset() : m_MaterialHandle;
    }

    MaterialInstance::MaterialInstance(const asset::AssetReference<Material>& material)
        : m_Material(material)
    {
        material.GetAsset()->GetUniformDefaults().ApplyTo(m_UniformStorage);
    }

    MaterialInstance::MaterialInstance(const std::shared_ptr<Material>& material)
        : m_MaterialHandle(material)
    {

    }

    MaterialInstance::MaterialInstance(const MaterialInstance& other)
        : Asset(other)
        , m_Material(other.m_Material)
        , m_MaterialHandle(other.m_MaterialHandle)
        , m_UniformStorage(other.m_UniformStorage)
    {
    }
}


