#include "Material.h"

#include "Renderer.h"
#include "engine/profiling/Profiler.h"
#include "engine/asset/shader/ast/NameGenerator.h"
#include "engine/asset/shader/ast/ShaderCompileContext.h"
#include "engine/asset/shader/compiler/ShaderCompiler.h"

namespace se::render
{
    void Material::Bind(const VertexBuffer& vb)
    {
        SPARK_PROFILE_FUNCTION();
        const auto renderer = Renderer::Get<Renderer>();
        const auto boundMat = renderer->GetBoundMaterial();
        if (boundMat == this)
        {
            return;
        }

        renderer->SetBoundMaterial(this);

        if (!m_PlatformResources)
        {
            m_PlatformResources = renderer->Register(CreateMaterialPlatformResources());
        }
        const auto platformResources = renderer->Resolve(m_PlatformResources);

        const auto rs = renderer->GetCachedRenderState();
        if (rs.depthComp != m_RenderState.depthComp ||
            rs.stencilFunc != m_RenderState.stencilFunc ||
            rs.stencilReadMask != m_RenderState.stencilReadMask ||
            rs.stencilWriteMask != m_RenderState.stencilWriteMask ||
            rs.depthWrite != m_RenderState.depthWrite)
        {
            platformResources->ApplyDepthStencil(m_RenderState);
        }

        if (rs.srcBlend != m_RenderState.srcBlend ||
            rs.dstBlend != m_RenderState.dstBlend)
        {
            platformResources->ApplyBlendMode(m_RenderState.srcBlend, m_RenderState.dstBlend);
        }

        if (rs.cullMode != m_RenderState.cullMode)
        {
            platformResources->ApplyCullMode(m_RenderState.cullMode);
        }

        renderer->SetLastRenderState(m_RenderState);

        if (m_RenderState.lit)
        {
            const auto& lightSetup = renderer->GetLightSetup();
            if (m_CachedLightSetup != lightSetup || !m_PlatformResourcesCreated)
            {
                m_ShaderSettings.SetSetting("numDirLights", static_cast<int>(lightSetup.dirLights.size()), true);
                m_ShaderSettings.SetSetting("numPointLights", static_cast<int>(lightSetup.pointLights.size()), true);
                DestroyPlatformResources();
                m_CachedLightSetup = lightSetup;
            }
        }

        if (!m_PlatformResourcesCreated)
        {
            CreatePlatformResources(vb);
            m_PlatformResourcesCreated = true;
        }

        platformResources->Bind();
    }

    void Material::CreatePlatformResources(const VertexBuffer& vb)
    {
        asset::shader::ast::ShaderCompileContext context = {
            nullptr, nullptr, nullptr, asset::shader::ast::NameGenerator::GetName(), {}, {}
        };

        auto vertShaders = LoadAssetList<asset::Shader>(m_VertShaders);
        auto fragShaders = LoadAssetList<asset::Shader>(m_FragShaders);

        auto fragUniforms = asset::shader::ShaderCompiler::GatherUsedUniforms(fragShaders);
        context.fragmentShaderUniforms = fragUniforms;
        std::optional<std::string> vert = asset::shader::ShaderCompiler::GeneratePlatformShader(
            vertShaders, m_ShaderSettings, vb, context);
        std::optional<std::string> frag = asset::shader::ShaderCompiler::GeneratePlatformShader(
            fragShaders, m_ShaderSettings, vb, context);

        if (!vert.has_value() || !frag.has_value())
        {
            return;
        }

        m_VertUniforms = context.vertShader->GetUniformVariables();
        m_FragUniforms = context.fragShader->GetUniformVariables();

        Renderer::Get<Renderer>()->Resolve(m_PlatformResources)->CreatePlatformResources(vert.value(), frag.value(), m_RenderState, m_ColorFormat, m_DepthFormat);
        m_PlatformResourcesCreated = true;
    }

    void Material::DestroyPlatformResources()
    {
        Renderer::Get<Renderer>()->Resolve(m_PlatformResources)->DestroyPlatformResources();
        m_PlatformResourcesCreated = false;
    }

    void Material::SetRenderState(const RenderState& state)
    {
        m_RenderState = state;
    }

    ShaderSettings& Material::GetShaderSettings()
    {
        return m_ShaderSettings;
    }

    const LightSetup& Material::GetCachedLightSetup() const
    {
        return m_CachedLightSetup;
    }

    UniformStorage& Material::GetUniformDefaults()
    {
        return m_UniformDefaults;
    }

    Material:: Material(const std::vector<asset::AssetReference<asset::Shader>>& vertShaders,
                        const std::vector<asset::AssetReference<asset::Shader>>& fragShaders)
        : m_VertShaders(vertShaders)
        , m_FragShaders(fragShaders)
    {
    }
}


