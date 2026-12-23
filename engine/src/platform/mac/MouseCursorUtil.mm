#import "platform/MouseCursorUtil.h"
#import "engine/Application.h"
#import "Window.h"
#import <AppKit/AppKit.h>

namespace se
{
    void MouseCursorUtil::InitCursors()
    {
        // nothing to do.
    }

    void MouseCursorUtil::FreeCursors()
    {
        // nothing to do.
    }

    void MouseCursorUtil::SetMouseCursor(MouseCursor cursor)
    {
        mac::Window* window = static_cast<mac::Window*>(Application::Get()->GetWindow());
        NSCursor* selectedCursor = nullptr;
        switch(cursor)
        {
            case MouseCursor::Arrow:
                selectedCursor = [NSCursor arrowCursor];
                break;
            case MouseCursor::IBeam:
                selectedCursor = [NSCursor IBeamCursor];
                break;
            case MouseCursor::ResizeLeftRight:
                selectedCursor = [NSCursor resizeLeftRightCursor];
                break;
            case MouseCursor::ResizeUpDown:
                selectedCursor = [NSCursor resizeUpDownCursor];
                break;
            case MouseCursor::ResizeTopLeftBottomRight:
                selectedCursor = [NSCursor frameResizeCursorFromPosition:NSCursorFrameResizePositionTopLeft
                                                            inDirections:NSCursorFrameResizeDirectionsAll];
                break;
            case MouseCursor::ResizeTopRightBottomLeft:
                selectedCursor = [NSCursor frameResizeCursorFromPosition:NSCursorFrameResizePositionTopRight
                                                            inDirections:NSCursorFrameResizeDirectionsAll];
                break;
        }

        [window->GetView() setCurrentCursor:selectedCursor];
        [selectedCursor set];
    }
}