#include "FrameBuffer.h"

#if VULKAN_RENDERER

#include "VulkanContext.h"
#include "VulkanRenderer.h"
#include "engine/asset/texture/Texture.h"

namespace se::render
{
    std::shared_ptr<FrameBuffer> FrameBuffer::CreateFrameBuffer(asset::texture::Format colorFormat,
                                                                asset::texture::Format depthFormat,
                                                                const math::IntVec2& size,
                                                                const std::shared_ptr<asset::Texture>& depthTexture,
                                                                const size_t depthSlice)
    {
        return std::make_shared<vulkan::FrameBuffer>(colorFormat, depthFormat, size, depthTexture, depthSlice);
    }
}

namespace se::render::vulkan
{
    FrameBuffer::~FrameBuffer()
    {
        VulkanContext::Get().DeferDestroy([colour = m_ColourView, depth = m_DepthView]
        {
            const auto device = VulkanContext::Get().GetDevice();
            vkDestroyImageView(device, colour, nullptr);
            vkDestroyImageView(device, depth, nullptr);
        });
    }

    void FrameBuffer::PreRender()
    {
        auto* renderer = Renderer::Get<VulkanRenderer>();
        if (m_ColorTexture && !m_Colour)
        {
            m_Colour = std::static_pointer_cast<TextureResource>(renderer->Resolve(m_ColorTexture->GetPlatformResource()));
            m_ColourView = m_Colour->CreateLayerView(0);
        }
        if (m_DepthTexture && !m_Depth)
        {
            m_Depth = std::static_pointer_cast<TextureResource>(renderer->Resolve(m_DepthTexture->GetPlatformResource()));
            m_DepthView = m_Depth->CreateLayerView(static_cast<uint32_t>(m_DepthSlice));
        }
        m_NeedsClear = true;
    }

    void FrameBuffer::Bind()
    {
        Renderer::Get<VulkanRenderer>()->BeginTarget(this);
    }

    void FrameBuffer::UnBind()
    {
        Renderer::Get<VulkanRenderer>()->EndTarget();
    }

    void FrameBuffer::ReadPixels(std::vector<uint8_t>& outRgba)
    {
        outRgba.clear();
        if (m_Colour)
        {
            Renderer::Get<VulkanRenderer>()->ReadPixels(*this, outRgba);
        }
    }
}

#endif
