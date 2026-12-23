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
        [m_FrameDrawable release];
        [m_CurrentRenderPassDescriptor release];
        [m_Device release];
        [m_CommandQueue release];
    }

    void MetalRenderer::Init()
    {
        m_Device = MTLCreateSystemDefaultDevice();
        m_CommandQueue = [m_Device newCommandQueue];
    }

    void MetalRenderer::PrepareFrame()
    {
        SPARK_PROFILE_BEGIN_BLOCK("release");
        [m_CurrentRenderPassDescriptor release];
        m_CurrentRenderPassDescriptor = nil;
        [m_FrameDrawable release];
        m_FrameDrawable = nil;
        SPARK_PROFILE_END_BLOCK

        auto macWindow = static_cast<se::mac::Window*>(Application::Get()->GetWindow());
        auto nativeWindow = macWindow->GetNativeWindow();
        auto view = [nativeWindow contentView];
        SPARK_PROFILE_BEGIN_BLOCK("Aquire render pass descriptor");
        m_CurrentRenderPassDescriptor = [[view currentRenderPassDescriptor] retain];
        SPARK_PROFILE_END_BLOCK
        SPARK_PROFILE_BEGIN_BLOCK("Aquire frame drawable");
        m_FrameDrawable = [[view currentDrawable] retain];
        SPARK_PROFILE_END_BLOCK
    }

    void MetalRenderer::Render()
    {
        @autoreleasepool
        {
            SPARK_PROFILE_BEGIN_BLOCK("MetalRenderer::Render");
            if (!m_FrameDrawable || !m_CurrentRenderPassDescriptor)
            {
                [m_CurrentRenderPassDescriptor release];
                m_CurrentRenderPassDescriptor = nil;
                [m_FrameDrawable release];
                m_FrameDrawable = nil;
                return;
            }

            auto& frameResourcesFree = m_FrameResourcesFree[m_RenderFrame];
            SPARK_PROFILE_BEGIN_BLOCK("Wait for GPU");
            frameResourcesFree.acquire();
            SPARK_PROFILE_END_BLOCK;

            m_CommandBuffer = [[m_CommandQueue commandBuffer] retain];
            auto* semaphore = &frameResourcesFree;
            [m_CommandBuffer addCompletedHandler:^(id<MTLCommandBuffer>) { semaphore->release(); }];
            SPARK_PROFILE_BEGIN_BLOCK("Create Command Encoder");
            m_CommandEncoder = [m_CommandBuffer renderCommandEncoderWithDescriptor:m_CurrentRenderPassDescriptor];
            SPARK_PROFILE_END_BLOCK;

            SPARK_PROFILE_BEGIN_BLOCK("Set Render State");
            [m_CommandEncoder setFrontFacingWinding:MTLWindingCounterClockwise];
            SPARK_PROFILE_END_BLOCK;

            Renderer::Render();

            SPARK_PROFILE_BEGIN_BLOCK("End Encoding");
            [m_CommandEncoder endEncoding];
            [m_CommandBuffer presentDrawable:m_FrameDrawable];
            [m_CommandBuffer commit];
            [m_CommandBuffer release];
            m_CommandBuffer = nil;
            [m_CurrentRenderPassDescriptor release];
            m_CurrentRenderPassDescriptor = nil;
            [m_FrameDrawable release];
            m_FrameDrawable = nil;
            m_CommandEncoder = nil;
            m_CachedRenderState = {};
            SPARK_PROFILE_END_BLOCK;
        }
    }

    void MetalRenderer::EndFrame()
    {
        @autoreleasepool
        {
            Renderer::EndFrame();
        }
    }

    MTLRenderCommandEncoderPtr MetalRenderer::GetCurrentCommandEncoder() const
    {
        if (const auto frameBuffer = Resolve(m_Frames[m_RenderFrame].renderGroups[m_ActiveRenderGroup].frameBuffer))
        {
            return static_cast<se::render::metal::FrameBuffer*>(frameBuffer.get())->GetRenderCommandEncoder();
        }
        return m_CommandEncoder;
    }

    bool MetalRenderer::SupportsMultiThreadedRendering() const
    {
        return true;
    }

    void MetalRenderer::SetClearColour(const math::Vec4& colour)
    {
        if (const auto frameBuffer = Resolve(m_Frames[m_RenderFrame].renderGroups[m_ActiveRenderGroup].frameBuffer))
        {
            return static_cast<metal::FrameBuffer*>(frameBuffer.get())->SetClearColour(colour);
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
