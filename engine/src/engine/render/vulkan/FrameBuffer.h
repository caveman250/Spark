#pragma once

#include "VK_fwd.h"

#if VULKAN_RENDERER

#include "TextureResource.h"
#include "engine/render/FrameBuffer.h"

namespace se::render::vulkan
{
    class FrameBuffer : public render::FrameBuffer
    {
    public:
        using render::FrameBuffer::FrameBuffer;
        ~FrameBuffer() override;

        void PreRender() override;
        void Bind() override;
        void UnBind() override;
        void Commit() override {}
        void ReadPixels(std::vector<uint8_t>& outRgba) override;

        const std::shared_ptr<TextureResource>& GetColour() const { return m_Colour; }
        const std::shared_ptr<TextureResource>& GetDepth() const { return m_Depth; }
        VkImageView GetColourView() const { return m_ColourView; }
        VkImageView GetDepthView() const { return m_DepthView; }
        bool IsCube() const { return m_Depth && m_Depth->IsCube(); }
        bool ConsumeClear() { return std::exchange(m_NeedsClear, false); }

    private:
        std::shared_ptr<TextureResource> m_Colour;
        std::shared_ptr<TextureResource> m_Depth;
        VkImageView m_ColourView = VK_NULL_HANDLE;
        VkImageView m_DepthView = VK_NULL_HANDLE;
        bool m_NeedsClear = false;
    };
}

#endif
