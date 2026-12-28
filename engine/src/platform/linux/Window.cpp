
#include "Window.h"

#include "engine/Application.h"
#include "engine/render/render_fwd.h"
#include "engine/render/vulkan/VulkanRenderer.h"

namespace se
{
    IWindow* IWindow::CreatePlatformWindow(int posX, int posY, int resX, int resY)
    {
        return new linux::Window(posX, posY, resX, resY);
    }
}

namespace se::linux
{
    Window::Window(int posX, int posY, int resX, int resY)
        : IWindow(posX, posY, resX, resY)
    {
#if VULKAN_RENDERER
        m_Window = SDL_CreateWindow("Spark", m_PosX, m_PosY, m_SizeX, m_SizeY, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
#else
        uint32_t WindowFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE;
        // framebuffer attributes only take effect if set before the window is created.
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
        m_Window = SDL_CreateWindow("Spark", m_PosX, m_PosY, m_SizeX, m_SizeY, WindowFlags);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
#if SPARK_DEBUG
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);
#endif
        m_Context = SDL_GL_CreateContext(m_Window);
        SDL_GL_SetSwapInterval(0);
#endif
    }

    Window::~Window()
    {
        SDL_DestroyWindow(m_Window);
    }

    void Window::Cleanup()
    {
#if VULKAN_RENDERER
        render::Renderer::Get<render::vulkan::VulkanRenderer>()->ReleaseSurface();
#endif
    }
}
