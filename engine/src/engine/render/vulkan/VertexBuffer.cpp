#include "VertexBuffer.h"

#if VULKAN_RENDERER

#include "VulkanRenderer.h"
#include <cstring>

namespace se::render
{
    std::shared_ptr<VertexBuffer> VertexBuffer::CreateVertexBuffer(const asset::StaticMesh& mesh)
    {
        return std::make_shared<vulkan::VertexBuffer>(mesh);
    }

    std::shared_ptr<VertexBuffer> VertexBuffer::CreateVertexBuffer(const std::vector<debug::Line>& lines)
    {
        return std::make_shared<vulkan::VertexBuffer>(lines);
    }
}

namespace se::render::vulkan
{
    VertexBuffer::VertexBuffer(const asset::StaticMesh& mesh)
        : render::VertexBuffer(mesh)
    {
    }

    VertexBuffer::VertexBuffer(const std::vector<debug::Line>& lines)
        : render::VertexBuffer(lines)
    {
    }

    VertexBuffer::~VertexBuffer()
    {
        VulkanContext::Get().DeferDestroy([buffers = m_Buffers]
        {
            for (const auto& buffer : buffers)
            {
                VulkanContext::Get().DestroyBuffer(buffer);
            }
        });
    }

    void VertexBuffer::CreatePlatformResource()
    {
        static_assert(sizeof(float) == sizeof(int32_t));
        uint32_t shift = 0;
        for (const auto& stream : m_VertexStreams | std::views::values)
        {
            const size_t size = stream.GetElementCount() * sizeof(float);
            auto buffer = VulkanContext::Get().CreateBuffer(std::max<size_t>(size, 4), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            if (size > 0)
            {
                memcpy(buffer.mapped, stream.GetData(), size);
            }
            m_Buffers.push_back(buffer);

            m_LayoutKey |= static_cast<uint32_t>(stream.stride | (stream.IsInteger() ? 8 : 0)) << shift;
            shift += 4;
        }
    }

    void VertexBuffer::Bind()
    {
        const auto commandBuffer = Renderer::Get<VulkanRenderer>()->GetCommandBuffer();
        const VkDeviceSize offset = 0;
        for (uint32_t i = 0; i < m_Buffers.size(); ++i)
        {
            vkCmdBindVertexBuffers(commandBuffer, i, 1, &m_Buffers[i].buffer, &offset);
        }
    }
}

#endif
