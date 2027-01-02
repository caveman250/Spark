#import "Window.h"
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#import <AppKit/AppKit.h>
#import "engine/render/metal/MetalRenderer.h"
#import "platform/PlatformRunLoop.h"
#import "NativeWindow.h"
#import "AppDelegate.h"

namespace se
{
    IWindow* IWindow::CreatePlatformWindow(int posX, int posY, int resX, int resY)
    {
        return new mac::Window(posX, posY, resX, resY);
    }
}

namespace se::mac
{
    static constexpr float TitleBarButtonMargin = 8.f;

    Window::Window(int posX, int posY, int resX, int resY)
            : IWindow(posX, posY, resX, resY)
    {
        NSRect frame = NSMakeRect(posX, posY, resX, resY);

        NSUInteger styleMask =
                NSWindowStyleMaskTitled |
                NSWindowStyleMaskResizable |
                NSWindowStyleMaskClosable |
                NSWindowStyleMaskMiniaturizable;


        NSBackingStoreType backing = NSBackingStoreBuffered;

        m_Window = [[NativeWindow alloc] initWithContentRect:frame styleMask:styleMask backing:backing defer:NO];
        [(NativeWindow*)m_Window initKeyReceiver];
        [[NSNotificationCenter defaultCenter] addObserver:m_Window
                                                 selector:@selector(onWindowMoved:)
                                                     name:NSWindowDidMoveNotification
                                                   object:m_Window];

        [m_Window setAcceptsMouseMovedEvents:YES];
        //[m_Window setTitlebarAppearsTransparent: true];
        //NSColor* bg = [NSColor colorWithCalibratedRed:0.13f green:0.13f blue:0.13f alpha:1.0f];
        //[m_Window setBackgroundColor: bg];
        [m_Window setAppearance: [NSAppearance appearanceNamed:NSAppearanceNameVibrantDark]];
        //[m_Window center];

        auto renderer = se::render::Renderer::Get<se::render::metal::MetalRenderer>();
        m_View = [[SparkView alloc] initWithFrame:frame device:renderer->GetDevice()];
        [m_View retain];

        [m_View createTrackingArea];
        [m_View setCurrentCursor:[NSCursor arrowCursor]];

        [m_View setClearColor:MTLClearColorMake(0, 0, 0, 1)];
        [m_View setColorPixelFormat:MTLPixelFormatBGRA8Unorm];
        [m_View setDepthStencilPixelFormat:MTLPixelFormatDepth32Float];
        [m_View setClearDepth:1.f];
        [m_View setDrawableSize:CGSize { static_cast<double>(resX), static_cast<double>(resY) } ];
        [m_View setPreferredFramesPerSecond: 144];
        m_ContentScale = [[m_View layer] contentsScale];

        NSRect viewport = [m_View bounds];
        NSRect backingSize = [m_View convertRectToBacking:viewport];

        m_ContentScale = backingSize.size.width / viewport.size.width;
        [[m_View layer] setContentsScale: m_ContentScale];
        [m_View setDrawableSize: NSSizeToCGSize(backingSize.size)];

        [m_Window setContentView:m_View];
        [m_Window setTitle:[[NSString alloc] initWithUTF8String:"Spark"]];
        [m_Window makeKeyAndOrderFront:m_Window];
        [m_Window retain];
    }

    Window::~Window()
    {
        Cleanup();
    }

    bool Window::EnableCustomTitleBar(const TitleBarDragTest& dragTest)
    {
        m_TitleBarDragTest = dragTest;

        const NSRect frame = NSMakeRect(m_PosX, m_PosY, m_SizeX, m_SizeY);
        [m_Window setTitlebarAppearsTransparent:YES];
        [m_Window setTitleVisibility:NSWindowTitleHidden];
        [m_Window setStyleMask:[m_Window styleMask] | NSWindowStyleMaskFullSizeContentView];
        [m_Window setFrame:frame display:YES];
        [m_Window setMovable:NO];
        return true;
    }

    float Window::GetTitleBarInset() const
    {
        if (!m_TitleBarDragTest || ([m_Window styleMask] & NSWindowStyleMaskFullScreen))
        {
            return 0.f;
        }
        return static_cast<float>(NSMaxX([[m_Window standardWindowButton:NSWindowZoomButton] frame])) + TitleBarButtonMargin;
    }

    void Window::Cleanup()
    {
        auto view = [m_Window contentView];
        [view release];
        [m_Window release];
    }
}
