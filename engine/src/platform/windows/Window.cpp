#include "Window.h"

#include <shellapi.h>
#include <shellscalingapi.h>
#include <unordered_map>
#include "KeyMap.h"
#include "engine/Application.h"
#include "engine/input/InputComponent.h"
#include "engine/input/Key.h"
#include "engine/input/MouseButton.h"
#include "engine/render/vulkan/VulkanRenderer.h"
#include "platform/IWindow.h"

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

#pragma comment(lib, "Shcore.lib")

namespace se
{
    IWindow* IWindow::CreatePlatformWindow(int posX, int posY, int resX, int resY)
    {
        return new windows::Window(posX, posY, resX, resY);
    }
}

namespace se::windows
{
    static constexpr float ResizeBorder = 5.f;
    static constexpr LONG HiddenTaskbarInset = 2;

    static std::unordered_map<HWND, Window*> s_WindowInstances;

    static void MoveOntoMonitor(RECT& rect)
    {
        MONITORINFO monitor = {};
        monitor.cbSize = sizeof(monitor);
        if (GetMonitorInfoW(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST), &monitor))
        {
            const RECT& area = monitor.rcWork;
            const LONG x = std::max(std::min(rect.left, area.right - (rect.right - rect.left)), area.left);
            const LONG y = std::max(std::min(rect.top, area.bottom - (rect.bottom - rect.top)), area.top);
            OffsetRect(&rect, x - rect.left, y - rect.top);
        }
    }

    static bool HasHiddenTaskbar(const RECT& monitorRect, const UINT edge)
    {
        APPBARDATA data = {};
        data.cbSize = sizeof(data);
        data.uEdge = edge;
        data.rc = monitorRect;
        return SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &data) != 0;
    }

    static void FitMaximisedClientArea(RECT& rect)
    {
        MONITORINFO monitor = {};
        monitor.cbSize = sizeof(monitor);
        if (!GetMonitorInfoW(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST), &monitor))
        {
            return;
        }

        rect = monitor.rcWork;
        // a window covering the whole monitor stops an auto-hidden taskbar from sliding back in.
        rect.left += HasHiddenTaskbar(monitor.rcMonitor, ABE_LEFT) ? HiddenTaskbarInset : 0;
        rect.top += HasHiddenTaskbar(monitor.rcMonitor, ABE_TOP) ? HiddenTaskbarInset : 0;
        rect.right -= HasHiddenTaskbar(monitor.rcMonitor, ABE_RIGHT) ? HiddenTaskbarInset : 0;
        rect.bottom -= HasHiddenTaskbar(monitor.rcMonitor, ABE_BOTTOM) ? HiddenTaskbarInset : 0;
    }

    Window::Window(int posX, int posY, int resX, int resY)
            : IWindow(posX, posY, resX, resY)
            , m_RequestedPosX(posX)
            , m_RequestedPosY(posY)
    {
        auto hInstance = GetModuleHandle(NULL);

        static bool classRegistered = false;
        if (!classRegistered)
        {
            RegisterWindowClass(hInstance);
            classRegistered = true;
        }
        CreateWindowsWindow(hInstance);

        BOOL value = TRUE;
        ::DwmSetWindowAttribute(GetHWND(), DWMWA_USE_IMMERSIVE_DARK_MODE, &value, sizeof(value));

        s_WindowInstances[GetHWND()] = this;

        ShowWindow(m_Hwnd, SW_NORMAL);
        UpdateWindow(m_Hwnd);
    }

    static LRESULT CALLBACK wndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        Window* window = s_WindowInstances[hWnd];
        if (!window)
        {
            return DefWindowProcW(hWnd, message, wParam, lParam);
        }

        switch (message)
        {
            case WM_SETCURSOR:
            {
                if (window->GetCursor() && LOWORD(lParam) == HTCLIENT)
                {
                    SetCursor(window->GetCursor());
                    return true;
                }
                break;
            }
            case WM_NCCALCSIZE:
            {
                if (!window->HasCustomTitleBar() || IsIconic(hWnd))
                {
                    break;
                }
                if (IsZoomed(hWnd))
                {
                    FitMaximisedClientArea(*reinterpret_cast<RECT*>(lParam));
                }
                return 0;
            }
            case WM_NCHITTEST:
            {
                if (!window->HasCustomTitleBar())
                {
                    break;
                }
                return window->HitTest({ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) });
            }
            case WM_NCMOUSEMOVE:
            {
                if (window->HasCustomTitleBar())
                {
                    POINT position = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
                    ScreenToClient(hWnd, &position);
                    window->GetTempInputComponent().mouseX = position.x;
                    window->GetTempInputComponent().mouseY = position.y;
                }
                break;
            }
            case WM_NCLBUTTONDOWN:
            {
                if (window->HasCustomTitleBar() && wParam == HTCAPTION)
                {
                    window->OnTitleBarPressed();
                }
                break;
            }
            case WM_PAINT:
            {
                break;
            }
            case WM_SIZE:
            {
                if (wParam == SIZE_MINIMIZED)
                {
                    break;
                }
                window->OnResize(static_cast<int>(LOWORD(lParam) / window->GetContentScale()),
                    static_cast<int>(HIWORD(lParam) / window->GetContentScale()));
                break;
            }
            case WM_CLOSE:
            {
                window->OnClose();
                break;
            }
            case WM_KEYDOWN:
            case WM_KEYUP:
            {
                uint32_t scanCode = (HIWORD(lParam) & (KF_EXTENDED | 0xff));
                input::Key key = KeyMap::WindowsKeyToSparkKey(scanCode);

                input::KeyEvent keyEvent;
                keyEvent.key = key;
                keyEvent.state = message == WM_KEYDOWN ? input::KeyState::Down : input::KeyState::Up;

                window->GetTempInputComponent().keyEvents.push_back(keyEvent);
                window->GetTempInputComponent().keyStates[static_cast<int>(key)] = keyEvent.state;
                break;
            }
            case WM_MOVE:
            {
                if (IsIconic(hWnd))
                {
                    break;
                }
                window->OnMove(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
                break;
            }
            case WM_MOUSEMOVE:
            {
                //SetFocus(hWnd);
                window->GetTempInputComponent().mouseX = GET_X_LPARAM(lParam);
                window->GetTempInputComponent().mouseY = GET_Y_LPARAM(lParam);
                break;
            }
            case WM_LBUTTONDBLCLK:
            case WM_LBUTTONDOWN:
            {
                window->GetTempInputComponent().mouseButtonStates[static_cast<int>(input::MouseButton::Left)] = input::KeyState::Down;

                input::MouseEvent mouseEvent;
                mouseEvent.button = input::MouseButton::Left;
                mouseEvent.state = input::KeyState::Down;
                window->GetTempInputComponent().mouseEvents.push_back(mouseEvent);
                break;
            }
            case WM_LBUTTONUP:
            {
                window->GetTempInputComponent().mouseButtonStates[static_cast<int>(input::MouseButton::Left)] = input::KeyState::Up;

                input::MouseEvent mouseEvent;
                mouseEvent.button = input::MouseButton::Left;
                mouseEvent.state = input::KeyState::Up;
                window->GetTempInputComponent().mouseEvents.push_back(mouseEvent);
                break;
            }
            case WM_RBUTTONDBLCLK:
            case WM_RBUTTONDOWN:
            {
                window->GetTempInputComponent().mouseButtonStates[static_cast<int>(input::MouseButton::Right)] = input::KeyState::Down;

                input::MouseEvent mouseEvent;
                mouseEvent.button = input::MouseButton::Right;
                mouseEvent.state = input::KeyState::Down;
                window->GetTempInputComponent().mouseEvents.push_back(mouseEvent);
                break;
            }
            case WM_RBUTTONUP:
            {
                window->GetTempInputComponent().mouseButtonStates[static_cast<int>(input::MouseButton::Right)] = input::KeyState::Up;

                input::MouseEvent mouseEvent;
                mouseEvent.button = input::MouseButton::Right;
                mouseEvent.state = input::KeyState::Up;
                window->GetTempInputComponent().mouseEvents.push_back(mouseEvent);
                break;
            }
            case WM_MBUTTONDOWN:
            {
                window->GetTempInputComponent().mouseButtonStates[static_cast<int>(input::MouseButton::Middle)] = input::KeyState::Down;

                input::MouseEvent mouseEvent;
                mouseEvent.button = input::MouseButton::Middle;
                mouseEvent.state = input::KeyState::Down;
                window->GetTempInputComponent().mouseEvents.push_back(mouseEvent);
                break;
            }
            case WM_MBUTTONUP:
            {
                window->GetTempInputComponent().mouseButtonStates[static_cast<int>(input::MouseButton::Middle)] = input::KeyState::Up;

                input::MouseEvent mouseEvent;
                mouseEvent.button = input::MouseButton::Middle;
                mouseEvent.state = input::KeyState::Up;
                window->GetTempInputComponent().mouseEvents.push_back(mouseEvent);
                break;
            }
            case WM_XBUTTONDOWN:
            {
                input::MouseButton btn = lParam == XBUTTON1 ? input::MouseButton::Btn4 : input::MouseButton::Btn5;
                window->GetTempInputComponent().mouseButtonStates[static_cast<int>(btn)] = input::KeyState::Down;

                input::MouseEvent mouseEvent;
                mouseEvent.button = btn;
                mouseEvent.state = input::KeyState::Down;
                window->GetTempInputComponent().mouseEvents.push_back(mouseEvent);
                break;
            }
            case WM_XBUTTONUP:
            {
                input::MouseButton btn = lParam == XBUTTON1 ? input::MouseButton::Btn4 : input::MouseButton::Btn5;
                window->GetTempInputComponent().mouseButtonStates[static_cast<int>(btn)] = input::KeyState::Up;

                input::MouseEvent mouseEvent;
                mouseEvent.button = btn;
                mouseEvent.state = input::KeyState::Up;
                window->GetTempInputComponent().mouseEvents.push_back(mouseEvent);
                break;
            }
            case WM_MOUSEWHEEL:
            {
                window->GetTempInputComponent().mouseScrollDelta = -GET_WHEEL_DELTA_WPARAM(wParam) / 6;

                input::MouseEvent mouseEvent;
                mouseEvent.button = input::MouseButton::None;
                mouseEvent.scrollDelta = window->GetTempInputComponent().mouseScrollDelta;
                window->GetTempInputComponent().mouseEvents.push_back(mouseEvent);
                return 0;
            }
            case WM_MOUSEHWHEEL:
            {
                input::MouseEvent mouseEvent;
                mouseEvent.button = input::MouseButton::None;
                mouseEvent.horizontalScrollDelta = GET_WHEEL_DELTA_WPARAM(wParam) / 6.f;
                window->GetTempInputComponent().mouseEvents.push_back(mouseEvent);
                return 0;
            }
            case WM_DPICHANGED:
            {
                auto dpi = HIWORD(wParam);
                window->OnContentScaleChanged(dpi / 96.f, *reinterpret_cast<const RECT*>(lParam));
                return 0;
            }
        }
        return DefWindowProcW(hWnd, message, wParam, lParam);
    }


    void Window::RegisterWindowClass(HINSTANCE instance)
    {
        WNDCLASSEXW wcex;
        memset(&wcex, 0, sizeof(wcex));
        wcex.cbSize = sizeof(WNDCLASSEX);
        wcex.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
        wcex.lpfnWndProc = (WNDPROC) wndProc;
        wcex.cbClsExtra = 0;
        wcex.cbWndExtra = 0;
        wcex.hInstance = instance;
        wcex.hIcon = LoadIcon(NULL, IDI_WINLOGO);
        wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
        wcex.hbrBackground = NULL;
        wcex.lpszMenuName = NULL;
        wcex.lpszClassName = L"SparkApplication";
        wcex.hIconSm = NULL;

        if (!RegisterClassExW(&wcex))
        {
            debug::Log::Fatal("RegisterClassExW failed: Can not register window class.");
        }
    }


    void Window::CreateWindowsWindow(HINSTANCE instance)
    {
        DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
        LPCWSTR title = L"Spark";
        LPCWSTR windowClass = L"SparkApplication";
        m_Hwnd = CreateWindowW(windowClass, title, style, 0, 0, 1, 1, nullptr, nullptr, instance,
                               nullptr);

        if (!m_Hwnd)
        {
            debug::Log::Fatal("CreateWindowW failed: Cannot create window.");
        }

        // positions and sizes describe the client area, and the window has to be on a monitor before its scale is known.
        SetWindowPos(m_Hwnd, nullptr, m_PosX, m_PosY, 1, 1, SWP_NOZORDER | SWP_NOACTIVATE);
        const UINT dpi = GetDpiForWindow(m_Hwnd);
        m_ContentScale = dpi / 96.f;

        RECT rect = { m_PosX, m_PosY, m_PosX + GetWidth(), m_PosY + GetHeight() };
        AdjustWindowRectExForDpi(&rect, style, FALSE, 0, dpi);

        // there is no window manager to keep us on screen, the saved position may be on a monitor that no longer exists.
        MoveOntoMonitor(rect);

        const BOOL result = MoveWindow(m_Hwnd, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, false);
        SPARK_ASSERT(result);
    }

    void Window::Cleanup()
    {
        render::Renderer::Get<render::vulkan::VulkanRenderer>()->ReleaseSurface();
        DestroyWindow(m_Hwnd);
        s_WindowInstances.erase(m_Hwnd);
    }

    bool Window::EnableCustomTitleBar(const TitleBarDragTest& dragTest)
    {
        RECT rect = { m_RequestedPosX, m_RequestedPosY, m_RequestedPosX + GetWidth(), m_RequestedPosY + GetHeight() };
        MoveOntoMonitor(rect);

        m_TitleBarDragTest = dragTest;

        const MARGINS shadowMargins = { 0, 0, 1, 0 };
        DwmExtendFrameIntoClientArea(m_Hwnd, &shadowMargins);

        const BOOL result = SetWindowPos(m_Hwnd, nullptr, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
            SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        SPARK_ASSERT(result);
        return true;
    }

    void Window::Minimise()
    {
        ShowWindow(m_Hwnd, SW_MINIMIZE);
    }

    void Window::ToggleMaximised()
    {
        ShowWindow(m_Hwnd, IsZoomed(m_Hwnd) ? SW_RESTORE : SW_MAXIMIZE);
    }

    LRESULT Window::HitTest(const POINT& screenPosition) const
    {
        POINT position = screenPosition;
        ScreenToClient(m_Hwnd, &position);

        if (!IsZoomed(m_Hwnd))
        {
            RECT client = {};
            GetClientRect(m_Hwnd, &client);
            const int border = static_cast<int>(ResizeBorder * m_ContentScale);
            const bool left = position.x < border;
            const bool right = position.x >= client.right - border;

            if (position.y < border)
            {
                return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
            }
            if (position.y >= client.bottom - border)
            {
                return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
            }
            if (left || right)
            {
                return left ? HTLEFT : HTRIGHT;
            }
        }

        return m_TitleBarDragTest(position.x, position.y) ? HTCAPTION : HTCLIENT;
    }

    void Window::PushLeftMouseEvent(const input::KeyState state)
    {
        m_TempInputComponent.mouseButtonStates[static_cast<int>(input::MouseButton::Left)] = state;

        input::MouseEvent mouseEvent;
        mouseEvent.button = input::MouseButton::Left;
        mouseEvent.state = state;
        m_TempInputComponent.mouseEvents.push_back(mouseEvent);
    }

    void Window::OnTitleBarPressed()
    {
        m_TitleBarPressed = true;
        PushLeftMouseEvent(input::KeyState::Down);
    }

    void Window::ReleaseTitleBarMouse()
    {
        if (std::exchange(m_TitleBarPressed, false))
        {
            PushLeftMouseEvent(input::KeyState::Up);
        }
    }

    void Window::SetCursor(HCURSOR cursor)
    {
        m_Cursor = cursor;
    }

    input::InputComponent& Window::GetTempInputComponent()
    {
        return m_TempInputComponent;
    }

    void Window::OnContentScaleChanged(float contentScale, const RECT& windowRect)
    {
        m_ContentScale = contentScale;
        const BOOL result = MoveWindow(m_Hwnd, windowRect.left, windowRect.top,
            windowRect.right - windowRect.left, windowRect.bottom - windowRect.top, false);
        SPARK_ASSERT(result);
    }
}
