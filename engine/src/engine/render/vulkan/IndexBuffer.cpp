#include "IndexBuffer.h"

#if VULKAN_RENDERER

#include "VulkanRenderer.h"
#include <cstring>

namespace se::render
{
    std::shared_ptr<IndexBuffer> IndexBuffer::CreateIndexBuffer(const asset::StaticMesh& mesh)
    {
        return std::make_shared<vulkan::IndexBuffer>(mesh);
    }
}

namespace se::render::vulkan
{
    IndexBuffer::IndexBuffer(const asset::StaticMesh& mesh)
        : render::IndexBuffer(mesh)
    {
    }

    IndexBuffer::~IndexBuffer()
    {
        VulkanContext::Get().DeferDestroy([buffer = m_Buffer]
        {
            VulkanContext::Get().DestroyBuffer(buffer);
        });
    }

    void IndexBuffer::CreatePlatformResource()
    {
        const size_t size = m_Indices.size() * sizeof(uint32_t);
        m_Buffer = VulkanContext::Get().CreateBuffer(std::max<size_t>(size, 4), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        if (size > 0)
        {
            memcpy(m_Buffer.mapped, m_Indices.data(), size);
        }
    }

    void IndexBuffer::Bind()
    {
        vkCmdBindIndexBuffer(Renderer::Get<VulkanRenderer>()->GetCommandBuffer(), m_Buffer.buffer, 0, VK_INDEX_TYPE_UINT32);
    }
}

#endif
