#include "MaterialInstance.h"
#include "Material.h"

namespace se::render
{
    const UniformsHandle& MaterialInstance::GetUniformsHandle()
    {
        static std::mutex mutex;
        const std::lock_guard lock(mutex);
        if (!m_Uniforms)
        {
            m_Uniforms = Renderer::Get<Renderer>()->CreateUniforms(m_UniformStorage);
        }
        return m_Uniforms;
    }

    void MaterialInstance::PushUniforms()
    {
        if (m_Uniforms)
        {
            Renderer::Get<Renderer>()->SetUniforms(m_Uniforms, m_UniformStorage);
        }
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


