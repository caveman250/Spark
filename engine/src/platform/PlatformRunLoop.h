#pragma once

#include "engine/threads/ThreadPool.h"

namespace se
{
    class IWindow;

    class PlatformRunLoop
    {
    public:
        static PlatformRunLoop* CreatePlatformRunloop();
        static PlatformRunLoop* Get();

        virtual ~PlatformRunLoop() {}
        virtual void Init();
        virtual void Run() = 0;
        virtual void Shutdown();
        virtual void Update();
        virtual bool ShouldExit() = 0;
        virtual void RequestExit();

    protected:
        void WaitForRender();
        void SubmitRender(std::function<void()> present = {});

        virtual void ReleaseRenderContextOnMain() {}
        virtual void BeginRenderOnWorker() {}
        virtual void EndRenderOnWorker() {}
        virtual void RestoreRenderContextOnMain() {}

        static PlatformRunLoop* s_Instance;
        IWindow* m_Window;
        threads::ThreadPool::JobGroupHandle m_RenderJob;
    };
}
