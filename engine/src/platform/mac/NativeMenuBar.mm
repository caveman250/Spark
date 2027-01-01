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
    static void InsertItems(NSMenu* menu, NSInteger index, const NativeMenuItems& items)
    {
        for (const auto& [name, callback] : items)
        {
            SparkMenuAction* action = [[SparkMenuAction alloc] init];
            action->callback = callback;

            NSMenuItem* item = [menu insertItemWithTitle:[NSString stringWithUTF8String:name.c_str()] action:@selector(invoke:) keyEquivalent:@"" atIndex:index++];
            [item setTarget:action];
            [item setRepresentedObject:action];
        }
    }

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
        InsertItems(menu, [menu numberOfItems], items);
    }

    void NativeMenuBar::AddAppMenuItems(const NativeMenuItems& items)
    {
        NSMenu* appMenu = [[GetMainMenu() itemAtIndex:0] submenu];
        [appMenu insertItem:[NSMenuItem separatorItem] atIndex:0];
        InsertItems(appMenu, 0, items);
    }
}

#endif
