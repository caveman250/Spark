#pragma once

#include "LightSetup.h"
#include "RenderState.h"
#include "spark.h"
#include "engine/asset/shader/Shader.h"
#include "engine/asset/shader/ShaderSettings.h"
#include "engine/asset/texture/Format.h"

namespace se::render
{
    class MaterialPlatformResources;
    class VertexBuffer;

    struct MaterialDesc
    {
        RenderState renderState = {};
        ShaderSettings shaderSettings = {};
        std::vector<std::shared_ptr<asset::Shader>> vertShaders = {};
        std::vector<std::shared_ptr<asset::Shader>> fragShaders = {};
        asset::texture::Format colorFormat = asset::texture::Format::BGRA8;
        asset::texture::Format depthFormat = asset::texture::Format::Depth32;
    };

    class MaterialState
    {
    public:
        MaterialState(const MaterialDesc& desc, std::shared_ptr<MaterialPlatformResources> platformResources);
        ~MaterialState();

        void Bind(const VertexBuffer& vb);
#if SPARK_EDITOR
        std::string Compile(const VertexBuffer& vb);
        bool CanDraw() const;
        uint32_t GetGeneration() const { return m_Generation; }
#endif
        void SetDesc(const MaterialDesc& desc) { m_Desc = desc; }
        void SetRenderState(const RenderState& renderState) { m_Desc.renderState = renderState; }

        const RenderState& GetRenderState() const { return m_Desc.renderState; }
        const LightSetup& GetCachedLightSetup() const { return m_Variant->lightSetup; }
        const std::shared_ptr<MaterialPlatformResources>& GetPlatformResources() const { return m_Variant->platformResources; }
        const std::map<std::string, asset::SerializedVariable>& GetVertUniforms() const { return m_Variant->vertUniforms; }
        const std::map<std::string, asset::SerializedVariable>& GetFragUniforms() const { return m_Variant->fragUniforms; }
        const std::string& GetSharedLayoutKey() const { return m_Variant->sharedLayoutKey; }

    private:
        using LightCounts = std::array<size_t, 4>;

        struct Variant
        {
            std::shared_ptr<MaterialPlatformResources> platformResources = nullptr;
            bool created = false;
            LightSetup lightSetup = {};
            std::map<std::string, asset::SerializedVariable> vertUniforms = {};
            std::map<std::string, asset::SerializedVariable> fragUniforms = {};
            std::string sharedLayoutKey = {};
        };

        void SelectVariant(const LightSetup& lightSetup);
        void CreatePlatformResources(const VertexBuffer& vb);
#if SPARK_EDITOR
        void CheckShaderRevisions();
#endif

        MaterialDesc m_Desc = {};
        std::map<LightCounts, Variant> m_Variants = {};
        Variant* m_Variant = nullptr;
#if SPARK_EDITOR
        uint32_t m_ShaderRevision = 0;
        uint32_t m_Generation = 0;
#endif
    };
}
