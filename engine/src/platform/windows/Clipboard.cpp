#include "platform/Clipboard.h"

#include <Windows.h>

namespace se
{
    std::string Clipboard::GetText()
    {
        std::string result = {};
        if (!OpenClipboard(nullptr))
        {
            return result;
        }

        if (const HANDLE handle = GetClipboardData(CF_TEXT))
        {
            if (const auto* text = static_cast<const char*>(GlobalLock(handle)))
            {
                result = text;
                GlobalUnlock(handle);
            }
        }
        CloseClipboard();
        return result;
    }

    void Clipboard::SetText(const std::string& text)
    {
        if (!OpenClipboard(nullptr))
        {
            return;
        }

        EmptyClipboard();
        if (const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1))
        {
            memcpy(GlobalLock(memory), text.c_str(), text.size() + 1);
            GlobalUnlock(memory);
            SetClipboardData(CF_TEXT, memory);
        }
        CloseClipboard();
    }
}
