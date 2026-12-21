#import "MetalRenderer.h"
#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#include "platform/mac/Window.h"
#import "engine/Application.h"
#include "engine/render/metal/FrameBuffer.h"


#if METAL_RENDERER

namespace se::render::metal
{
    MetalRenderer::MetalRenderer()
    {
    }

    MetalRenderer::~MetalRenderer()
    {
        [m_Device release];
        [m_CommandQueue release];
    }

    void MetalRenderer::Init()
    {
        m_Device = MTLCreateSystemDefaultDevice();
        m_CommandQueue = [m_Device newCommandQueue];
    }

    void MetalRenderer::Render()
    {
        EASY_BLOCK("MetalRenderer::Render");
        m_CommandBuffer = [m_CommandQueue commandBuffer];

        auto macWindow = static_cast<se::mac::Window*>(Application::Get()->GetWindow());
        auto nativeWindow = macWindow->GetNativeWindow();
        auto view = [nativeWindow contentView];
        EASY_BLOCK("Create Command Encoder");
        m_CurrentRenderPassDescriptor = [view currentRenderPassDescriptor];
        m_CommandEncoder = [m_CommandBuffer renderCommandEncoderWithDescriptor:m_CurrentRenderPassDescriptor];
        EASY_END_BLOCK;

        EASY_BLOCK("Set Render State");
        [m_CommandEncoder setFrontFacingWinding:MTLWindingCounterClockwise];
        EASY_END_BLOCK;

        Renderer::Render();

        EASY_BLOCK("End Encoding");
        [m_CommandEncoder endEncoding];
        [m_CommandBuffer presentDrawable:[view currentDrawable]];
        [m_CommandBuffer commit];
        m_CachedRenderState = {};
        EASY_END_BLOCK;
    }

    MTLRenderCommandEncoderPtr MetalRenderer::GetCurrentCommandEncoder() const
    {
        auto* frameBuffer = m_RenderGroups[m_ActiveRenderGroup].frameBuffer.get();
        if (frameBuffer)
        {
            return static_cast<se::render::metal::FrameBuffer*>(frameBuffer)->GetRenderCommandEncoder();
        }
        return m_CommandEncoder;
    }

    bool MetalRenderer::SupportsMultiThreadedRendering() const
    {
        return true;
    }

    void MetalRenderer::SetClearColour(const math::Vec4& colour)
    {
        auto* frameBuffer = m_RenderGroups[m_ActiveRenderGroup].frameBuffer.get();
        if (frameBuffer)
        {
            return static_cast<metal::FrameBuffer*>(frameBuffer)->SetClearColour(colour);
        }
    }

    void MetalRenderer::BeginDebugEvent(const char* name)
    {
        [GetCurrentCommandEncoder() pushDebugGroup:[NSString stringWithUTF8String:name]];
    }

    void MetalRenderer::EndDebugEvent()
    {
        [GetCurrentCommandEncoder() popDebugGroup];
    }

    void MetalRenderer::SetViewport(const RenderViewport& viewport)
    {
        const MTLViewport metalViewport = {
            static_cast<double>(viewport.x),
            static_cast<double>(viewport.y),
            static_cast<double>(viewport.width),
            static_cast<double>(viewport.height),
            0.0,
            1.0
        };
        [GetCurrentCommandEncoder() setViewport:metalViewport];
    }
}
#endif
