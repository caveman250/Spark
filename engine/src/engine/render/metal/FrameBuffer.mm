#include "FrameBuffer.h"
#import "engine/asset/texture/Texture.h"
#import "engine/math/math.h"
#import "engine/render/Renderer.h"
#import "engine/render/metal/TextureResource.h"
#include "engine/render/Renderer.h"
#import "MetalRenderer.h"
#include "engine/render/FrameBuffer.h"
#include "engine/profiling/Profiler.h"
#import <Metal/Metal.h>

namespace se::render
{
    std::shared_ptr<FrameBuffer> FrameBuffer::CreateFrameBuffer(asset::texture::Format colorFormat,
                                                                asset::texture::Format depthFormat,
                                                                const math::IntVec2& size,
                                                                const std::shared_ptr<asset::Texture>& depthTexture,
                                                                const size_t depthSlice)
    {
        return std::make_shared<metal::FrameBuffer>(colorFormat, depthFormat, size, depthTexture, depthSlice);
    }
}

namespace se::render::metal
{
    FrameBuffer::FrameBuffer(asset::texture::Format colorFormat,
                             asset::texture::Format depthFormat,
                             const math::IntVec2& size,
                             const std::shared_ptr<asset::Texture>& depthTexture,
                             const size_t depthSlice)
        : render::FrameBuffer(colorFormat, depthFormat, size, depthTexture, depthSlice)
    {
    }

    void FrameBuffer::PreRender()
    {
        SPARK_PROFILE_BEGIN_BLOCK("FrameBuffer::PreRender");
        auto renderer = Renderer::Get<MetalRenderer>();
        m_CurrentRenderPassDescriptor = [[MTLRenderPassDescriptor alloc] init];

        if (m_ColorTexture)
        {
            m_ColourAttachmentDescriptor = [[m_CurrentRenderPassDescriptor colorAttachments] objectAtIndexedSubscript:0];
            const auto& colorTextureResource = static_pointer_cast<TextureResource>(se::render::Renderer::Get<se::render::Renderer>()->Resolve(m_ColorTexture->GetPlatformResource()));
            [m_ColourAttachmentDescriptor setTexture:colorTextureResource->GetMetalResource()];
            [m_ColourAttachmentDescriptor setClearColor:MTLClearColorMake(m_ClearColour.x, m_ClearColour.y, m_ClearColour.z, m_ClearColour.w)];
            [m_ColourAttachmentDescriptor setLoadAction:MTLLoadActionClear];
            [m_ColourAttachmentDescriptor setStoreAction:MTLStoreActionStore];
        }

        if (m_DepthTexture)
        {
            MTLRenderPassDepthAttachmentDescriptor* depthAttachment = [m_CurrentRenderPassDescriptor depthAttachment];
            const auto& depthTextureResource = static_pointer_cast<TextureResource>(se::render::Renderer::Get<se::render::Renderer>()->Resolve(m_DepthTexture->GetPlatformResource()));
            [depthAttachment setTexture:depthTextureResource->GetMetalResource()];
            [depthAttachment setSlice:m_DepthSlice];
            [depthAttachment setLoadAction:MTLLoadActionClear];
            [depthAttachment setClearDepth:1.0];
            [depthAttachment setStoreAction:MTLStoreActionStore];
        }

        auto commandQueue = renderer->GetCommandQueue();
        m_CommandBuffer = [commandQueue commandBuffer];
        CreateEncoder();
    }

    void FrameBuffer::CreateEncoder()
    {
        m_RenderCommandEncoder = [m_CommandBuffer renderCommandEncoderWithDescriptor:m_CurrentRenderPassDescriptor];
        [m_RenderCommandEncoder setCullMode:MTLCullModeBack];
        [m_RenderCommandEncoder setFrontFacingWinding:m_DepthTexture && m_DepthTexture->IsCube()
            ? MTLWindingClockwise : MTLWindingCounterClockwise];
    }

    void FrameBuffer::Bind()
    {
    }

    void FrameBuffer::UnBind()
    {
    }

    void FrameBuffer::Commit()
    {
        [m_RenderCommandEncoder endEncoding];
        [m_CommandBuffer commit];
    }

    void FrameBuffer::SetClearColour(const math::Vec4& colour)
    {
        if (colour != m_ClearColour)
        {
            m_ClearColour = colour;
            [m_RenderCommandEncoder endEncoding];

            [m_ColourAttachmentDescriptor setClearColor:MTLClearColorMake(m_ClearColour.x, m_ClearColour.y, m_ClearColour.z, m_ClearColour.w)];

            CreateEncoder();
        }
    }

    void FrameBuffer::ReadPixels(std::vector<uint8_t>& outRgba)
    {
        [m_CommandBuffer waitUntilCompleted];

        const auto resource = static_pointer_cast<TextureResource>(se::render::Renderer::Get<se::render::Renderer>()->Resolve(m_ColorTexture->GetPlatformResource()));
        outRgba.resize(static_cast<size_t>(m_Size.x) * m_Size.y * 4);
        [resource->GetMetalResource() getBytes:outRgba.data()
                                   bytesPerRow:static_cast<NSUInteger>(m_Size.x) * 4
                                    fromRegion:MTLRegionMake2D(0, 0, m_Size.x, m_Size.y)
                                   mipmapLevel:0];

        if (m_ColorTexture->GetFormat() == asset::texture::Format::BGRA8)
        {
            for (size_t i = 0; i < outRgba.size(); i += 4)
            {
                std::swap(outRgba[i], outRgba[i + 2]);
            }
        }
    }
}
