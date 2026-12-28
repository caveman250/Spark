#pragma once

#include "VK_fwd.h"

#if VULKAN_RENDERER

#include "engine/render/TextureResource.h"

namespace se::render::vulkan
{
    VkFormat TextureFormatToVkFormat(asset::texture::Format format);

    // Images are kept in the shader read layout, other than while they're being rendered to.
    class TextureResource : public render::TextureResource
    {
    public:
        TextureResource(const asset::Texture& texture) : render::TextureResource(texture) {}
        ~TextureResource() override;

        void CreatePlatformResources() override;
        void Bind(size_t) override {}

        VkImage GetImage() const { return m_Image; }
        VkImageView GetView() const { return m_View; }
        VkFormat GetVkFormat() const { return TextureFormatToVkFormat(m_Format); }
        VkImageAspectFlags GetAspect() const;
        bool IsDepth() const { return asset::texture::IsDepthFormat(m_Format); }
        // a view of a single layer, for rendering to. Owned by the caller.
        VkImageView CreateLayerView(uint32_t layer) const;

    private:
        VkImage m_Image = VK_NULL_HANDLE;
        VkDeviceMemory m_Memory = VK_NULL_HANDLE;
        VkImageView m_View = VK_NULL_HANDLE;
    };
}

#endif
