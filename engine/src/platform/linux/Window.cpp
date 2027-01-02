
#include "Window.h"

#include "engine/Application.h"
#include "engine/debug/Log.h"
#include "engine/render/render_fwd.h"
#include "engine/render/vulkan/VulkanRenderer.h"
#include "platform/MouseCursorUtil.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace se
{
    IWindow* IWindow::CreatePlatformWindow(int posX, int posY, int resX, int resY)
    {
        return new linux::Window(posX, posY, resX, resY);
    }
}

namespace se::linux
{
    static constexpr float ResizeBorder = 5.f;

    static float GetX11Scale()
    {
        float dpi = 0.f;

        if (void* x11 = SDL_LoadObject("libX11.so.6"))
        {
            const auto openDisplay = reinterpret_cast<void* (*)(const char*)>(SDL_LoadFunction(x11, "XOpenDisplay"));
            const auto resourceString = reinterpret_cast<char* (*)(void*)>(SDL_LoadFunction(x11, "XResourceManagerString"));
            const auto closeDisplay = reinterpret_cast<int (*)(void*)>(SDL_LoadFunction(x11, "XCloseDisplay"));

            if (openDisplay && resourceString && closeDisplay)
            {
                if (void* display = openDisplay(nullptr))
                {
                    if (const char* resources = resourceString(display))
                    {
                        if (const char* entry = std::strstr(resources, "Xft.dpi:"))
                        {
                            dpi = std::strtof(entry + std::strlen("Xft.dpi:"), nullptr);
                        }
                    }
                    closeDisplay(display);
                }
            }
            SDL_UnloadObject(x11);
        }

        if (dpi > 0.f)
        {
            return dpi / 96.f;
        }

        const char* gdkScale = std::getenv("GDK_SCALE");
        const float scale = gdkScale ? std::strtof(gdkScale, nullptr) : 0.f;
        return scale > 0.f ? scale : 1.f;
    }

    Window::Window(int posX, int posY, int resX, int resY)
        : IWindow(posX, posY, resX, resY)
    {
#if VULKAN_RENDERER
        m_Window = SDL_CreateWindow("Spark", m_PosX, m_PosY, m_SizeX, m_SizeY, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
#else
        uint32_t WindowFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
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

        UpdateContentScale();

        if (std::strcmp(SDL_GetCurrentVideoDriver(), "x11") == 0)
        {
            m_ContentScale = GetX11Scale();
            SDL_SetWindowSize(m_Window, GetWidth(), GetHeight());
        }
    }

    void Window::UpdateContentScale()
    {
        int width = 0;
        int pixelWidth = 0;
        SDL_GetWindowSize(m_Window, &width, nullptr);
        SDL_GetWindowSizeInPixels(m_Window, &pixelWidth, nullptr);

        if (width <= 0 || pixelWidth <= 0)
        {
            return;
        }

        m_PixelsPerWindowCoordinate = static_cast<float>(pixelWidth) / static_cast<float>(width);

        if (std::strcmp(SDL_GetCurrentVideoDriver(), "x11") != 0)
        {
            m_ContentScale = m_PixelsPerWindowCoordinate;
        }
    }

    int Window::ToPixels(int windowCoordinate) const
    {
        return static_cast<int>(std::lround(windowCoordinate * m_PixelsPerWindowCoordinate));
    }

    int Window::ToLogical(int windowCoordinate) const
    {
        return static_cast<int>(std::lround(windowCoordinate * m_PixelsPerWindowCoordinate / m_ContentScale));
    }

    bool Window::EnableCustomTitleBar(const TitleBarDragTest& dragTest)
    {
        const auto hitTest = [](SDL_Window*, const SDL_Point* point, void* window)
        {
            return static_cast<const Window*>(window)->HitTest(point->x, point->y);
        };
        if (SDL_SetWindowHitTest(m_Window, hitTest, this) != 0)
        {
            debug::Log::Warn("SDL_SetWindowHitTest failed, keeping the system title bar: {}", SDL_GetError());
            return false;
        }

        m_TitleBarDragTest = dragTest;
        SDL_SetWindowBordered(m_Window, SDL_FALSE);
        return true;
    }

    void Window::Minimise()
    {
        SDL_MinimizeWindow(m_Window);
    }

    void Window::ToggleMaximised()
    {
        if (SDL_GetWindowFlags(m_Window) & SDL_WINDOW_MAXIMIZED)
        {
            SDL_RestoreWindow(m_Window);
        }
        else
        {
            SDL_MaximizeWindow(m_Window);
        }
    }

    SDL_HitTestResult Window::HitTest(const int x, const int y) const
    {
        const int pixelX = ToPixels(x);
        const int pixelY = ToPixels(y);

        if (!(SDL_GetWindowFlags(m_Window) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN)))
        {
            const int border = static_cast<int>(ResizeBorder * m_ContentScale);
            const bool left = pixelX < border;
            const bool right = pixelX >= GetWidth() - border;
            const bool top = pixelY < border;
            const bool bottom = pixelY >= GetHeight() - border;

            if (top)
            {
                return left ? SDL_HITTEST_RESIZE_TOPLEFT : right ? SDL_HITTEST_RESIZE_TOPRIGHT : SDL_HITTEST_RESIZE_TOP;
            }
            if (bottom)
            {
                return left ? SDL_HITTEST_RESIZE_BOTTOMLEFT : right ? SDL_HITTEST_RESIZE_BOTTOMRIGHT : SDL_HITTEST_RESIZE_BOTTOM;
            }
            if (left || right)
            {
                return left ? SDL_HITTEST_RESIZE_LEFT : SDL_HITTEST_RESIZE_RIGHT;
            }
        }

        return m_TitleBarDragTest(pixelX, pixelY) ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
    }

    void Window::UpdateResizeCursor(const int x, const int y)
    {
        if (!m_TitleBarDragTest)
        {
            return;
        }

        const SDL_HitTestResult hit = HitTest(x, y);
        const SDL_HitTestResult edge = hit == SDL_HITTEST_DRAGGABLE ? SDL_HITTEST_NORMAL : hit;
        if (edge == m_ResizeEdge)
        {
            return;
        }
        m_ResizeEdge = edge;

        switch (edge)
        {
            case SDL_HITTEST_RESIZE_LEFT:
            case SDL_HITTEST_RESIZE_RIGHT:
                MouseCursorUtil::SetMouseCursor(MouseCursor::ResizeLeftRight);
                break;
            case SDL_HITTEST_RESIZE_TOP:
            case SDL_HITTEST_RESIZE_BOTTOM:
                MouseCursorUtil::SetMouseCursor(MouseCursor::ResizeUpDown);
                break;
            case SDL_HITTEST_RESIZE_TOPLEFT:
            case SDL_HITTEST_RESIZE_BOTTOMRIGHT:
                MouseCursorUtil::SetMouseCursor(MouseCursor::ResizeTopLeftBottomRight);
                break;
            case SDL_HITTEST_RESIZE_TOPRIGHT:
            case SDL_HITTEST_RESIZE_BOTTOMLEFT:
                MouseCursorUtil::SetMouseCursor(MouseCursor::ResizeTopRightBottomLeft);
                break;
            default:
                MouseCursorUtil::SetMouseCursor(MouseCursor::Arrow);
                break;
        }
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
