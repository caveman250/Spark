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
    {
        m_Variant = &m_Variants[{}];
        m_Variant->platformResources = std::move(platformResources);
    }

    MaterialState::~MaterialState()
    {
        for (const auto& variant : m_Variants | std::views::values)
        {
            variant.platformResources->DestroyPlatformResources();
        }
    }

    void MaterialState::SetDesc(const MaterialDesc& desc)
    {
#if SPARK_EDITOR
        if (desc.vertShaders != m_Desc.vertShaders || desc.fragShaders != m_Desc.fragShaders)
        {
            m_Generation++;
            for (auto& variant : m_Variants | std::views::values)
            {
                variant.created = false;
            }
        }
#endif
        m_Desc = desc;
    }

    void MaterialState::Bind(const VertexBuffer& vb)
    {
        const auto renderer = Renderer::Get<Renderer>();
        const auto boundMat = renderer->GetBoundMaterial();
        if (boundMat == this)
        {
            return;
        }

        renderer->SetBoundMaterial(this);
#if SPARK_EDITOR
        CheckShaderRevisions();
#endif

        if (m_Desc.renderState.lit)
        {
            SelectVariant(renderer->GetRenderLightSetup());
        }

        const auto rs = renderer->GetCachedRenderState();
        if (rs.depthComp != m_Desc.renderState.depthComp ||
            rs.stencilFunc != m_Desc.renderState.stencilFunc ||
            rs.stencilReadMask != m_Desc.renderState.stencilReadMask ||
            rs.stencilWriteMask != m_Desc.renderState.stencilWriteMask ||
            rs.depthWrite != m_Desc.renderState.depthWrite)
        {
            m_Variant->platformResources->ApplyDepthStencil(m_Desc.renderState);
        }

        if (rs.srcBlend != m_Desc.renderState.srcBlend ||
            rs.dstBlend != m_Desc.renderState.dstBlend)
        {
            m_Variant->platformResources->ApplyBlendMode(m_Desc.renderState.srcBlend, m_Desc.renderState.dstBlend);
        }

        if (rs.cullMode != m_Desc.renderState.cullMode)
        {
            m_Variant->platformResources->ApplyCullMode(m_Desc.renderState.cullMode);
        }

        renderer->SetLastRenderState(m_Desc.renderState);

        if (!m_Variant->created)
        {
            CreatePlatformResources(vb);
            m_Variant->created = true;
        }

        m_Variant->platformResources->Bind();
    }

#if SPARK_EDITOR
    bool MaterialState::CanDraw() const
    {
        return m_Variant->platformResources->HasPipeline();
    }

    void MaterialState::CheckShaderRevisions()
    {
        uint32_t revision = 0;
        for (const auto* shaders : { &m_Desc.vertShaders, &m_Desc.fragShaders })
        {
            for (const auto& shader : *shaders)
            {
                revision += shader->GetRevision();
            }
        }

        if (revision == m_ShaderRevision)
        {
            return;
        }

        m_ShaderRevision = revision;
        m_Generation++;
        for (auto& variant : m_Variants | std::views::values)
        {
            variant.created = false;
        }
    }

    std::string MaterialState::Compile(const VertexBuffer& vb)
    {
        for (const auto* shaders : { &m_Desc.vertShaders, &m_Desc.fragShaders })
        {
            for (const auto& shader : *shaders)
            {
                for (const auto& name : shader->GetSettingVariables() | std::views::keys)
                {
                    const bool isLightCount = m_Desc.renderState.lit &&
                        (name == "numDirLights" || name == "numPointLights" || name == "numSpotLights" || name == "numRectLights");
                    if (!isLightCount && !m_Desc.shaderSettings.HasDefinition(name))
                    {
                        return std::format("The material has no value for the setting '{}'", name);
                    }
                }
            }
        }

        if (m_Desc.renderState.lit)
        {
            SelectVariant({});
        }
        CreatePlatformResources(vb);
        if (auto error = m_Variant->platformResources->GetCompileError(); !error.empty())
        {
            return error;
        }
        return m_Variant->created ? std::string{} : "Failed to generate the platform shader, see the log";
    }
#endif

    void MaterialState::SelectVariant(const LightSetup& lightSetup)
    {
        const LightCounts counts = {
            lightSetup.dirLights.size(),
            lightSetup.pointLights.size(),
            lightSetup.spotLights.size(),
            lightSetup.rectLights.size()
        };
        m_Variant = &m_Variants[counts];
        if (!m_Variant->platformResources)
        {
            m_Variant->platformResources = MaterialPlatformResources::Create();
        }

        if (!m_Variant->created)
        {
            m_Desc.shaderSettings.SetSetting("numDirLights", static_cast<int>(counts[0]), true);
            m_Desc.shaderSettings.SetSetting("numPointLights", static_cast<int>(counts[1]), true);
            m_Desc.shaderSettings.SetSetting("numSpotLights", static_cast<int>(counts[2]), true);
            m_Desc.shaderSettings.SetSetting("numRectLights", static_cast<int>(counts[3]), true);
            m_Variant->lightSetup = lightSetup;
        }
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

        m_Variant->platformResources->CreatePlatformResources(vert.value(), frag.value(), m_Desc.renderState, m_Desc.colorFormat, m_Desc.depthFormat);
#if SPARK_EDITOR
        if (!m_Variant->platformResources->GetCompileError().empty())
        {
            return;
        }
#endif

        m_Variant->vertUniforms = context.vertShader->GetUniformVariables();
        m_Variant->fragUniforms = context.fragShader->GetUniformVariables();
        m_Variant->sharedLayoutKey.clear();
        for (const auto& [name, uniform] : m_Variant->fragUniforms)
        {
            if (uniform.shared)
            {
                m_Variant->sharedLayoutKey += std::format("{}:{}:{};", name, static_cast<int>(uniform.var.type), uniform.var.arraySizeConstant);
            }
        }

        m_Variant->created = true;
    }
}
