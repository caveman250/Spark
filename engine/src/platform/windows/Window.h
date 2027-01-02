#pragma once

#include <engine/input/InputComponent.h>
#include "platform/IWindow.h"

namespace se::windows
{
    class Window : public se::IWindow
    {
    public:
        Window(int posX, int posY, int resX, int resY);

        void Cleanup() override;

        HWND GetHWND() const { return m_Hwnd; }
        void SetCursor(HCURSOR cursor);
        HCURSOR GetCursor() const { return m_Cursor; }
        input::InputComponent& GetTempInputComponent();

        void OnContentScaleChanged(float contentScale, const RECT& windowRect);

    private:
        void RegisterWindowClass(HINSTANCE instance);
        void CreateWindowsWindow(HINSTANCE instance);

        HWND m_Hwnd = {};
        HCURSOR m_Cursor = {};
        input::InputComponent m_TempInputComponent;
    };
}
