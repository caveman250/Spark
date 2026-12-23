#pragma once
#include "platform/PlatformRunLoop.h"

namespace se::windows
{
    class Window;

    class WindowsRunLoop : public PlatformRunLoop
    {
    public:
        WindowsRunLoop();
        void Init() override;
        void Run() override;
        void Update() override;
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
