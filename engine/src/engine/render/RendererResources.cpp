#include "Renderer.h"

#include "FrameBuffer.h"
#include "IndexBuffer.h"
#include "MaterialPlatformResources.h"
#include "MaterialState.h"
#include "TextureResource.h"
#include "UniformState.h"
#include "VertexBuffer.h"
#include "engine/asset/texture/Texture.h"

namespace se::render
{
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

    MaterialStateHandle Renderer::CreateMaterialState(const MaterialDesc& desc)
    {
        return m_Resources.Add<MaterialStateHandle>(std::make_shared<MaterialState>(desc, MaterialPlatformResources::Create()));
    }

    UniformsHandle Renderer::CreateUniforms(const UniformStorage& uniforms)
    {
        auto state = std::make_shared<UniformState>(uniforms);
        state->GetUniforms().ResolveTextures();
        return m_Resources.Add<UniformsHandle>(std::move(state));
    }

    void Renderer::UpdateMaterialState(const MaterialStateHandle& material, MaterialDesc desc)
    {
        QueueUpdate([this, material, desc = std::move(desc)]
        {
            Resolve(material)->SetDesc(desc);
        });
    }

#if SPARK_EDITOR
    std::string Renderer::ValidateMaterial(const MaterialDesc& desc, const VertexBufferHandle& vertexBuffer)
    {
        WaitForIdle();
        const auto buffer = Resolve(vertexBuffer);
        if (!buffer)
        {
            return "No mesh to compile the material against";
        }

        MaterialState state(desc, MaterialPlatformResources::Create());
        return state.Compile(*buffer);
    }
#endif

    void Renderer::SetMaterialRenderState(const MaterialStateHandle& material, const RenderState& renderState)
    {
        QueueUpdate([this, material, renderState]
        {
            Resolve(material)->SetRenderState(renderState);
        });
    }

    void Renderer::SetUniforms(const UniformsHandle& uniforms, const UniformStorage& values)
    {
        auto copy = std::make_shared<UniformStorage>(values);
        copy->ResolveTextures();
        QueueUpdate([this, uniforms, copy]
        {
            SetUniformValues(uniforms, [&](UniformStorage& storage) { copy->ApplyTo(storage); });
        });
    }

    void Renderer::SetUniformValues(const UniformsHandle& uniforms, const std::function<void(UniformStorage&)>& set) const
    {
        set(Resolve(uniforms)->GetUniforms());
    }

    void Renderer::QueueUpdate(std::function<void()> update)
    {
        const std::lock_guard lock(m_UpdatesMutex);
        m_Updates.push_back(std::move(update));
    }

    void Renderer::ApplyUpdates()
    {
        std::vector<std::function<void()>> updates;
        {
            const std::lock_guard lock(m_UpdatesMutex);
            updates.swap(m_Updates);
        }
        for (const auto& update : updates)
        {
            update();
        }
    }

    std::shared_ptr<MaterialState> Renderer::Resolve(const MaterialStateHandle& handle) const
    {
        return m_Resources.Get<MaterialState>(handle);
    }

    std::shared_ptr<UniformState> Renderer::Resolve(const UniformsHandle& handle) const
    {
        return m_Resources.Get<UniformState>(handle);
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
