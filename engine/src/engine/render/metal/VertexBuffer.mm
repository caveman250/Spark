#import "VertexBuffer.h"
#import "engine/render/metal/MetalRenderer.h"
#import <Metal/Metal.h>
#if METAL_RENDERER

namespace se::render
{
    std::shared_ptr<VertexBuffer> VertexBuffer::CreateVertexBuffer(const asset::StaticMesh& mesh)
    {
        return std::make_shared<metal::VertexBuffer>(mesh);
    }

    std::shared_ptr<VertexBuffer> VertexBuffer::CreateVertexBuffer(const std::vector<debug::Line>& lines)
    {
        return std::make_shared<metal::VertexBuffer>(lines);
    }
}

namespace se::render::metal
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
        Cleanup();
    }

    void VertexBuffer::CreatePlatformResource()
    {
        auto device = se::render::Renderer::Get<se::render::metal::MetalRenderer>()->GetDevice();

        static_assert(sizeof(float) == sizeof(int32_t));

        for (const auto& stream: m_VertexStreams | std::views::values)
        {
            const size_t stride = stream.stride;
            const size_t streamStride = stride == 3 ? 4 : stride;
            const size_t numElements = stream.GetElementCount();

            auto buffer = m_Buffers.emplace_back([device newBufferWithLength:numElements / stride * streamStride * sizeof(float) options:MTLStorageModeShared]);
            const auto* source = static_cast<const uint32_t*>(stream.GetData());
            auto* contents = static_cast<uint32_t*>([buffer contents]);
            for (size_t i = 0; i < numElements / stride; ++i)
            {
                uint32_t* dest = contents + i * streamStride;
                memcpy(dest, source + i * stride, stride * sizeof(uint32_t));
                if (stride < streamStride)
                {
                    memset(dest + stride, 0, (streamStride - stride) * sizeof(uint32_t));
                }
            }
        }
    }

    void VertexBuffer::Bind()
    {
        auto renderer = se::render::Renderer::Get<se::render::metal::MetalRenderer>();
        for (size_t i = 0; i < m_VertexStreams.size(); ++i)
        {
            [renderer->GetCurrentCommandEncoder() setVertexBuffer:m_Buffers[i] offset:0 atIndex:i];
        }
    }

    void VertexBuffer::Unbind()
    {
        // nothing to do?
    }

    void VertexBuffer::Cleanup()
    {
        for (const auto& buffer : m_Buffers)
        {
            [buffer release];
        }
        m_Buffers.clear();
    }
}
#endif
