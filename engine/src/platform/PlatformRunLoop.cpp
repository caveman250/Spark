#include "PlatformRunLoop.h"

#include "engine/profiling/Profiler.h"
#include "engine/Application.h"
#include "engine/debug/Graphics.h"
#include "engine/input/InputComponent.h"
#include "engine/render/Renderer.h"
#include "platform/IWindow.h"
#include "engine/threads/ThreadPool.h"

namespace se
{
    namespace input
    {
        struct InputComponent;
    }

    PlatformRunLoop* PlatformRunLoop::Get()
    {
        return s_Instance;
    }


    void PlatformRunLoop::Init()
    {
        const auto app = Application::Get();
        app->Init();
        m_Window = Application::Get()->GetWindow();
    }

    void PlatformRunLoop::Shutdown()
    {
        WaitForRender();
        const auto app = Application::Get();
        app->Shutdown();
    }

    void PlatformRunLoop::Update()
    {
        profiling::Profiler::Get().BeginFrame();
        SPARK_PROFILE_BEGIN_BLOCK("PlatformRunLoop::Update");
        Application* app = Application::Get();

        render::Renderer::Get<render::Renderer>()->Update();
        app->Update();
        app->Render();

#if !SPARK_DIST
        auto& debugGraphics = debug::Graphics::Get();
        debugGraphics.Render();
#endif

        const auto inputComp = app->GetWorld()->GetSingletonComponent<input::InputComponent>();
        inputComp->keyEvents.clear();
        inputComp->mouseEvents.clear();

        auto* window = app->GetWindow();
        window->SetLastContentScale(window->GetContentScale());
    }

    void PlatformRunLoop::WaitForRender()
    {
        if (!m_RenderJob)
        {
            return;
        }

        auto renderJob = std::move(m_RenderJob);
        threads::ThreadPool::Get().Wait(renderJob);

        RestoreRenderContextOnMain();
    }

    void PlatformRunLoop::SubmitRender(std::function<void()> present)
    {
        SPARK_PROFILE_BEGIN_BLOCK("PrepareFrame");
        auto* renderer = render::Renderer::Get<render::Renderer>();
        WaitForRender();
        renderer->BeginRender();
        renderer->PrepareFrame();
        SPARK_PROFILE_END_BLOCK

        SPARK_PROFILE_BEGIN_BLOCK("ReleaseRenderContextOnMain");
        ReleaseRenderContextOnMain();
        SPARK_PROFILE_END_BLOCK

        auto& threadPool = threads::ThreadPool::Get();
        m_RenderJob = threadPool.CreateJobGroup();
        SPARK_PROFILE_BEGIN_BLOCK("SubmitRender");
        threadPool.SubmitRender(m_RenderJob, [this, renderer, present = std::move(present)]
        {
            BeginRenderOnWorker();
            renderer->Render();
            if (present)
            {
                present();
            }
            renderer->EndFrame();

            EndRenderOnWorker();
        });
        SPARK_PROFILE_END_BLOCK
    }

    void PlatformRunLoop::RequestExit()
    {
        m_Window->OnClose();
    }
}
