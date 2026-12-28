#include "OpenGLRenderer.h"
#if OPENGL_RENDERER
#include "GL_fwd.h"
#include "DeferredOpenGLOperations.h"
#include "engine/Application.h"
#include "engine/render/RenderCommand.h"
#include "engine/render/FrameBuffer.h"
#include "platform/IWindow.h"

namespace se::render::opengl
{
    OpenGLRenderer::OpenGLRenderer()
    {

    }

    void DebugCallbackARB(GLenum,
                      GLenum type,
                      GLuint,
                      GLenum,
                      GLsizei,
                      const GLchar* message,
                      const GLvoid*)
    {
        if (type == GL_DEBUG_TYPE_PUSH_GROUP || type == GL_DEBUG_TYPE_POP_GROUP)
        {
            return;
        }
        debug::Log::Error(message);
    }

    void OpenGLRenderer::Init()
    {
        auto window = IWindow::CreatePlatformWindow(0, 0, 500, 500);

        glewExperimental = true;
        if (glewInit() != GLEW_OK)
        {
            debug::Log::Fatal("Failed to initialize GLEW");
        }

#if SPARK_DEBUG
        glEnable              ( GL_DEBUG_OUTPUT );
        glDebugMessageCallback( &DebugCallbackARB, 0 );
#endif

        m_GlewInit = true;

        const GLubyte* vendor = glGetString(GL_VENDOR); // Returns the vendor
        const GLubyte* renderer = glGetString(GL_RENDERER); // Returns a hint to the model

        debug::Log::Info("GPU Vendor: {}", (char*)vendor);
        debug::Log::Info("GPU model: {}", (char*)renderer);

        window->OnClose();
        window->Cleanup();
        delete window;
    }

    void OpenGLRenderer::Render()
    {
        DeferredOpenGLOperations::Get()->ExecuteDeferredOps();

        const auto& windowSize = GetRenderWindowSize();
        glViewport(0, 0, windowSize.x, windowSize.y);

        Renderer::Render();
        glFlush();
        GL_REPORT_ERRORS()
    }

    bool OpenGLRenderer::IsGLEWInitialised() const
    {
        return m_GlewInit;
    }

    bool OpenGLRenderer::SupportsMultiThreadedRendering() const
    {
        // only applies to recording commands, anything that needs the context is deferred to the render thread.
        return true;
    }

    void OpenGLRenderer::BeginDebugEvent(const char* name)
    {
        glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, name);
        GL_CHECK_ERROR()
    }

    void OpenGLRenderer::EndDebugEvent()
    {
        glPopDebugGroup();
        GL_CHECK_ERROR()
    }

    void OpenGLRenderer::ResetRenderState()
    {
        Renderer::ResetRenderState();

        // MaterialState only applies differences from a default RenderState, so GL has to match one.
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glDisable(GL_STENCIL_TEST);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        GL_CHECK_ERROR()
    }

    void OpenGLRenderer::SetViewport(const RenderViewport& viewport)
    {
        int y = viewport.y;
        if (const auto frameBuffer = Resolve(m_Frames[m_RenderFrame].renderGroups[m_ActiveRenderGroup].frameBuffer))
        {
            y = frameBuffer->GetSize().y - viewport.y - viewport.height;
        }
        glViewport(viewport.x, y, viewport.width, viewport.height);
    }
}
#endif