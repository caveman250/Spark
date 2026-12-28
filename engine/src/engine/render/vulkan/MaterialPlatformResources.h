#pragma once

#include "VK_fwd.h"

#if VULKAN_RENDERER

#include "ShaderLayout.h"
#include "engine/render/MaterialPlatformResources.h"

namespace se::render
{
    class MaterialState;
}

namespace se::render::vulkan
{
    class VertexBuffer;

    class MaterialPlatformResources : public render::MaterialPlatformResources
    {
    public:
        ~MaterialPlatformResources() override { MaterialPlatformResources::DestroyPlatformResources(); }

        void Bind() override {}
        void CreatePlatformResources(const std::string& vert,
            const std::string& frag,
            const RenderState& rs,
            asset::texture::Format colorFormat,
            asset::texture::Format depthFormat) override;
        void DestroyPlatformResources() override;

        void ApplyDepthStencil(const RenderState&) override {}
        void ApplyBlendMode(BlendMode, BlendMode) override {}
        void ApplyCullMode(CullMode) override {}

        bool IsValid() const { return m_VertexShader != VK_NULL_HANDLE && m_FragmentShader != VK_NULL_HANDLE; }
        const ProgramLayout& GetLayout(const MaterialState& material);
        VkPipeline GetPipeline(const MaterialState& material, const VertexBuffer& vertexBuffer,
                               VkFormat colourFormat, VkFormat depthFormat);

    private:
        VkShaderModule m_VertexShader = VK_NULL_HANDLE;
        VkShaderModule m_FragmentShader = VK_NULL_HANDLE;
        std::optional<ProgramLayout> m_Layout;
        std::unordered_map<uint64_t, VkPipeline> m_Pipelines;
    };
}

#endif
