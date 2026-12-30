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

        SDL_Window* GetSDLWindow() const { return m_Window; }
        SDL_GLContext GetGLContext() const { return m_Context; }

        void UpdateContentScale();
        int ToPixels(int windowCoordinate) const;
        int ToLogical(int windowCoordinate) const;
    private:
        SDL_Window* m_Window = nullptr;
        SDL_GLContext m_Context = {};
        float m_PixelsPerWindowCoordinate = 1.f;
    };
}
