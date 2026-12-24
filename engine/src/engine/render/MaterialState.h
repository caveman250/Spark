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
        void SetDesc(const MaterialDesc& desc) { m_Desc = desc; }
        void SetRenderState(const RenderState& renderState) { m_Desc.renderState = renderState; }

        const RenderState& GetRenderState() const { return m_Desc.renderState; }
        const LightSetup& GetCachedLightSetup() const { return m_CachedLightSetup; }
        const std::shared_ptr<MaterialPlatformResources>& GetPlatformResources() const { return m_PlatformResources; }
        const std::map<std::string, asset::SerializedVariable>& GetVertUniforms() const { return m_VertUniforms; }
        const std::map<std::string, asset::SerializedVariable>& GetFragUniforms() const { return m_FragUniforms; }
        const std::string& GetSharedLayoutKey() const { return m_SharedLayoutKey; }

    private:
        void CreatePlatformResources(const VertexBuffer& vb);
        void DestroyPlatformResources();

        MaterialDesc m_Desc = {};
        std::shared_ptr<MaterialPlatformResources> m_PlatformResources = nullptr;
        bool m_PlatformResourcesCreated = false;
        LightSetup m_CachedLightSetup = {};
        std::map<std::string, asset::SerializedVariable> m_VertUniforms = {};
        std::map<std::string, asset::SerializedVariable> m_FragUniforms = {};
        std::string m_SharedLayoutKey = {};
    };
}
