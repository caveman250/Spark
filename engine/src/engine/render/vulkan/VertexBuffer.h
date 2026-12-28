#pragma once

#include "VK_fwd.h"

#if VULKAN_RENDERER

#include "VulkanContext.h"
#include "engine/render/VertexBuffer.h"

namespace se::render::vulkan
{
    class VertexBuffer : public render::VertexBuffer
    {
    public:
        VertexBuffer(const asset::StaticMesh& mesh);
        explicit VertexBuffer(const std::vector<debug::Line>& lines);
        ~VertexBuffer() override;

        void CreatePlatformResource() override;
        void Bind() override;
        void Unbind() override {}

        // assumes at most 8 streams of at most 4 components, 4 bits are used for each.
        uint32_t GetLayoutKey() const { return m_LayoutKey; }

    private:
        std::vector<Buffer> m_Buffers;
        uint32_t m_LayoutKey = 0;
    };
}

#endif
