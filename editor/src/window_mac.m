/* macOS's own full screen (the green button), which raylib does not see. */
#import <Cocoa/Cocoa.h>
#include <stdbool.h>

bool MacWindow_IsFullscreen(void* handle)
{
    NSWindow* window = (__bridge NSWindow*)handle;
    return window != nil && ([window styleMask] & NSWindowStyleMaskFullScreen) != 0;
}

void MacWindow_SetFullscreen(void* handle, bool on)
{
    NSWindow* window = (__bridge NSWindow*)handle;
    if (window != nil && MacWindow_IsFullscreen(handle) != on)
        [window toggleFullScreen:nil];
}

/* The Dock's icon: the engine's logo (editor/logo/nengine_logo.png), however
 * the editor was started (nengine.app, make e). No file: the icon stays. */
void MacWindow_SetDockIcon(const char* pngPath)
{
    NSString* path = [NSString stringWithUTF8String:pngPath];
    NSImage* image = [[NSImage alloc] initWithContentsOfFile:path];
    if (image != nil)
        [NSApp setApplicationIconImage:image];
}
