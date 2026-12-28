/* window_mac.m's functions where there is no macOS (Windows, Linux): no own
 * full screen to follow, and the logo goes on the window (title bar, taskbar). */
#ifndef __APPLE__
#include <raylib.h>
#include <stdbool.h>
#include <stddef.h>

bool MacWindow_IsFullscreen(void* handle)
{
    (void)handle;
    return false;
}

void MacWindow_SetFullscreen(void* handle, bool on)
{
    (void)handle;
    (void)on;
}

void MacWindow_SetDockIcon(const char* pngPath)
{
    if (!FileExists(pngPath))
        return;
    Image icon = LoadImage(pngPath);
    if (icon.data != NULL)
    {
        ImageFormat(&icon, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8); // what SetWindowIcon takes
        SetWindowIcon(icon);
        UnloadImage(icon);
    }
}
#endif
