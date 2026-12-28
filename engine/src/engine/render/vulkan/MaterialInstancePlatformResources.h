#pragma once

#include "VK_fwd.h"

#if VULKAN_RENDERER

#include "ShaderLayout.h"
#include "VulkanContext.h"
#include "engine/render/MaterialInstancePlatformResources.h"

namespace se::render
{
    class TextureResource;
}

namespace se::render::vulkan
{
    class MaterialInstancePlatformResources : public render::MaterialInstancePlatformResources
    {
    public:
        ~MaterialInstancePlatformResources() override { ReleaseSets(); }

        void Bind(const render::VertexBuffer& vb) override;
        void CreatePlatformResources(const MaterialState& material) override;
        void DestroyPlatformResources() override;
        void SetUniformInternal(const std::string& name,
            asset::shader::ast::AstType type,
            int count,
            const void* value,
            const MaterialState& material) override;

        VkDescriptorSet GetDescriptorSet(const render::TextureResource* target, uint32_t* offsets, uint32_t& offsetCount);

    private:
        struct Block
        {
            uint32_t binding = 0;
            BlockLayout layout;
            uint32_t offset = 0;
        };

        // sets stay valid until the textures change. One is needed for each buffer the uniforms can be in.
        struct CachedSet
        {
            VkBuffer buffer = VK_NULL_HANDLE;
            const render::TextureResource* excluded = nullptr;
            DescriptorSet descriptors;
        };

        struct Textures
        {
            SamplerBinding sampler;
            std::vector<std::shared_ptr<render::TextureResource>> resources;
        };

        void AddBlock(uint32_t binding, const BlockLayout& layout);
        void SetTextures(const std::string& name, asset::shader::ast::AstType type, int count, const void* value);
        DescriptorSet WriteSet(VkBuffer buffer, const render::TextureResource* excluded);
        void ReleaseSets();

        std::vector<Block> m_Blocks;
        std::vector<uint8_t> m_Data;
        std::map<std::string, Textures> m_Textures;
        std::vector<const render::TextureResource*> m_DepthTextures;
        VkDescriptorSetLayout m_SetLayout = VK_NULL_HANDLE;
        std::vector<CachedSet> m_Sets;
        VkBuffer m_Buffer = VK_NULL_HANDLE;
        uint32_t m_BufferOffset = 0;
        uint64_t m_UploadedFrame = 0;
    };
}

#endif
