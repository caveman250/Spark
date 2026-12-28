#pragma once

#include "engine/render/FrameBuffer.h"
#include "MTL_fwd.h"

#if METAL_RENDERER

namespace se::math
{
    struct IntVec2;
}

namespace se::asset
{
    class Texture;
}

namespace se::render::metal
{
    class FrameBuffer : public render::FrameBuffer
    {
    public:
        FrameBuffer(asset::texture::Format colorFormat,
                    asset::texture::Format depthFormat,
                    const math::IntVec2&,
                    const std::shared_ptr<asset::Texture>& depthTexture = nullptr,
                    size_t depthSlice = 0);
        MTLRenderCommandEncoderPtr GetRenderCommandEncoder() const
        {
            return m_RenderCommandEncoder;
        }

        void SetClearColour(const math::Vec4& colour);

        MTLCommandBufferPtr GetCommandBuffer() const { return m_CommandBuffer; }

    private:
        void CreateEncoder();

        void PreRender() override;
        void Bind() override;
        void UnBind() override;
        void Commit() override;
        void ReadPixels(std::vector<uint8_t>& outRgba) override;

        MTLCommandBufferPtr m_CommandBuffer = nullptr;
        MTLRenderCommandEncoderPtr m_RenderCommandEncoder = nullptr;
        MTLRenderPassDescriptorPtr m_CurrentRenderPassDescriptor = nullptr;
        MTLRenderPassColorAttachmentDescriptorPtr m_ColourAttachmentDescriptor = nullptr;
        math::Vec4 m_ClearColour = {};
    };
}

#endif
