/* nengine.app's program (built by tools/make_mac_app.py): runs the app's
 * Contents/Resources/launch.sh and waits for it.
 *
 * A compiled, signed program and not the script itself: macOS asks the user
 * before an app reads Desktop, Documents or Downloads only for a program like
 * this, and gives the answer to everything it starts (make, the editor). A
 * script as the app's program is refused without a question.
 *
 * A downloaded app (still marked as downloaded) is started from a hidden,
 * read-only copy ("App Translocation"), away from the engine next to it: the
 * app's real place is asked of macOS, and its script runs from there. */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* Security.framework's calls for it (public since macOS 10.12, not in its headers) */
typedef Boolean (*IsTranslocatedFn)(CFURLRef path, bool* isTranslocated, CFErrorRef* error);
typedef CFURLRef (*OriginalPathFn)(CFURLRef translocatedPath, CFErrorRef* error);

/* bundle: the app's folder; made the real one if it runs from a translocated copy */
static void UntranslocatedBundle(char* bundle, size_t size)
{
    void* sec = dlopen("/System/Library/Frameworks/Security.framework/Security", RTLD_LAZY);
    if (sec == NULL)
        return;
    IsTranslocatedFn isTranslocated = (IsTranslocatedFn)dlsym(sec, "SecTranslocateIsTranslocatedURL");
    OriginalPathFn originalPath = (OriginalPathFn)dlsym(sec, "SecTranslocateCreateOriginalPathForURL");
    if (isTranslocated == NULL || originalPath == NULL)
        return;

    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8*)bundle, (CFIndex)strlen(bundle), true);
    if (url == NULL)
        return;
    bool translocated = false;
    if (isTranslocated(url, &translocated, NULL) && translocated)
    {
        CFURLRef real = originalPath(url, NULL);
        if (real != NULL)
        {
            char path[PATH_MAX];
            if (CFURLGetFileSystemRepresentation(real, true, (UInt8*)path, sizeof(path)))
                snprintf(bundle, size, "%s", path);
            CFRelease(real);
        }
    }
    CFRelease(url);
}

int main(void)
{
    char exe[PATH_MAX];
    uint32_t size = sizeof(exe);
    if (_NSGetExecutablePath(exe, &size) != 0)
        return 1;
    char bundle[PATH_MAX];
    if (realpath(exe, bundle) == NULL)
        return 1;

    /* .../nengine.app/Contents/MacOS/nengine -> .../nengine.app */
    for (int up = 0; up < 3; up++)
    {
        char* slash = strrchr(bundle, '/');
        if (slash == NULL)
            return 1;
        *slash = '\0';
    }
    UntranslocatedBundle(bundle, sizeof(bundle));

    char script[PATH_MAX];
    snprintf(script, sizeof(script), "%s/Contents/Resources/launch.sh", bundle);

    pid_t pid = fork();
    if (pid < 0)
        return 1;
    if (pid == 0)
    {
        execl("/bin/bash", "bash", script, (char*)NULL);
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0)
    {
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
