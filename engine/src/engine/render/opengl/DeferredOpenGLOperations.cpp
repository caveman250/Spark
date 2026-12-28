#include "DeferredOpenGLOperations.h"
#include "engine/render/render_fwd.h"

#if OPENGL_RENDERER

namespace se::render::opengl
{
    DeferredOpenGLOperations* DeferredOpenGLOperations::Get()
    {
        static DeferredOpenGLOperations* instance = new DeferredOpenGLOperations();
        return instance;
    }

    void DeferredOpenGLOperations::ExecuteDeferredOps()
    {
        if (!HasCurrentContext())
        {
            return;
        }

        std::vector<std::function<void()>> ops;
        {
            auto guard = std::lock_guard(m_Mutex);
            ops.swap(m_DeferredOps);
        }
        for (const auto& op : ops)
        {
            op();
        }
    }

    bool DeferredOpenGLOperations::HasCurrentContext()
    {
#if SPARK_PLATFORM_WINDOWS
        return wglGetCurrentContext() != nullptr;
#else
        return SDL_GL_GetCurrentContext() != nullptr;
#endif
    }
}

#endif
