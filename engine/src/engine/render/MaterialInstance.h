#pragma once
#include "UniformStorage.h"
#include "engine/asset/shader/ast/Types.h"
#include "Material.h"
#include "Renderer.h"
#include "ResourceHandle.h"

namespace se::asset::shader::ast
{
    enum class Type;
}

namespace se::render
{
    class MaterialInstance : public asset::Asset
    {
        SPARK_CLASS()
    public:
        MaterialInstance() = default;
        ~MaterialInstance() override = default;
        explicit MaterialInstance(const asset::AssetReference<Material>& material);
        explicit MaterialInstance(const std::shared_ptr<Material>& material);
        MaterialInstance(const MaterialInstance& other);

        template <typename T>
        void SetUniform(const std::string& name, int count, const T* value, bool internal = false);

        template <typename T>
        const T* GetUniform(const std::string& name);

        UniformStorage& GetUniforms() { return m_UniformStorage; }

        const std::shared_ptr<Material>& GetMaterial();
        const UniformsHandle& GetUniformsHandle();
        void PushUniforms();

    protected:
        SPARK_MEMBER(Serialized)
        asset::AssetReference<Material> m_Material = {};

        std::shared_ptr<Material> m_MaterialHandle = {};

        SPARK_MEMBER(Serialized)
        UniformStorage m_UniformStorage = {};

        UniformsHandle m_Uniforms = {};
    };

    template <typename T>
    void MaterialInstance::SetUniform(const std::string& name, int count, const T* value, bool internal)
    {
        if (m_UniformStorage.SetValue(name, count, value, internal) && m_Uniforms)
        {
            Renderer::Get<Renderer>()->SetUniform(m_Uniforms, name, count, value, internal);
        }
    }

    template<typename T>
    const T* MaterialInstance::GetUniform(const std::string& name)
    {
        return m_UniformStorage.GetValue<T>(name);
    }
}
