#include "platform/NativeFileDialog.h"

#if SPARK_PLATFORM_MAC

#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <memory>

namespace se
{
    std::future<std::string> detail::ShowNativeFileDialog(const NativeFileDialogMode mode, const NativeFileDialogOptions& options)
    {
        auto promise = std::make_shared<std::promise<std::string>>();
        auto result = promise->get_future();

        const NativeFileDialogOptions copy = options;
        dispatch_async(dispatch_get_main_queue(), ^{
            NSSavePanel* panel = mode == NativeFileDialogMode::Open ? [NSOpenPanel openPanel] : [NSSavePanel savePanel];
            if (!panel)
            {
                NSLog(@"Couldn't create a file panel. Does the app bundle have an identifier?");
                promise->set_value({});
                return;
            }
            NSString* title = [NSString stringWithUTF8String:copy.title.c_str()];
            [panel setTitle:title];
            [panel setMessage:title];
            if (UTType* type = [UTType typeWithFilenameExtension:[NSString stringWithUTF8String:copy.extension.c_str()]])
            {
                [panel setAllowedContentTypes:@[type]];
            }
            if (mode == NativeFileDialogMode::Save)
            {
                [panel setNameFieldStringValue:[NSString stringWithUTF8String:copy.defaultName.c_str()]];
            }

            [panel beginWithCompletionHandler:^(NSModalResponse response) {
                NSURL* url = response == NSModalResponseOK ? [panel URL] : nil;
                promise->set_value(url ? std::string([url fileSystemRepresentation]) : std::string());
            }];
        });
        return result;
    }
}

#endif
