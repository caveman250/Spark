#include "SharedLightUniforms.h"

#include "MaterialInstancePlatformResources.h"
#include "MaterialState.h"
#include "Renderer.h"
#include "engine/profiling/Profiler.h"

namespace se::render
{
    // Shaders expect Metal's conventions when sampling shadow maps: clip space depth of 0..1 and v pointing down.
    // GL's depth is -1..1 and v points up, so convert the matrix that is used for sampling (not the one used for rendering).
    static math::Mat4 GetShadowSamplingMatrix(const math::Mat4& viewProj)
    {
        if (Renderer::Get<Renderer>()->GetRenderAPIType() != RenderAPI::OpenGL)
        {
            return viewProj;
        }

        math::Mat4 clipToSampling(1.f);
        clipToSampling[1][1] = -1.f;
        clipToSampling[2][2] = 0.5f;
        clipToSampling[3][2] = 0.5f;
        return clipToSampling * viewProj;
    }

    SharedLightUniforms::~SharedLightUniforms()
    {
        for (const auto& buffer : m_Buffers | std::views::values)
        {
            buffer.resources->DestroyPlatformResources();
        }
    }

    const MaterialInstancePlatformResources* SharedLightUniforms::Bind(const MaterialState& material,
                                                                      const VertexBuffer& vb,
                                                                      const MaterialInstancePlatformResources* bound)
    {
        const auto& layout = material.GetSharedLayoutKey();
        if (layout.empty())
        {
            return bound;
        }

        auto& buffer = m_Buffers[layout];
        if (!buffer.resources)
        {
            buffer.resources = MaterialInstancePlatformResources::Create(material, UniformScope::Shared);
        }

        if (buffer.revision != m_Revision)
        {
            m_Values.Apply(*buffer.resources, material);
            buffer.revision = m_Revision;
            bound = nullptr;
        }

        if (bound != buffer.resources.get())
        {
            buffer.resources->Bind(vb);
        }

        return buffer.resources.get();
    }

    template <typename T, typename Light, typename Getter>
    bool SharedLightUniforms::SetLightUniform(const char* name, const std::vector<Light>& lights, Getter getter)
    {
        std::vector<T> values;
        values.resize(lights.size());
        std::ranges::transform(lights, values.begin(), getter);
        return m_Values.SetValue(name, static_cast<int>(values.size()), values.data(), true);
    }

    void SharedLightUniforms::Update(const LightSetup& lightSetup)
    {
        SPARK_PROFILE_FUNCTION();

        bool changed = false;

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
        std::ranges::transform(lightSetup.dirLights, shadowViewProj.begin(), [](const DirLight& light){ return GetShadowSamplingMatrix(light.viewProj); });

        std::vector<math::Vec3> shadowParams;
        shadowParams.resize(lightSetup.dirLights.size());
        std::ranges::transform(lightSetup.dirLights, shadowParams.begin(), [](const DirLight& light){ return math::Vec3(light.texelWorldSize, light.depthPerWorldUnit, 0.f); });

        std::vector<int> castShadow;
        castShadow.resize(lightSetup.dirLights.size());
        std::ranges::transform(lightSetup.dirLights, castShadow.begin(), [](const DirLight& light){ return light.castShadow ? 1 : 0; });

        changed |= m_Values.SetValue("dirLightCastShadow", static_cast<int>(castShadow.size()), castShadow.data(), true);
        changed |= m_Values.SetValue("dirShadowParams", static_cast<int>(shadowParams.size()), shadowParams.data(), true);
        changed |= m_Values.SetValue("dirLights", static_cast<int>(dir.size()), dir.data(), true);
        changed |= m_Values.SetValue("dirLightColors", static_cast<int>(color.size()), color.data(), true);
        changed |= m_Values.SetValue("dirShadowMap", static_cast<int>(shadowMaps.size()), shadowMaps.data(), true);
        changed |= m_Values.SetValue("dirLightViewProj", static_cast<int>(shadowViewProj.size()), shadowViewProj.data(), true);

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

        std::vector<float> pointRange;
        pointRange.resize(lightSetup.pointLights.size());
        std::ranges::transform(lightSetup.pointLights, pointRange.begin(), [](const PointLight& light){ return light.range; });

        std::vector<std::shared_ptr<asset::Texture>> pointShadowMaps;
        pointShadowMaps.resize(lightSetup.pointLights.size());
        std::ranges::transform(lightSetup.pointLights, pointShadowMaps.begin(), [](const PointLight& light)
        {
            return light.shadowMap ? light.shadowMap : Renderer::Get<Renderer>()->GetEmptyPointShadowMap();
        });

        changed |= m_Values.SetValue("pointLightPos", static_cast<int>(pos.size()), pos.data(), true);
        changed |= m_Values.SetValue("pointLightColors", static_cast<int>(color.size()), color.data(), true);
        changed |= m_Values.SetValue("pointLightPowers", static_cast<int>(power.size()), power.data(), true);
        changed |= m_Values.SetValue("pointLightCastShadow", static_cast<int>(pointCastShadow.size()), pointCastShadow.data(), true);
        changed |= m_Values.SetValue("pointLightRanges", static_cast<int>(pointRange.size()), pointRange.data(), true);
        changed |= m_Values.SetValue("pointShadowMap", static_cast<int>(pointShadowMaps.size()), pointShadowMaps.data(), true);

        changed |= SetLightUniform<math::Vec3>("spotLightPos", lightSetup.spotLights, [](const auto& light){ return light.pos; });
        changed |= SetLightUniform<math::Vec3>("spotLightDirs", lightSetup.spotLights, [](const auto& light){ return light.dir; });
        changed |= SetLightUniform<math::Vec3>("spotLightColors", lightSetup.spotLights, [](const auto& light){ return light.color; });
        changed |= SetLightUniform<float>("spotLightPowers", lightSetup.spotLights, [](const auto& light){ return light.power; });
        changed |= SetLightUniform<float>("spotLightRanges", lightSetup.spotLights, [](const auto& light){ return light.range; });
        changed |= SetLightUniform<float>("spotLightCosInner", lightSetup.spotLights, [](const auto& light){ return light.cosInner; });
        changed |= SetLightUniform<float>("spotLightCosOuter", lightSetup.spotLights, [](const auto& light){ return light.cosOuter; });
        changed |= SetLightUniform<int>("spotLightCastShadow", lightSetup.spotLights, [](const auto& light){ return light.castShadow ? 1 : 0; });
        changed |= SetLightUniform<math::Vec3>("spotShadowParams", lightSetup.spotLights, [](const auto& light){ return light.shadowParams; });
        changed |= SetLightUniform<math::Mat4>("spotLightViewProj", lightSetup.spotLights, [](const auto& light){ return GetShadowSamplingMatrix(light.viewProj); });
        changed |= SetLightUniform<std::shared_ptr<asset::Texture>>("spotShadowMap", lightSetup.spotLights, [](const auto& light){ return Renderer::Get<Renderer>()->GetFrameBufferDepthTexture(light.shadowMap); });

        changed |= SetLightUniform<math::Vec3>("rectLightPos", lightSetup.rectLights, [](const auto& light){ return light.pos; });
        changed |= SetLightUniform<math::Vec3>("rectLightDirs", lightSetup.rectLights, [](const auto& light){ return light.dir; });
        changed |= SetLightUniform<math::Vec3>("rectLightRights", lightSetup.rectLights, [](const auto& light){ return light.right; });
        changed |= SetLightUniform<math::Vec3>("rectLightUps", lightSetup.rectLights, [](const auto& light){ return light.up; });
        changed |= SetLightUniform<math::Vec3>("rectLightColors", lightSetup.rectLights, [](const auto& light){ return light.color; });
        changed |= SetLightUniform<float>("rectLightPowers", lightSetup.rectLights, [](const auto& light){ return light.power; });
        changed |= SetLightUniform<float>("rectLightRanges", lightSetup.rectLights, [](const auto& light){ return light.range; });
        changed |= SetLightUniform<float>("rectLightHalfWidths", lightSetup.rectLights, [](const auto& light){ return light.halfWidth; });
        changed |= SetLightUniform<float>("rectLightHalfHeights", lightSetup.rectLights, [](const auto& light){ return light.halfHeight; });
        changed |= SetLightUniform<math::Vec3>("rectBarnDoors", lightSetup.rectLights, [](const auto& light){ return light.barnDoor; });
        changed |= SetLightUniform<int>("rectLightCastShadow", lightSetup.rectLights, [](const auto& light){ return light.castShadow ? 1 : 0; });
        changed |= SetLightUniform<math::Vec3>("rectShadowParams", lightSetup.rectLights, [](const auto& light){ return light.shadowParams; });
        changed |= SetLightUniform<math::Mat4>("rectLightViewProj", lightSetup.rectLights, [](const auto& light){ return GetShadowSamplingMatrix(light.viewProj); });
        changed |= SetLightUniform<std::shared_ptr<asset::Texture>>("rectShadowMap", lightSetup.rectLights, [](const auto& light){ return Renderer::Get<Renderer>()->GetFrameBufferDepthTexture(light.shadowMap); });

        if (changed)
        {
            ++m_Revision;
        }
    }
}
