#pragma once
#include "engine/render/render_fwd.h"
#include "MTL_fwd.h"

#if METAL_RENDERER
#include "engine/render/Renderer.h"

#include <semaphore>

namespace se::render::metal
{
    class MetalRenderer : public Renderer
    {
    public:
        MetalRenderer();
        ~MetalRenderer() override;
        RenderAPI GetRenderAPIType() const override { return RenderAPI::Metal; }
        void Init() override;
        void PrepareFrame() override;
        void Render() override;
        void EndFrame() override;
        bool SupportsMultiThreadedRendering() const override;

        void BeginDebugEvent(const char* name) override;
        void EndDebugEvent() override;
        void SetViewport(const RenderViewport& viewport) override;

        void SetClearColour(const math::Vec4& colour);

        MTLDevicePtr GetDevice() const { return m_Device; }
        MTLRenderCommandEncoderPtr GetCurrentCommandEncoder() const;
        MTLCommandQueuePtr GetCommandQueue() const { return m_CommandQueue; }

    private:
        MTLDevicePtr m_Device = nullptr;
        MTLCommandQueuePtr m_CommandQueue = nullptr;
        MTLCommandBufferPtr m_CommandBuffer = nullptr;
        MTLDrawablePtr m_FrameDrawable = nullptr;
        MTLRenderCommandEncoderPtr m_CommandEncoder = nullptr;
        MTLRenderPassDescriptorPtr m_CurrentRenderPassDescriptor = nullptr;
        std::binary_semaphore m_FrameResourcesFree[FrameCount] = { std::binary_semaphore{1}, std::binary_semaphore{1} };
    };
}
#endif
