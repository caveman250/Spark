#include "platform/Clipboard.h"

#include <SDL.h>

namespace se
{
    std::string Clipboard::GetText()
    {
        char* text = SDL_GetClipboardText();
        std::string result = text ? text : "";
        SDL_free(text);
        return result;
    }

    void Clipboard::SetText(const std::string& text)
    {
        SDL_SetClipboardText(text.c_str());
    }
}
