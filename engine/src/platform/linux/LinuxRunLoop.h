#pragma once

#include "platform/PlatformRunLoop.h"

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

    protected:
        void ReleaseRenderContextOnMain() override;
        void BeginRenderOnWorker() override;
        void EndRenderOnWorker() override;
        void RestoreRenderContextOnMain() override;

    private:
        bool m_ShouldExit = false;
    };
}
