#if OPENGL_RENDERER
#include "engine/render/RenderCommand.h"
#include "engine/Application.h"
#include "GL_fwd.h"
#include "engine/render/MaterialState.h"
#include "engine/render/UniformState.h"
#include "engine/render/Renderer.h"
#include "engine/render/VertexBuffer.h"
#include "engine/render/IndexBuffer.h"
#include "platform/IWindow.h"

namespace se::render::commands
{
    void Clear::Execute()
    {
        SPARK_PROFILE_BEGIN_BLOCK("Clear");
        GLbitfield mask = 0;
        if (m_ClearColour)
        {
            mask |= GL_COLOR_BUFFER_BIT;
        }
        if (m_ClearDepth)
        {
            mask |= GL_DEPTH_BUFFER_BIT;
        }

        glClearColor(m_Colour.x, m_Colour.y, m_Colour.z, m_Colour.w);
        GL_CHECK_ERROR()
        glClear(mask);
        GL_CHECK_ERROR()
    }

    static GLenum DrawModeToGLDrawMode(DrawMode mode)
    {
        switch (mode)
        {
            case DrawMode::Triangles:
                return GL_TRIANGLES;
            case DrawMode::Lines:
                return GL_LINES;
            default:
                SPARK_ASSERT(false);
                return GL_TRIANGLES;
        }
    }

    void SubmitGeo::Execute()
    {
        SPARK_PROFILE_BEGIN_BLOCK("SubmitGeo");
        auto* renderer = Renderer::Get<Renderer>();
        const auto vertBuffer = renderer->Resolve(m_VertBuffer);
        const auto indexBuffer = renderer->Resolve(m_IndexBuffer);
        m_UniformState->Bind(*m_MaterialState, *vertBuffer);
        vertBuffer->Bind();

        const GLenum drawMode = DrawModeToGLDrawMode(m_MaterialState->GetRenderState().drawMode);
        if (indexBuffer)
        {
            indexBuffer->Bind();
            const size_t count = m_Range.count ? m_Range.count : indexBuffer->GetIndices().size();
            glDrawElements(drawMode, static_cast<int>(count), GL_UNSIGNED_INT, reinterpret_cast<void*>(m_Range.first * sizeof(uint32_t)));
        }
        else
        {
            glDrawArrays(drawMode, 0, static_cast<int>(vertBuffer->GetVertexCount()));
        }
        GL_CHECK_ERROR()

        vertBuffer->Unbind();
    }

    void SubmitUI::Execute()
    {
        SPARK_PROFILE_BEGIN_BLOCK("SubmitUI");
        auto* renderer = Renderer::Get<Renderer>();
        const auto vertBuffer = renderer->Resolve(m_VertBuffer);
        const auto indexBuffer = renderer->Resolve(m_IndexBuffer);
        m_UniformState->Bind(*m_MaterialState, *vertBuffer);
        vertBuffer->Bind();
        indexBuffer->Bind();

        glDrawElements(GL_TRIANGLES, static_cast<int>(indexBuffer->GetIndices().size()), GL_UNSIGNED_INT, (void*)0);
        GL_CHECK_ERROR()

        vertBuffer->Unbind();
    }

    void PushScissor::Execute()
    {
        SPARK_PROFILE_BEGIN_BLOCK("PushScissor");

        auto renderer = Renderer::Get<Renderer>();

        auto currScissor = renderer->PeekScissor();
        renderer->PushScissor(m_Rect);
        if (currScissor.has_value() && !currScissor.value().Contains(m_Rect))
        {
            return;
        }

        if (m_Rect.size.x <= 0 || m_Rect.size.y <= 0)
        {
            return;
        }

        const int windowHeight = renderer->GetRenderWindowSize().y;
        glEnable(GL_SCISSOR_TEST);
        GL_CHECK_ERROR()
        glScissor(m_Rect.topLeft.x,
                  windowHeight - (m_Rect.topLeft.y + m_Rect.size.y),
                  m_Rect.size.x,
                  m_Rect.size.y);
        GL_CHECK_ERROR()

    }

    void PopScissor::Execute()
    {
        SPARK_PROFILE_BEGIN_BLOCK("PopScissor");

        auto renderer = Renderer::Get<Renderer>();
        auto ret = renderer->PopScissor();
        if (ret.has_value())
        {
            const auto& rect = ret.value();
            if (rect.size.x <= 0 || rect.size.y <= 0)
            {
                return;
            }
            const int windowHeight = renderer->GetRenderWindowSize().y;
            glScissor(rect.topLeft.x,
                  windowHeight - (rect.topLeft.y + rect.size.y),
                  rect.size.x,
                  rect.size.y);
            GL_CHECK_ERROR()
        }
        else
        {
            glDisable(GL_SCISSOR_TEST);
            GL_CHECK_ERROR()
        }
    }
}

#endif
