#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>

@interface NativeWindow : NSWindow
{
    bool movingWindow;
    bool capturingTitleBarMouse;
}
    -(void)initKeyReceiver;
@end