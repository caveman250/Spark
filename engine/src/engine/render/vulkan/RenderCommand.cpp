#include "engine/render/RenderCommand.h"
#include "engine/render/render_fwd.h"

#if VULKAN_RENDERER

#include "VertexBuffer.h"
#include "VulkanRenderer.h"
#include "engine/profiling/Profiler.h"
#include "engine/render/IndexBuffer.h"
#include "engine/render/MaterialState.h"
#include "engine/render/UniformState.h"

namespace se::render::commands
{
    void Clear::Execute()
    {
        Renderer::Get<vulkan::VulkanRenderer>()->Clear(m_ClearColour, m_ClearDepth, m_Colour);
    }

    static void Draw(MaterialState& material, UniformState& uniforms,
                     const std::shared_ptr<render::VertexBuffer>& vertexBuffer,
                     const std::shared_ptr<render::IndexBuffer>& indexBuffer,
                     const IndexRange& range = {})
    {
        uniforms.Bind(material, *vertexBuffer);
        vertexBuffer->Bind();

        uint32_t count = static_cast<uint32_t>(vertexBuffer->GetVertexCount());
        if (indexBuffer)
        {
            indexBuffer->Bind();
            count = range.count ? range.count : static_cast<uint32_t>(indexBuffer->GetIndices().size());
        }
        Renderer::Get<vulkan::VulkanRenderer>()->Draw(material, static_cast<const vulkan::VertexBuffer&>(*vertexBuffer),
                                                      count, indexBuffer != nullptr, range.first);
    }

    void SubmitGeo::Execute()
    {
        SPARK_PROFILE_BEGIN_BLOCK("SubmitGeo");
        auto* renderer = Renderer::Get<Renderer>();
        Draw(*m_MaterialState, *m_UniformState, renderer->Resolve(m_VertBuffer), renderer->Resolve(m_IndexBuffer), m_Range);
    }

    void SubmitUI::Execute()
    {
        SPARK_PROFILE_BEGIN_BLOCK("SubmitUI");
        auto* renderer = Renderer::Get<Renderer>();
        Draw(*m_MaterialState, *m_UniformState, renderer->Resolve(m_VertBuffer), renderer->Resolve(m_IndexBuffer));
    }

    void PushScissor::Execute()
    {
        auto* renderer = Renderer::Get<vulkan::VulkanRenderer>();

        const auto currScissor = renderer->PeekScissor();
        renderer->PushScissor(m_Rect);
        if (currScissor.has_value() && !currScissor.value().Contains(m_Rect))
        {
            return;
        }

        if (m_Rect.size.x <= 0 || m_Rect.size.y <= 0)
        {
            return;
        }

        renderer->SetScissor(m_Rect);
    }

    void PopScissor::Execute()
    {
        auto* renderer = Renderer::Get<vulkan::VulkanRenderer>();
        const auto rect = renderer->PopScissor();
        if (rect.has_value() && (rect->size.x <= 0 || rect->size.y <= 0))
        {
            return;
        }
        renderer->SetScissor(rect);
    }
}

#endif
