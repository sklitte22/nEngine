/* nengine.app's program (built by tools/make_mac_app.py): runs the app's
 * Contents/Resources/launch.sh and waits for it.
 *
 * A compiled, signed program and not the script itself: macOS asks the user
 * before an app reads Desktop, Documents or Downloads only for a program like
 * this, and gives the answer to everything it starts (make, the editor). A
 * script as the app's program is refused without a question. */
#include <limits.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void)
{
    char exe[PATH_MAX];
    uint32_t size = sizeof(exe);
    if (_NSGetExecutablePath(exe, &size) != 0)
        return 1;
    char real[PATH_MAX];
    if (realpath(exe, real) == NULL)
        return 1;

    /* .../nengine.app/Contents/MacOS/nengine -> .../Contents/Resources/launch.sh */
    char* slash = strrchr(real, '/');
    if (slash == NULL)
        return 1;
    *slash = '\0';
    char script[PATH_MAX];
    snprintf(script, sizeof(script), "%s/../Resources/launch.sh", real);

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
