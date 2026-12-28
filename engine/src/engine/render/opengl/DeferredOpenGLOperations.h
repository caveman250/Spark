#pragma once

#include "spark.h"

namespace se::render::opengl
{
    class DeferredOpenGLOperations
    {
    public:
        static DeferredOpenGLOperations* Get();

        // GL calls are only valid on the thread that currently owns the context, which is usually the render thread.
        template<typename Func>
        void RunOrDefer(Func&& func)
        {
            if (HasCurrentContext())
            {
                func();
                return;
            }
            AddDeferredOp(std::forward<Func>(func));
        }

        template<typename Func>
        void AddDeferredOp(Func&& func)
        {
            auto guard = std::lock_guard(m_Mutex);
            m_DeferredOps.push_back(std::forward<Func>(func));
        }
        void ExecuteDeferredOps();
    private:
        static bool HasCurrentContext();

        std::mutex m_Mutex = {};
        std::vector<std::function<void()>> m_DeferredOps = {};
    };
}