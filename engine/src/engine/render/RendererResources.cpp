#include "Renderer.h"

#include "FrameBuffer.h"
#include "IndexBuffer.h"
#include "MaterialInstancePlatformResources.h"
#include "MaterialPlatformResources.h"
#include "TextureResource.h"
#include "VertexBuffer.h"
#include "engine/asset/texture/Texture.h"

namespace se::render
{
    namespace
    {
        template <typename T>
        std::shared_ptr<T> DestroyWithLastHandle(std::shared_ptr<T> resources)
        {
            T* raw = resources.get();
            return std::shared_ptr<T>(raw, [resources = std::move(resources)](T* ptr) { ptr->DestroyPlatformResources(); });
        }
    }

    VertexBufferHandle Renderer::CreateVertexBuffer(const asset::StaticMesh& mesh)
    {
        auto buffer = VertexBuffer::CreateVertexBuffer(mesh);
        buffer->CreatePlatformResource();
        return m_Resources.Add<VertexBufferHandle>(std::move(buffer));
    }

    VertexBufferHandle Renderer::CreateVertexBuffer(const std::vector<debug::Line>& lines)
    {
        auto buffer = VertexBuffer::CreateVertexBuffer(lines);
        buffer->CreatePlatformResource();
        return m_Resources.Add<VertexBufferHandle>(std::move(buffer));
    }

    IndexBufferHandle Renderer::CreateIndexBuffer(const asset::StaticMesh& mesh)
    {
        auto buffer = IndexBuffer::CreateIndexBuffer(mesh);
        buffer->CreatePlatformResource();
        return m_Resources.Add<IndexBufferHandle>(std::move(buffer));
    }

    FrameBufferHandle Renderer::CreateFrameBuffer(const asset::texture::Format colorFormat,
                                                  const asset::texture::Format depthFormat,
                                                  const math::IntVec2& size,
                                                  const std::shared_ptr<asset::Texture>& depthTexture,
                                                  const size_t depthSlice)
    {
        return m_Resources.Add<FrameBufferHandle>(
            FrameBuffer::CreateFrameBuffer(colorFormat, depthFormat, size, depthTexture, depthSlice));
    }

    TextureResourceHandle Renderer::CreateTextureResource(const asset::Texture& texture)
    {
        auto resource = TextureResource::Create(texture);
        resource->CreatePlatformResources();
        return m_Resources.Add<TextureResourceHandle>(std::move(resource));
    }

    const std::map<VertexStreamType, VertexStream>& Renderer::GetVertexStreams(const VertexBufferHandle& vertexBuffer) const
    {
        static const std::map<VertexStreamType, VertexStream> empty = {};
        const auto buffer = Resolve(vertexBuffer);
        return buffer ? buffer->GetVertexStreams() : empty;
    }

    math::IntVec2 Renderer::GetFrameBufferSize(const FrameBufferHandle& frameBuffer) const
    {
        const auto resource = Resolve(frameBuffer);
        return resource ? resource->GetSize() : math::IntVec2(0, 0);
    }

    std::shared_ptr<asset::Texture> Renderer::GetFrameBufferColorTexture(const FrameBufferHandle& frameBuffer) const
    {
        const auto resource = Resolve(frameBuffer);
        return resource ? resource->GetColorTexture() : nullptr;
    }

    std::shared_ptr<asset::Texture> Renderer::GetFrameBufferDepthTexture(const FrameBufferHandle& frameBuffer) const
    {
        const auto resource = Resolve(frameBuffer);
        return resource ? resource->GetDepthTexture() : nullptr;
    }

    MaterialPlatformResourcesHandle Renderer::Register(std::shared_ptr<MaterialPlatformResources> resources)
    {
        return m_Resources.Add<MaterialPlatformResourcesHandle>(DestroyWithLastHandle(std::move(resources)));
    }

    MaterialInstancePlatformResourcesHandle Renderer::Register(std::shared_ptr<MaterialInstancePlatformResources> resources)
    {
        return m_Resources.Add<MaterialInstancePlatformResourcesHandle>(DestroyWithLastHandle(std::move(resources)));
    }

    std::shared_ptr<MaterialPlatformResources> Renderer::Resolve(const MaterialPlatformResourcesHandle& handle) const
    {
        return m_Resources.Get<MaterialPlatformResources>(handle);
    }

    std::shared_ptr<MaterialInstancePlatformResources> Renderer::Resolve(const MaterialInstancePlatformResourcesHandle& handle) const
    {
        return m_Resources.Get<MaterialInstancePlatformResources>(handle);
    }

    std::shared_ptr<TextureResource> Renderer::Resolve(const TextureResourceHandle& handle) const
    {
        return m_Resources.Get<TextureResource>(handle);
    }

    std::shared_ptr<VertexBuffer> Renderer::Resolve(const VertexBufferHandle& handle) const
    {
        return m_Resources.Get<VertexBuffer>(handle);
    }

    std::shared_ptr<IndexBuffer> Renderer::Resolve(const IndexBufferHandle& handle) const
    {
        return m_Resources.Get<IndexBuffer>(handle);
    }

    std::shared_ptr<FrameBuffer> Renderer::Resolve(const FrameBufferHandle& handle) const
    {
        return m_Resources.Get<FrameBuffer>(handle);
    }
}
