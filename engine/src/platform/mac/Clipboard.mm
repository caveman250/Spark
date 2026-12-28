#import "platform/Clipboard.h"
#import <AppKit/AppKit.h>

namespace se
{
    std::string Clipboard::GetText()
    {
        NSString* text = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
        return text ? std::string([text UTF8String]) : std::string{};
    }

    void Clipboard::SetText(const std::string& text)
    {
        NSPasteboard* pasteboard = [NSPasteboard generalPasteboard];
        [pasteboard clearContents];
        [pasteboard setString:[NSString stringWithUTF8String:text.c_str()] forType:NSPasteboardTypeString];
    }
}
