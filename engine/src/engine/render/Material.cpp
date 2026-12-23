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

    Material:: Material(const std::vector<asset::AssetReference<asset::Shader>>& vertShaders,
                        const std::vector<asset::AssetReference<asset::Shader>>& fragShaders)
        : m_VertShaders(vertShaders)
        , m_FragShaders(fragShaders)
    {
    }
}


