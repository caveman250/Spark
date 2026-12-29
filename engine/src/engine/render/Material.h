#pragma once
#include "MaterialState.h"
#include "ResourceHandle.h"
#include "RenderState.h"
#include "UniformStorage.h"
#include "engine/asset/AssetReference.h"
#include "engine/asset/shader/Shader.h"
#include "engine/asset/shader/ShaderSettings.h"
#include "engine/asset/texture/Format.h"

namespace se::asset::shader::ast
{
    enum class Type;
}

namespace se::render
{
    class Material : public asset::Asset
    {
        SPARK_CLASS()
    public:
        Material() = default;
        Material(const std::vector<asset::AssetReference<asset::Shader>>& vertShaders,
                const std::vector<asset::AssetReference<asset::Shader>>& fragShaders);

        ~Material() override = default;

        bool IsDataAsset() const override { return true; }

        void SetRenderState(const RenderState& state);
        ShaderSettings& GetShaderSettings();
        const RenderState& GetRenderState() const { return m_RenderState; }
        asset::texture::Format GetColorFormat() const { return m_ColorFormat; }
        asset::texture::Format GetDepthFormat() const { return m_DepthFormat; }

        MaterialDesc CreateDesc();
        const MaterialStateHandle& GetStateHandle();
        void PushState();

        UniformStorage& GetUniformDefaults();
        void SetShaders(const std::vector<asset::AssetReference<asset::Shader>>& vertShaders,
                const std::vector<asset::AssetReference<asset::Shader>>& fragShaders);
        void AddShaderDefaults();

        const std::vector<asset::AssetReference<asset::Shader>>& GetVertShaders() const { return m_VertShaders; }
        const std::vector<asset::AssetReference<asset::Shader>>& GetFragShaders() const { return m_FragShaders; }

    protected:
        SPARK_MEMBER(Serialized)
        std::vector<asset::AssetReference<asset::Shader>> m_VertShaders = {};

        SPARK_MEMBER(Serialized)
        std::vector<asset::AssetReference<asset::Shader>> m_FragShaders = {};

        SPARK_MEMBER(Serialized)
        RenderState m_RenderState = {};

        SPARK_MEMBER(Serialized)
        ShaderSettings m_ShaderSettings = {}; // ignored after platform resources have been created.

        SPARK_MEMBER(Serialized)
        UniformStorage m_UniformDefaults = {};

        SPARK_MEMBER(Serialized)
        asset::texture::Format m_ColorFormat = asset::texture::Format::BGRA8;

        SPARK_MEMBER(Serialized)
        asset::texture::Format m_DepthFormat = asset::texture::Format::Depth32;


        MaterialStateHandle m_State = {};
    };
}
