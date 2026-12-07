// macOS "Open" panel (see filedialog.cpp)
#import <AppKit/AppKit.h>
#include <string>

std::string pwMacOpenFileDialog(const char* title) {
    std::string result;
    @autoreleasepool {
        NSOpenPanel* panel = [NSOpenPanel openPanel];
        NSString* t = [NSString stringWithUTF8String:title];
        [panel setTitle:t];
        [panel setMessage:t];
        [panel setPrompt:@"Choose"];
        [panel setCanChooseFiles:YES];
        [panel setCanChooseDirectories:NO];
        [panel setAllowsMultipleSelection:NO];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        [panel setAllowedFileTypes:@[@"cue", @"bin", @"CUE", @"BIN"]];
#pragma clang diagnostic pop
        NSArray* dirs = NSSearchPathForDirectoriesInDomains(NSDownloadsDirectory, NSUserDomainMask, YES);
        if ([dirs count] > 0) [panel setDirectoryURL:[NSURL fileURLWithPath:[dirs objectAtIndex:0]]];
        if ([panel runModal] == NSModalResponseOK) {
            NSURL* url = [[panel URLs] firstObject];
            if (url) result = [url fileSystemRepresentation];
        }
    }
    return result;
}
