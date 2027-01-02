#pragma once

#include "platform/PlatformRunLoop.h"
#include "engine/render/render_fwd.h"

#undef linux

namespace se::linux
{
    class Window;
    class LinuxRunLoop : public PlatformRunLoop
    {
    public:
        LinuxRunLoop();
        void Update() override;
        void Run() override;
        bool ShouldExit() override;

#if OPENGL_RENDERER
    protected:
        void ReleaseRenderContextOnMain() override;
        void BeginRenderOnWorker() override;
#endif

    private:
#if OPENGL_RENDERER
        void MoveRenderContextToMain();
#endif

        bool m_ShouldExit = false;
        bool m_MovingWindow = false;
    };
}
