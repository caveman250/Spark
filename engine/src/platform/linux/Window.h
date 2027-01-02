#pragma once

#include "platform/IWindow.h"

#undef linux

namespace se::linux
{
    class Window : public IWindow
    {
    public:
        Window(int posX, int posY, int resX, int resY);
        ~Window() override;

        void Cleanup() override;

        bool EnableCustomTitleBar(const TitleBarDragTest& dragTest) override;
        bool NeedsTitleBarButtons() const override { return static_cast<bool>(m_TitleBarDragTest); }
        void Minimise() override;
        void ToggleMaximised() override;
        void UpdateResizeCursor(int x, int y);
        bool IsOverResizeEdge() const { return m_ResizeEdge != SDL_HITTEST_NORMAL; }

        SDL_Window* GetSDLWindow() const { return m_Window; }
        SDL_GLContext GetGLContext() const { return m_Context; }

        void UpdateContentScale();
        int ToPixels(int windowCoordinate) const;
        int ToLogical(int windowCoordinate) const;
    private:
        SDL_HitTestResult HitTest(int x, int y) const;

        SDL_Window* m_Window = nullptr;
        SDL_GLContext m_Context = {};
        float m_PixelsPerWindowCoordinate = 1.f;
        SDL_HitTestResult m_ResizeEdge = SDL_HITTEST_NORMAL;
    };
}
