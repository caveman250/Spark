#include "TextureResource.h"

#if VULKAN_RENDERER

#include "VulkanContext.h"
#include "engine/asset/texture/Mipmap.h"
#include "engine/asset/texture/Texture.h"
#include "engine/profiling/Profiler.h"
#include <cstring>

namespace se::render
{
    std::shared_ptr<TextureResource> TextureResource::Create(const asset::Texture& texture)
    {
        return std::make_shared<vulkan::TextureResource>(texture);
    }
}

namespace se::render::vulkan
{
    VkFormat TextureFormatToVkFormat(const asset::texture::Format format)
    {
        switch (format)
        {
            case asset::texture::Format::None:
                return VK_FORMAT_UNDEFINED;
            case asset::texture::Format::R8:
                return VK_FORMAT_R8_UNORM;
            case asset::texture::Format::BGRA8:
                return VK_FORMAT_B8G8R8A8_UNORM;
            case asset::texture::Format::RGBA8:
                return VK_FORMAT_R8G8B8A8_UNORM;
            case asset::texture::Format::DXT5:
                return VK_FORMAT_BC3_UNORM_BLOCK;
            case asset::texture::Format::BC7:
                return VK_FORMAT_BC7_UNORM_BLOCK;
            case asset::texture::Format::Depth16:
                return VK_FORMAT_D16_UNORM;
            case asset::texture::Format::Depth32:
                return VK_FORMAT_D32_SFLOAT;
        }
        SPARK_ASSERT(false, "Unsupported texture format");
        return VK_FORMAT_UNDEFINED;
    }

    VkImageAspectFlags TextureResource::GetAspect() const
    {
        return IsDepth() ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    }

    void TextureResource::CreatePlatformResources()
    {
        SPARK_PROFILE_FUNCTION();
        auto& context = VulkanContext::Get();
        const auto device = context.GetDevice();
        const uint32_t layers = m_IsCube ? 6 : 1;
        const uint32_t mipCount = std::max<uint32_t>(static_cast<uint32_t>(m_MipData.size()), 1);

        auto imageInfo = VkStruct<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);
        imageInfo.flags = m_IsCube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.format = GetVkFormat();
        imageInfo.extent = { static_cast<uint32_t>(m_Width), static_cast<uint32_t>(m_Height), 1 };
        imageInfo.mipLevels = mipCount;
        imageInfo.arrayLayers = layers;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (m_Usage != asset::texture::Usage::Read)
        {
            imageInfo.usage |= IsDepth() ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        }
        VK_CHECK(vkCreateImage(device, &imageInfo, nullptr, &m_Image));

        VkMemoryRequirements requirements;
        vkGetImageMemoryRequirements(device, m_Image, &requirements);
        auto allocateInfo = VkStruct<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);
        allocateInfo.allocationSize = requirements.size;
        allocateInfo.memoryTypeIndex = context.FindMemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VK_CHECK(vkAllocateMemory(device, &allocateInfo, nullptr, &m_Memory));
        VK_CHECK(vkBindImageMemory(device, m_Image, m_Memory, 0));

        auto viewInfo = VkStruct<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
        viewInfo.image = m_Image;
        viewInfo.viewType = m_IsCube ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = imageInfo.format;
        viewInfo.subresourceRange = { GetAspect(), 0, mipCount, 0, layers };
        VK_CHECK(vkCreateImageView(device, &viewInfo, nullptr, &m_View));

        VkDeviceSize uploadSize = 0;
        std::vector<VkBufferImageCopy> copies;
        for (uint32_t level = 0; level < m_MipData.size(); ++level)
        {
            const auto& mip = m_MipData[level];
            VkBufferImageCopy copy = {};
            copy.bufferOffset = uploadSize;
            copy.imageSubresource = { GetAspect(), level, 0, 1 };
            copy.imageExtent = { static_cast<uint32_t>(mip.m_SizeX), static_cast<uint32_t>(mip.m_SizeY), 1 };
            copies.push_back(copy);
            // offsets have to be a multiple of the block size.
            uploadSize += (mip.m_Data.GetSize() + 15) / 16 * 16;
        }

        Buffer staging = {};
        if (uploadSize > 0)
        {
            staging = context.CreateBuffer(uploadSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
            for (size_t level = 0; level < m_MipData.size(); ++level)
            {
                memcpy(staging.mapped + copies[level].bufferOffset, m_MipData[level].m_Data.GetData(), m_MipData[level].m_Data.GetSize());
            }
        }

        context.ImmediateSubmit([&](const VkCommandBuffer commandBuffer)
        {
            VulkanContext::TransitionImage(commandBuffer, m_Image, GetAspect(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            const VkImageSubresourceRange range = { GetAspect(), 0, mipCount, 0, layers };
            if (!copies.empty())
            {
                vkCmdCopyBufferToImage(commandBuffer, staging.buffer, m_Image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                       static_cast<uint32_t>(copies.size()), copies.data());
            }
            else if (IsDepth())
            {
                const VkClearDepthStencilValue depth = { 1.f, 0 };
                vkCmdClearDepthStencilImage(commandBuffer, m_Image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &depth, 1, &range);
            }
            else if (!asset::texture::IsCompressedFormat(m_Format))
            {
                const VkClearColorValue colour = {};
                vkCmdClearColorImage(commandBuffer, m_Image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &colour, 1, &range);
            }
            VulkanContext::TransitionImage(commandBuffer, m_Image, GetAspect(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        });

        if (uploadSize > 0)
        {
            context.DestroyBuffer(staging);
        }
        render::TextureResource::CreatePlatformResources();
    }

    VkImageView TextureResource::CreateLayerView(const uint32_t layer) const
    {
        auto viewInfo = VkStruct<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
        viewInfo.image = m_Image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = GetVkFormat();
        viewInfo.subresourceRange = { GetAspect(), 0, 1, layer, 1 };
        VkImageView view = VK_NULL_HANDLE;
        VK_CHECK(vkCreateImageView(VulkanContext::Get().GetDevice(), &viewInfo, nullptr, &view));
        return view;
    }

    TextureResource::~TextureResource()
    {
        VulkanContext::Get().DeferDestroy([image = m_Image, memory = m_Memory, view = m_View]
        {
            const auto device = VulkanContext::Get().GetDevice();
            vkDestroyImageView(device, view, nullptr);
            vkDestroyImage(device, image, nullptr);
            vkFreeMemory(device, memory, nullptr);
        });
    }
}

#endif
