#include "Material.h"

#include "Renderer.h"

namespace se::render
{
    MaterialDesc Material::CreateDesc()
    {
        return {
            m_RenderState,
            m_ShaderSettings,
            LoadAssetList<asset::Shader>(m_VertShaders),
            LoadAssetList<asset::Shader>(m_FragShaders),
            m_ColorFormat,
            m_DepthFormat
        };
    }

    const MaterialStateHandle& Material::GetStateHandle()
    {
        static std::mutex mutex;
        const std::lock_guard lock(mutex);
        if (!m_State)
        {
            m_State = Renderer::Get<Renderer>()->CreateMaterialState(CreateDesc());
        }
        return m_State;
    }

    void Material::PushState()
    {
        if (m_State)
        {
            Renderer::Get<Renderer>()->UpdateMaterialState(m_State, CreateDesc());
        }
    }

    void Material::SetRenderState(const RenderState& state)
    {
        m_RenderState = state;
        if (m_State)
        {
            Renderer::Get<Renderer>()->SetMaterialRenderState(m_State, state);
        }
    }

    ShaderSettings& Material::GetShaderSettings()
    {
        return m_ShaderSettings;
    }

    UniformStorage& Material::GetUniformDefaults()
    {
        return m_UniformDefaults;
    }

    void Material::SetShaders(const std::vector<asset::AssetReference<asset::Shader>>& vertShaders,
                              const std::vector<asset::AssetReference<asset::Shader>>& fragShaders)
    {
        m_VertShaders = vertShaders;
        m_FragShaders = fragShaders;
    }

    void Material::AddShaderDefaults()
    {
        for (const auto* shaders : { &m_VertShaders, &m_FragShaders })
        {
            for (const auto& shader : *shaders)
            {
                if (!shader.IsSet())
                {
                    continue;
                }

                const auto asset = shader.GetAsset();
                for (const auto& [name, setting] : asset->GetSettingVariables())
                {
                    if (!setting.internal && !m_ShaderSettings.HasDefinition(name))
                    {
                        m_ShaderSettings.SetSettingDefault(name, setting.var.type);
                    }
                }
                for (const auto& [name, uniform] : asset->GetUniformVariables())
                {
                    if (!uniform.internal && !m_UniformDefaults.HasValue(name))
                    {
                        m_UniformDefaults.SetValueDefault(name, uniform.var.type);
                    }
                }
            }
        }
    }

    Material:: Material(const std::vector<asset::AssetReference<asset::Shader>>& vertShaders,
                        const std::vector<asset::AssetReference<asset::Shader>>& fragShaders)
        : m_VertShaders(vertShaders)
        , m_FragShaders(fragShaders)
    {
    }
}


