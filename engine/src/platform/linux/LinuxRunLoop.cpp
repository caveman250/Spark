#include "LinuxRunLoop.h"

#include <utility>

#include "KeyMap.h"
#include "Window.h"
#include "engine/Application.h"
#include "engine/input/InputComponent.h"
#include "engine/input/Key.h"
#include "engine/render/Renderer.h"

namespace se
{
    PlatformRunLoop* PlatformRunLoop::s_Instance = nullptr;

    PlatformRunLoop* PlatformRunLoop::CreatePlatformRunloop()
    {
        s_Instance = new linux::LinuxRunLoop();
        return s_Instance;
    }
}

namespace se::linux
{
    LinuxRunLoop::LinuxRunLoop()
    {
    }

#if OPENGL_RENDERER
    static void MakeContextCurrent(SDL_Window* window, SDL_GLContext context)
    {
        if (SDL_GL_GetCurrentContext() != context && SDL_GL_MakeCurrent(window, context) != 0)
        {
            throw std::runtime_error(SDL_GetError());
        }
    }

    void LinuxRunLoop::ReleaseRenderContextOnMain()
    {
        MakeContextCurrent(static_cast<Window*>(m_Window)->GetSDLWindow(), nullptr);
    }

    void LinuxRunLoop::BeginRenderOnWorker()
    {
        auto* window = static_cast<Window*>(m_Window);
        MakeContextCurrent(window->GetSDLWindow(), window->GetGLContext());
    }

    void LinuxRunLoop::MoveRenderContextToMain()
    {
        WaitForRender();

        auto* window = static_cast<Window*>(m_Window);
        auto& threadPool = threads::ThreadPool::Get();
        const auto releaseJob = threadPool.CreateJobGroup();
        threadPool.SubmitRender(releaseJob, [window]
        {
            MakeContextCurrent(window->GetSDLWindow(), nullptr);
        });
        threadPool.Wait(releaseJob);

        MakeContextCurrent(window->GetSDLWindow(), window->GetGLContext());
    }
#endif

    void LinuxRunLoop::Run()
    {
        Init();
        while (!ShouldExit())
        {
            Update();
        }
    }

    input::MouseButton SDLMouseButtonToSparkButton(int button)
    {
        switch (button)
        {
            case SDL_BUTTON_LEFT:
                return input::MouseButton::Left;
            case SDL_BUTTON_RIGHT:
                return input::MouseButton::Right;
            case SDL_BUTTON_MIDDLE:
                return input::MouseButton::Middle;
            case SDL_BUTTON_X1:
                return input::MouseButton::Btn4;
            case SDL_BUTTON_X2:
                return input::MouseButton::Btn5;
            default:
                SPARK_ASSERT(false);
                return input::MouseButton::Unknown;
        }
    }

    static void PushLeftMouseEvent(input::InputComponent* inputComp, const input::KeyState state)
    {
        inputComp->mouseButtonStates[static_cast<int>(input::MouseButton::Left)] = state;

        input::MouseEvent mouseEvent;
        mouseEvent.button = input::MouseButton::Left;
        mouseEvent.state = state;
        inputComp->mouseEvents.push_back(mouseEvent);
    }

    void LinuxRunLoop::Update()
    {
        auto app = Application::Get();
        auto inputComp = app->GetWorld()->GetSingletonComponent<input::InputComponent>();
        inputComp->mouseEvents.clear();
        inputComp->keyEvents.clear();

        SDL_Event ev;
        while (SDL_PollEvent(&ev))
        {
            switch (ev.type)
            {
                case SDL_KEYDOWN:
                {
                    input::Key key = KeyMap::SDLKeyToSparkKey(ev.key.keysym.scancode);
                    input::KeyEvent keyEvent;
                    keyEvent.key = key;
                    keyEvent.state = input::KeyState::Down;
                    inputComp->keyEvents.push_back(keyEvent);
                    inputComp->keyStates[static_cast<int>(key)] = keyEvent.state;
                    break;
                }
                case SDL_KEYUP:
                {
                    input::Key key = KeyMap::SDLKeyToSparkKey(ev.key.keysym.scancode);
                    input::KeyEvent keyEvent;
                    keyEvent.key = key;
                    keyEvent.state = input::KeyState::Up;
                    inputComp->keyEvents.push_back(keyEvent);
                    inputComp->keyStates[static_cast<int>(key)] = keyEvent.state;
                    break;
                }
                case SDL_MOUSEBUTTONDOWN:
                {
                    inputComp->mouseButtonStates[ev.button.button] = input::KeyState::Down;

                    input::MouseEvent mouseEvent;
                    mouseEvent.button = SDLMouseButtonToSparkButton(ev.button.button);
                    mouseEvent.state = input::KeyState::Down;
                    inputComp->mouseEvents.push_back(mouseEvent);
                    break;
                }
                case SDL_MOUSEBUTTONUP:
                {
                    inputComp->mouseButtonStates[ev.button.button] = input::KeyState::Up;

                    input::MouseEvent mouseEvent;
                    mouseEvent.button = SDLMouseButtonToSparkButton(ev.button.button);
                    mouseEvent.state = input::KeyState::Up;
                    inputComp->mouseEvents.push_back(mouseEvent);
                    break;
                }
                case SDL_MOUSEMOTION:
                {
                    if (std::exchange(m_MovingWindow, false))
                    {
                        PushLeftMouseEvent(inputComp, input::KeyState::Up);
                    }

                    auto* window = static_cast<Window*>(m_Window);
                    window->UpdateResizeCursor(ev.motion.x, ev.motion.y);
                    inputComp->mouseX = window->ToPixels(ev.motion.x);
                    inputComp->mouseY = window->ToPixels(ev.motion.y);
                    break;
                }
                case SDL_MOUSEWHEEL:
                {
                    inputComp->mouseScrollDelta = -ev.wheel.y * 50;

                    input::MouseEvent mouseEvent;
                    mouseEvent.button = input::MouseButton::None;
                    mouseEvent.scrollDelta = inputComp->mouseScrollDelta;
                    mouseEvent.horizontalScrollDelta = -ev.wheel.preciseX * 50.f;
                    inputComp->mouseEvents.push_back(mouseEvent);
                    break;
                }
                case SDL_WINDOWEVENT:
                    switch (ev.window.event)
                    {
                        case SDL_WINDOWEVENT_SIZE_CHANGED:
                            static_cast<Window*>(m_Window)->UpdateContentScale();
                            break;
                        case SDL_WINDOWEVENT_RESIZED:
                        {
                            const auto* window = static_cast<Window*>(m_Window);
                            m_Window->OnResize(window->ToLogical(ev.window.data1), window->ToLogical(ev.window.data2));
                            break;
                        }
                        case SDL_WINDOWEVENT_HIT_TEST:
                            if (!static_cast<Window*>(m_Window)->IsOverResizeEdge())
                            {
                                m_MovingWindow = true;
                                PushLeftMouseEvent(inputComp, input::KeyState::Down);
                            }
                            break;
                        case SDL_WINDOWEVENT_MOVED:
                            m_Window->OnMove(ev.window.data1, ev.window.data2);
                            break;
                        case SDL_WINDOWEVENT_CLOSE:
                            m_Window->OnClose();
                            break;
                        default:
                            break;
                    }
                    break;
            }
        }

        if (m_Window->ShouldClose())
        {
#if OPENGL_RENDERER
            MoveRenderContextToMain();
#else
            WaitForRender();
#endif
            m_Window->Cleanup();
            delete m_Window;
            m_ShouldExit = true;
        }

        if (ShouldExit())
        {
            return;
        }

        PlatformRunLoop::Update();
#if OPENGL_RENDERER
        auto* window = static_cast<Window*>(m_Window)->GetSDLWindow();
        SubmitRender([window]
        {
            SDL_GL_SwapWindow(window);
        });
#else
        SubmitRender();
#endif
    }

    bool LinuxRunLoop::ShouldExit()
    {
        return m_ShouldExit;
    }
}
