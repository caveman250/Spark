#import "NativeWindow.h"
#import "engine/input/Key.h"
#import "KeyMap.h"
#import "engine/input/InputComponent.h"
#include "engine/Application.h"
#include "platform/IWindow.h"
#include "Window.h"

static constexpr CGFloat TitleBarResizeBorder = 4.0;

@implementation NativeWindow

-(void)initKeyReceiver
{
    [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskFlagsChanged|NSEventMaskKeyDown|NSEventMaskKeyUp handler:^NSEvent * (NSEvent * theEvent)
    {
        auto app = se::Application::Get();
        auto inputComp = app->GetWorld()->GetSingletonComponent<se::input::InputComponent>();

        auto type = [theEvent type];
        bool modifierFlagsChanged = (NSEventMaskFromType(type) & NSEventMaskFlagsChanged) != 0;
        bool keyDown = (NSEventMaskFromType(type) & NSEventMaskKeyDown) != 0;

        auto keyCode = [theEvent keyCode];
        se::input::Key key = se::mac::KeyMap::MacKeyToSparkKey(keyCode);
        if (modifierFlagsChanged)
        {
            NSEventModifierFlags modifiers = [theEvent modifierFlags];

            switch (key)
            {
                case se::input::Key::LeftSuper:
                case se::input::Key::RightSuper:
                    keyDown = modifiers & NSEventModifierFlagCommand;
                    break;
                case se::input::Key::LeftShift:
                case se::input::Key::RightShift:
                    keyDown = modifiers & NSEventModifierFlagShift;
                    break;
                case se::input::Key::LeftControl:
                case se::input::Key::RightControl:
                    keyDown = modifiers & NSEventModifierFlagControl;
                    break;
                case se::input::Key::LeftAlt:
                case se::input::Key::RightAlt:
                    keyDown = modifiers & NSEventModifierFlagOption;
                    break;
                default:
                    return theEvent;
            }

            se::input::KeyEvent keyEvent;
            keyEvent.key = key;
            keyEvent.state = keyDown ? se::input::KeyState::Down : se::input::KeyState::Up;

            inputComp->keyEvents.push_back(keyEvent);
            inputComp->keyStates[static_cast<int>(key)] = keyEvent.state;
        }
        else
        {
           inputComp->keyStates[static_cast<int>(key)] = keyDown ?
                    se::input::KeyState::Down :
                    se::input::KeyState::Up;

            se::input::KeyEvent keyEvent;
            keyEvent.key = key;
            keyEvent.state = keyDown ? se::input::KeyState::Down : se::input::KeyState::Up;
            inputComp->keyEvents.push_back(keyEvent);
        }

        return theEvent;
    }];
}

- (void)keyDown:(NSEvent*) event
{
    // ignore
}

- (void)keyUp:(NSEvent*) event
{
    // ignore
}

- (bool)isTitleBarContentEvent:(NSEvent*)event
{
    if (!([self styleMask] & NSWindowStyleMaskFullSizeContentView))
    {
        return false;
    }

    const NSPoint location = [event locationInWindow];
    const NSRect content = [[self contentView] frame];
    if (location.y < NSMaxY([self contentLayoutRect]) || location.y > NSMaxY(content) - TitleBarResizeBorder ||
        location.x < TitleBarResizeBorder || location.x > NSMaxX(content) - TitleBarResizeBorder)
    {
        return false;
    }

    for (const NSWindowButton type : { NSWindowCloseButton, NSWindowMiniaturizeButton, NSWindowZoomButton })
    {
        NSButton* button = [self standardWindowButton:type];
        if (button && NSPointInRect([button convertPoint:location fromView:nil], [button bounds]))
        {
            return false;
        }
    }
    return true;
}

- (void)sendEvent:(NSEvent*)event
{
    switch ([event type])
    {
        case NSEventTypeLeftMouseDown:
            capturingTitleBarMouse = [self isTitleBarContentEvent:event];
            if (capturingTitleBarMouse)
            {
                if (![self isKeyWindow])
                {
                    [NSApp activateIgnoringOtherApps:YES];
                    [self makeKeyAndOrderFront:nil];
                }
                [self mouseDown:event];
                return;
            }
            break;
        case NSEventTypeLeftMouseDragged:
            if (capturingTitleBarMouse)
            {
                [self mouseDragged:event];
                return;
            }
            break;
        case NSEventTypeLeftMouseUp:
            if (capturingTitleBarMouse)
            {
                capturingTitleBarMouse = false;
                [self mouseUp:event];
                return;
            }
            break;
        default:
            break;
    }
    [super sendEvent:event];
}

- (void)performTitleBarDoubleClick
{
    NSString* action = [[NSUserDefaults standardUserDefaults] stringForKey:@"AppleActionOnDoubleClick"];
    if ([action isEqualToString:@"Minimize"])
    {
        [self performMiniaturize:nil];
    }
    else if (![action isEqualToString:@"None"])
    {
        [self performZoom:nil];
    }
}

- (void)updateMousePosition:(NSEvent*)event
{
    auto app = se::Application::Get();
    auto window = app->GetWindow();
    auto inputComp = app->GetWorld()->GetSingletonComponent<se::input::InputComponent>();
    NSPoint locationInView = [[self contentView] convertPoint:[event locationInWindow] fromView:nil];
    inputComp->mouseX = locationInView.x * window->GetContentScale();
    inputComp->mouseY = ([[self contentView] frame].size.height - locationInView.y) * window->GetContentScale();
}

- (void)mouseDown:(NSEvent*) event
{
    movingWindow = false;
    auto app = se::Application::Get();
    auto inputComp = app->GetWorld()->GetSingletonComponent<se::input::InputComponent>();
    inputComp->mouseButtonStates[static_cast<int>(se::input::MouseButton::Left)] = se::input::KeyState::Down;

    se::input::MouseEvent mouseEvent;
    mouseEvent.button = se::input::MouseButton::Left;
    mouseEvent.state = se::input::KeyState::Down;
    inputComp->mouseEvents.push_back(mouseEvent);

    [self updateMousePosition:event];
    const auto* window = static_cast<se::mac::Window*>(app->GetWindow());
    if (window && window->IsTitleBarDragArea(inputComp->mouseX, inputComp->mouseY))
    {
        if ([event clickCount] == 2)
        {
            [self performTitleBarDoubleClick];
        }
        else
        {
            movingWindow = true;
            [self performWindowDragWithEvent:event];
        }
    }
}

- (void)rightMouseDown:(NSEvent*) event
{
    auto app = se::Application::Get();
    auto inputComp = app->GetWorld()->GetSingletonComponent<se::input::InputComponent>();
    inputComp->mouseButtonStates[static_cast<int>(se::input::MouseButton::Right)] = se::input::KeyState::Down;

    se::input::MouseEvent mouseEvent;
    mouseEvent.button = se::input::MouseButton::Right;
    mouseEvent.state = se::input::KeyState::Down;
    inputComp->mouseEvents.push_back(mouseEvent);
}

- (void)mouseUp:(NSEvent*) event
{
    movingWindow = false;
    auto app = se::Application::Get();
    auto inputComp = app->GetWorld()->GetSingletonComponent<se::input::InputComponent>();
    inputComp->mouseButtonStates[static_cast<int>(se::input::MouseButton::Left)] = se::input::KeyState::Up;

    se::input::MouseEvent mouseEvent;
    mouseEvent.button = se::input::MouseButton::Left;
    mouseEvent.state = se::input::KeyState::Up;
    inputComp->mouseEvents.push_back(mouseEvent);
}

- (void)rightMouseUp:(NSEvent*) event
{
    auto app = se::Application::Get();
    auto inputComp = app->GetWorld()->GetSingletonComponent<se::input::InputComponent>();
    inputComp->mouseButtonStates[static_cast<int>(se::input::MouseButton::Right)] = se::input::KeyState::Up;

    se::input::MouseEvent mouseEvent;
    mouseEvent.button = se::input::MouseButton::Right;
    mouseEvent.state = se::input::KeyState::Up;
    inputComp->mouseEvents.push_back(mouseEvent);
}

- (void)scrollWheel:(NSEvent*)event
{
    auto app = se::Application::Get();
    auto inputComp = app->GetWorld()->GetSingletonComponent<se::input::InputComponent>();
    inputComp->mouseScrollDelta = [event scrollingDeltaY];

    auto window = app->GetWindow();
    const auto contentScale = window ? window->GetContentScale() : 1.f;

    se::input::MouseEvent mouseEvent;
    mouseEvent.button = se::input::MouseButton::None;
    mouseEvent.scrollDelta = -inputComp->mouseScrollDelta;
    mouseEvent.horizontalScrollDelta = [event scrollingDeltaX] * contentScale;
    inputComp->mouseEvents.push_back(mouseEvent);
}

- (void)mouseEntered:(NSEvent *)event
{
    [super mouseEntered:event];
    [[NSCursor pointingHandCursor] set];
}

- (void)mouseExited:(NSEvent *)event
{
    [super mouseExited:event];
    [[NSCursor arrowCursor] set];
}

- (void)mouseMoved:(NSEvent*)event
{
    if (movingWindow)
    {
        [self mouseUp:event];
    }
    [self updateMousePosition:event];
}

- (void)mouseDragged:(NSEvent*)event
{
    if (movingWindow)
    {
        return;
    }

    auto app = se::Application::Get();
    auto window = app->GetWindow();
    auto inputComp = app->GetWorld()->GetSingletonComponent<se::input::InputComponent>();

    if (inputComp->mouseButtonStates[static_cast<int>(se::input::MouseButton::Left)] != se::input::KeyState::Down)
    {
        inputComp->mouseButtonStates[static_cast<int>(se::input::MouseButton::Left)] = se::input::KeyState::Down;

        se::input::MouseEvent mouseEvent;
        mouseEvent.button = se::input::MouseButton::Left;
        mouseEvent.state = se::input::KeyState::Down;
        inputComp->mouseEvents.push_back(mouseEvent);
    }

    NSPoint locationInView = [[self contentView] convertPoint:[event locationInWindow] fromView:nil];
    inputComp->mouseX = locationInView.x * window->GetContentScale();
    inputComp->mouseY = ([[self contentView] frame].size.height - locationInView.y) * window->GetContentScale();
}

- (void)rightMouseDragged:(NSEvent*)event
{
    auto app = se::Application::Get();
    auto window = app->GetWindow();
    auto inputComp = app->GetWorld()->GetSingletonComponent<se::input::InputComponent>();

    if (inputComp->mouseButtonStates[static_cast<int>(se::input::MouseButton::Right)] != se::input::KeyState::Down)
    {
        inputComp->mouseButtonStates[static_cast<int>(se::input::MouseButton::Right)] = se::input::KeyState::Down;

        se::input::MouseEvent mouseEvent;
        mouseEvent.button = se::input::MouseButton::Right;
        mouseEvent.state = se::input::KeyState::Down;
        inputComp->mouseEvents.push_back(mouseEvent);
    }

    NSPoint locationInView = [[self contentView] convertPoint:[event locationInWindow] fromView:nil];
    inputComp->mouseX = locationInView.x * window->GetContentScale();
    inputComp->mouseY = ([[self contentView] frame].size.height - locationInView.y) * window->GetContentScale();
}

- (void)onWindowMoved:(NSNotification *)notification {
    auto window = se::Application::Get()->GetWindow();
    if (window)
    {
        NSPoint origin = [self frame].origin;
     window->OnMove((int)origin.x, (int)origin.y);
    }
}

@end