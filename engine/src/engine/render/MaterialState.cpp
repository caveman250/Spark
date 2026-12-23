#include "MaterialState.h"

#include "MaterialPlatformResources.h"
#include "Renderer.h"
#include "VertexBuffer.h"
#include "engine/profiling/Profiler.h"
#include "engine/asset/shader/ast/NameGenerator.h"
#include "engine/asset/shader/ast/ShaderCompileContext.h"
#include "engine/asset/shader/compiler/ShaderCompiler.h"

namespace se::render
{
    MaterialState::MaterialState(const MaterialDesc& desc, std::shared_ptr<MaterialPlatformResources> platformResources)
        : m_Desc(desc)
        , m_PlatformResources(std::move(platformResources))
    {
    }

    MaterialState::~MaterialState()
    {
        m_PlatformResources->DestroyPlatformResources();
    }

    void MaterialState::Bind(const VertexBuffer& vb)
    {
        SPARK_PROFILE_FUNCTION();
        const auto renderer = Renderer::Get<Renderer>();
        const auto boundMat = renderer->GetBoundMaterial();
        if (boundMat == this)
        {
            return;
        }

        renderer->SetBoundMaterial(this);


        const auto rs = renderer->GetCachedRenderState();
        if (rs.depthComp != m_Desc.renderState.depthComp ||
            rs.stencilFunc != m_Desc.renderState.stencilFunc ||
            rs.stencilReadMask != m_Desc.renderState.stencilReadMask ||
            rs.stencilWriteMask != m_Desc.renderState.stencilWriteMask ||
            rs.depthWrite != m_Desc.renderState.depthWrite)
        {
            m_PlatformResources->ApplyDepthStencil(m_Desc.renderState);
        }

        if (rs.srcBlend != m_Desc.renderState.srcBlend ||
            rs.dstBlend != m_Desc.renderState.dstBlend)
        {
            m_PlatformResources->ApplyBlendMode(m_Desc.renderState.srcBlend, m_Desc.renderState.dstBlend);
        }

        if (rs.cullMode != m_Desc.renderState.cullMode)
        {
            m_PlatformResources->ApplyCullMode(m_Desc.renderState.cullMode);
        }

        renderer->SetLastRenderState(m_Desc.renderState);

        if (m_Desc.renderState.lit)
        {
            const auto& lightSetup = renderer->GetRenderLightSetup();
            if (m_CachedLightSetup != lightSetup || !m_PlatformResourcesCreated)
            {
                m_Desc.shaderSettings.SetSetting("numDirLights", static_cast<int>(lightSetup.dirLights.size()), true);
                m_Desc.shaderSettings.SetSetting("numPointLights", static_cast<int>(lightSetup.pointLights.size()), true);
                m_Desc.shaderSettings.SetSetting("numSpotLights", static_cast<int>(lightSetup.spotLights.size()), true);
                m_Desc.shaderSettings.SetSetting("numRectLights", static_cast<int>(lightSetup.rectLights.size()), true);
                DestroyPlatformResources();
                m_CachedLightSetup = lightSetup;
            }
        }

        if (!m_PlatformResourcesCreated)
        {
            CreatePlatformResources(vb);
            m_PlatformResourcesCreated = true;
        }

        m_PlatformResources->Bind();
    }

    void MaterialState::CreatePlatformResources(const VertexBuffer& vb)
    {
        asset::shader::ast::ShaderCompileContext context = {
            nullptr, nullptr, nullptr, asset::shader::ast::NameGenerator::GetName(), {}, {}
        };

        auto& vertShaders = m_Desc.vertShaders;
        auto& fragShaders = m_Desc.fragShaders;

        auto fragUniforms = asset::shader::ShaderCompiler::GatherUsedUniforms(fragShaders);
        context.fragmentShaderUniforms = fragUniforms;
        std::optional<std::string> vert = asset::shader::ShaderCompiler::GeneratePlatformShader(
            vertShaders, m_Desc.shaderSettings, vb, context);
        std::optional<std::string> frag = asset::shader::ShaderCompiler::GeneratePlatformShader(
            fragShaders, m_Desc.shaderSettings, vb, context);

        if (!vert.has_value() || !frag.has_value())
        {
            return;
        }

        m_VertUniforms = context.vertShader->GetUniformVariables();
        m_FragUniforms = context.fragShader->GetUniformVariables();
        m_SharedLayoutKey.clear();
        for (const auto& [name, uniform] : m_FragUniforms)
        {
            if (uniform.shared)
            {
                m_SharedLayoutKey += std::format("{}:{}:{};", name, static_cast<int>(uniform.var.type), uniform.var.arraySizeConstant);
            }
        }

        m_PlatformResources->CreatePlatformResources(vert.value(), frag.value(), m_Desc.renderState, m_Desc.colorFormat, m_Desc.depthFormat);
        m_PlatformResourcesCreated = true;
    }

    void MaterialState::DestroyPlatformResources()
    {
        m_PlatformResources->DestroyPlatformResources();
        m_PlatformResourcesCreated = false;
    }
}
