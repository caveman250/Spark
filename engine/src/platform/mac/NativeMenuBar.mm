#include "platform/NativeMenuBar.h"

#if SPARK_PLATFORM_MAC

#import <AppKit/AppKit.h>

@interface SparkMenuAction : NSObject
{
@public
    std::function<void()> callback;
}
- (void)invoke:(id)sender;
@end

@implementation SparkMenuAction

- (void)invoke:(id)sender
{
    callback();
}

@end

namespace se
{
    namespace
    {
        NSMenu* AddSubmenu(NSMenu* mainMenu, NSString* title)
        {
            NSMenuItem* item = [mainMenu addItemWithTitle:title action:nil keyEquivalent:@""];
            NSMenu* menu = [[NSMenu alloc] initWithTitle:title];
            [item setSubmenu:menu];
            return menu;
        }

        NSMenu* GetMainMenu()
        {
            if (NSMenu* mainMenu = [NSApp mainMenu])
            {
                return mainMenu;
            }

            NSMenu* mainMenu = [[NSMenu alloc] init];
            NSMenu* appMenu = AddSubmenu(mainMenu, @"");
            NSString* quit = [@"Quit " stringByAppendingString:[[NSProcessInfo processInfo] processName]];
            [appMenu addItemWithTitle:quit action:@selector(performClose:) keyEquivalent:@"q"];
            [NSApp setMainMenu:mainMenu];
            return mainMenu;
        }
    }

    bool NativeMenuBar::IsSupported()
    {
        return true;
    }

    void NativeMenuBar::AddMenu(const std::string& title, const NativeMenuItems& items)
    {
        NSMenu* menu = AddSubmenu(GetMainMenu(), [NSString stringWithUTF8String:title.c_str()]);
        for (const auto& [name, callback] : items)
        {
            SparkMenuAction* action = [[SparkMenuAction alloc] init];
            action->callback = callback;

            NSMenuItem* item = [menu addItemWithTitle:[NSString stringWithUTF8String:name.c_str()] action:@selector(invoke:) keyEquivalent:@""];
            [item setTarget:action];
            [item setRepresentedObject:action];
        }
    }
}

#endif
