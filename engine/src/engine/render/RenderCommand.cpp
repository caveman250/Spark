#include "RenderCommand.h"

#include "Material.h"
#include "MaterialInstance.h"
#include "Material.h"
#include "Renderer.h"
#include "UniformState.h"

namespace se::render::commands
{
    Clear::Clear(const bool clearColour,
                 const bool clearDepth,
                 const math::Vec4& colour)
        : m_ClearColour(clearColour)
        , m_ClearDepth(clearDepth)
        , m_Colour(colour)
    {
    }

    const RenderState& Clear::GetRenderState() const
    {
        static RenderState renderState;
        return renderState;
    }

    SubmitGeo::SubmitGeo(const std::shared_ptr<MaterialInstance>& materialInstance, const VertexBufferHandle& vertBuffer, const IndexBufferHandle& indexBuffer, const math::Vec3& pos, const IndexRange& range)
        : m_Material(materialInstance->GetMaterial()->GetStateHandle())
        , m_Uniforms(materialInstance->GetUniformsHandle())
        , m_VertBuffer(vertBuffer)
        , m_IndexBuffer(indexBuffer)
        , m_Pos(pos)
        , m_Range(range)
    {
    }

    const RenderState& SubmitGeo::GetRenderState() const
    {
        return m_MaterialState->GetRenderState();
    }

    void SubmitGeo::Prepare(const Renderer& renderer)
    {
        m_MaterialState = renderer.Resolve(m_Material).get();
        m_UniformState = renderer.Resolve(m_Uniforms).get();
    }

    math::Vec3 SubmitGeo::GetPos() const
    {
        return m_Pos;
    }

    SubmitUI::SubmitUI(const std::shared_ptr<MaterialInstance>& materialInstance, const VertexBufferHandle& vertBuffer,
                       const IndexBufferHandle& indexBuffer)
            : m_Material(materialInstance->GetMaterial()->GetStateHandle())
        , m_Uniforms(materialInstance->GetUniformsHandle())
            , m_VertBuffer(vertBuffer)
            , m_IndexBuffer(indexBuffer)
    {
    }

    const RenderState& SubmitUI::GetRenderState() const
    {
        // Ensure UI commands aren't sorted by render state.
        static RenderState renderState;
        return renderState;
    }

    void SubmitUI::Prepare(const Renderer& renderer)
    {
        m_MaterialState = renderer.Resolve(m_Material).get();
        m_UniformState = renderer.Resolve(m_Uniforms).get();
    }

    PushScissor::PushScissor(const ui::Rect& rect)
        : m_Rect(rect)
    {
    }

    const RenderState& PushScissor::GetRenderState() const
    {
        // Ensure UI commands aren't sorted by render state.
        static RenderState renderState;
        return renderState;
    }

    PopScissor::PopScissor()
    {
    }

    const RenderState& PopScissor::GetRenderState() const
    {
        // Ensure UI commands aren't sorted by render state.
        static RenderState renderState;
        return renderState;
    }
}
