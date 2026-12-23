
#include "WindowsRunLoop.h"

#include "platform/PlatformRunLoop.h"


#include "Window.h"
#include "engine/Application.h"
#include "engine/profiling/Profiler.h"
#include "engine/render/Renderer.h"
#include "platform/IWindow.h"

#include <stdexcept>

namespace se
{
    PlatformRunLoop* PlatformRunLoop::s_Instance = nullptr;

    PlatformRunLoop* PlatformRunLoop::CreatePlatformRunloop()
    {
        s_Instance = new windows::WindowsRunLoop();
        return s_Instance;
    }
}

namespace se::windows
{
    WindowsRunLoop::WindowsRunLoop()
    {
    }

    void WindowsRunLoop::ReleaseRenderContextOnMain()
    {
        if (!wglMakeCurrent(nullptr, nullptr))
        {
            throw std::runtime_error("Failed to release the OpenGL context from the main thread");
        }
    }

    void WindowsRunLoop::BeginRenderOnWorker()
    {
        auto* window = static_cast<Window*>(m_Window);
        if (!wglMakeCurrent(window->GetHDC(), window->GetHGLRC()))
        {
            throw std::runtime_error("Failed to make the OpenGL context current on the render thread");
        }
    }

    void WindowsRunLoop::EndRenderOnWorker()
    {
        if (!wglMakeCurrent(nullptr, nullptr))
        {
            throw std::runtime_error("Failed to release the OpenGL context from the render thread");
        }
    }

    void WindowsRunLoop::RestoreRenderContextOnMain()
    {
        auto* window = static_cast<Window*>(m_Window);
        if (!wglMakeCurrent(window->GetHDC(), window->GetHGLRC()))
        {
            throw std::runtime_error("Failed to restore the OpenGL context to the main thread");
        }
    }

    void WindowsRunLoop::Init()
    {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        PlatformRunLoop::Init();
    }

    void WindowsRunLoop::Run()
    {
        Init();
        while (!ShouldExit())
        {
            Update();
        }
    }

    void WindowsRunLoop::Update()
    {
        WaitForRender();
        Window* window = static_cast<Window*>(m_Window);
        SPARK_PROFILE_BEGIN_BLOCK("WindowsRunLoop::Update");
        {
            SPARK_PROFILE_BEGIN_BLOCK("Process Messages")
            MSG msg;
            while (PeekMessage(&msg, window->GetHWND(), 0, 0, PM_REMOVE))
            {
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
        }

        Application* app = Application::Get();
        const auto input = app->GetWorld()->GetSingletonComponent<input::InputComponent>();
        input::InputComponent& temp_input = window->GetTempInputComponent();
        temp_input.lastMouseX = input->lastMouseX;
        temp_input.lastMouseY = input->lastMouseY;
        *input = temp_input;
        temp_input.keyEvents.clear();
        temp_input.mouseEvents.clear();

        if (m_Window->ShouldClose())
        {
            m_Window->Cleanup();
            delete m_Window;
            m_ShouldExit = true;
        }

        if (ShouldExit())
        {
            return;
        }

        PlatformRunLoop::Update();
        const auto hdc = window->GetHDC();
        SubmitRender([hdc]
        {
            SPARK_PROFILE_BEGIN_BLOCK("SwapBuffers");
            SwapBuffers(hdc);
            SPARK_PROFILE_END_BLOCK
        });
    }

    bool WindowsRunLoop::ShouldExit()
    {
        return m_ShouldExit;
    }
}
