#include "UniformState.h"

#include "MaterialInstancePlatformResources.h"
#include "MaterialState.h"
#include "Renderer.h"
#include "engine/profiling/Profiler.h"

namespace se::render
{
    UniformState::UniformState(const UniformStorage& uniforms)
        : m_Uniforms(uniforms)
    {
    }

    UniformState::~UniformState()
    {
        if (m_PlatformResources)
        {
            m_PlatformResources->DestroyPlatformResources();
        }
    }

    void UniformState::Bind(MaterialState& material, const VertexBuffer& vb)
    {
        SPARK_PROFILE_FUNCTION();

        material.Bind(vb);

        if (material.GetRenderState().lit)
        {
            if (m_PlatformResources && material.GetCachedLightSetup() != m_CachedLightSetup)
            {
                m_PlatformResources->DestroyPlatformResources();
                m_PlatformResources.reset();
            }
            m_CachedLightSetup = material.GetCachedLightSetup();
            ApplyLights();
        }

        if (!m_PlatformResources)
        {
            m_PlatformResources = MaterialInstancePlatformResources::Create(material);
            m_Uniforms.MarkStale();
        }

        if (m_Uniforms.IsStale())
        {
            SPARK_PROFILE_BEGIN_BLOCK("Apply Uniforms");
            m_Uniforms.Apply(*m_PlatformResources, material);
        }

        m_PlatformResources->Bind(vb);
    }

    void UniformState::ApplyLights()
    {
        SPARK_PROFILE_BEGIN_BLOCK("Apply Lights");

        const auto& lightSetup = Renderer::Get<Renderer>()->GetRenderLightSetup();
        std::vector<math::Vec3> dir;
        dir.resize(lightSetup.dirLights.size());
        std::ranges::transform(lightSetup.dirLights, dir.begin(), [](const DirLight& light){ return light.dir; });

        std::vector<math::Vec3> color;
        color.resize(lightSetup.dirLights.size());
        std::ranges::transform(lightSetup.dirLights, color.begin(), [](const DirLight& light){ return light.color; });

        std::vector<std::shared_ptr<asset::Texture>> shadowMaps;
        shadowMaps.resize(lightSetup.dirLights.size());
        std::ranges::transform(lightSetup.dirLights, shadowMaps.begin(), [](const DirLight& light){ return Renderer::Get<Renderer>()->GetFrameBufferDepthTexture(light.shadowMap); });

        std::vector<math::Mat4> shadowViewProj;
        shadowViewProj.resize(lightSetup.dirLights.size());
        std::ranges::transform(lightSetup.dirLights, shadowViewProj.begin(), [](const DirLight& light){ return light.viewProj; });

        std::vector<math::Vec3> shadowParams;
        shadowParams.resize(lightSetup.dirLights.size());
        std::ranges::transform(lightSetup.dirLights, shadowParams.begin(), [](const DirLight& light){ return math::Vec3(light.texelWorldSize, light.depthPerWorldUnit, 0.f); });

        std::vector<int> castShadow;
        castShadow.resize(lightSetup.dirLights.size());
        std::ranges::transform(lightSetup.dirLights, castShadow.begin(), [](const DirLight& light){ return light.castShadow ? 1 : 0; });

        m_Uniforms.SetValue("dirLightCastShadow", static_cast<int>(castShadow.size()), castShadow.data(), true);
        m_Uniforms.SetValue("dirShadowParams", static_cast<int>(shadowParams.size()), shadowParams.data(), true);
        m_Uniforms.SetValue("dirLights", static_cast<int>(dir.size()), dir.data(), true);
        m_Uniforms.SetValue("dirLightColors", static_cast<int>(color.size()), color.data(), true);
        m_Uniforms.SetValue("dirShadowMap", static_cast<int>(shadowMaps.size()), shadowMaps.data(), true);
        m_Uniforms.SetValue("dirLightViewProj", static_cast<int>(shadowViewProj.size()), shadowViewProj.data(), true);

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

        m_Uniforms.SetValue("pointLightPos", static_cast<int>(pos.size()), pos.data(), true);
        m_Uniforms.SetValue("pointLightColors", static_cast<int>(color.size()), color.data(), true);
        m_Uniforms.SetValue("pointLightPowers", static_cast<int>(power.size()), power.data(), true);
        m_Uniforms.SetValue("pointLightCastShadow", static_cast<int>(pointCastShadow.size()), pointCastShadow.data(), true);
        m_Uniforms.SetValue("pointShadowDistance", static_cast<int>(pointShadowDistance.size()), pointShadowDistance.data(), true);
        m_Uniforms.SetValue("pointShadowMap", static_cast<int>(pointShadowMaps.size()), pointShadowMaps.data(), true);
    }
}
