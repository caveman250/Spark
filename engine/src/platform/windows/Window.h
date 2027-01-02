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

        bool EnableCustomTitleBar(const TitleBarDragTest& dragTest) override;
        bool NeedsTitleBarButtons() const override { return HasCustomTitleBar(); }
        void Minimise() override;
        void ToggleMaximised() override;

        bool HasCustomTitleBar() const { return static_cast<bool>(m_TitleBarDragTest); }
        LRESULT HitTest(const POINT& screenPosition) const;
        void OnTitleBarPressed();
        void ReleaseTitleBarMouse();

        HWND GetHWND() const { return m_Hwnd; }
        void SetCursor(HCURSOR cursor);
        HCURSOR GetCursor() const { return m_Cursor; }
        input::InputComponent& GetTempInputComponent();

        void OnContentScaleChanged(float contentScale, const RECT& windowRect);

    private:
        void RegisterWindowClass(HINSTANCE instance);
        void CreateWindowsWindow(HINSTANCE instance);
        void PushLeftMouseEvent(input::KeyState state);

        HWND m_Hwnd = {};
        HCURSOR m_Cursor = {};
        input::InputComponent m_TempInputComponent;
        int m_RequestedPosX = {};
        int m_RequestedPosY = {};
        bool m_TitleBarPressed = false;
    };
}
