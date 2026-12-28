/* See editor_shell.hpp. No raylib here: <windows.h> and raylib.h clash. */
#include "editor_shell.hpp"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <mutex>

/* Every command, in nengine/.editor_shell.log: started (before it runs) and
 * done, with its exit code. If the editor ever hangs, the last "start" line
 * without a "done" is what it waits for. The file starts again past 256 KB. */
static void ShellLog(const char* what, const std::string& cmd, int rc)
{
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    std::string path = std::string(NENGINE_TOP_DIR) + "/.editor_shell.log";
    FILE* f = fopen(path.c_str(), "ab");
    if (!f)
        return;
    if (ftell(f) > 256 * 1024)
    {
        fclose(f);
        f = fopen(path.c_str(), "wb");
        if (!f)
            return;
    }
    char when[32];
    time_t now = time(NULL);
    strftime(when, sizeof(when), "%H:%M:%S", localtime(&now));
    if (rc == -999)
        fprintf(f, "%s start %s\n", when, cmd.c_str());
    else
        fprintf(f, "%s %s (%d) %s\n", when, what, rc, cmd.c_str());
    fclose(f);
}

void Shell_Note(const std::string& text)
{
    ShellLog("note", text, 0);
}

// "... &": it goes on by itself, nobody waits for it
static bool InBackground(const std::string& cmd)
{
    size_t end = cmd.find_last_not_of(" \t\r\n");
    return end != std::string::npos && cmd[end] == '&' && (end == 0 || cmd[end - 1] != '&');
}

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <thread>

// one argument for a Windows command line, quoted as the C runtime reads it
static std::string QuoteArg(const std::string& s)
{
    std::string out = "\"";
    size_t slashes = 0;
    for (char c : s)
    {
        if (c == '\\')
        {
            slashes++;
            continue;
        }
        if (c == '"')
            out.append(slashes * 2 + 1, '\\'); // the backslashes, and one for the quote
        else
            out.append(slashes, '\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, '\\'); // before the closing quote
    return out + "\"";
}

int Shell_Run(const std::string& cmd)
{
    ShellLog("start", cmd, -999);
    std::string line = "sh -c " + QuoteArg(cmd);
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcessA(NULL, &line[0], NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
    {
        fprintf(stderr, "[editor] cannot start sh (is MSYS2's usr/bin in PATH?): %s\n", cmd.c_str());
        ShellLog("cannot start sh", cmd, -1);
        return -1;
    }
    if (InBackground(cmd))
    {
        // sh can stay until what it started ends (MSYS2): do not wait for it
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        ShellLog("left running", cmd, 0);
        return 0;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    ShellLog("done", cmd, (int)code);
    return (int)code;
}

bool Shell_StartProgram(const std::string& exe, const std::string& dir)
{
    std::string line = QuoteArg(exe);
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcessA(exe.c_str(), &line[0], NULL, NULL, FALSE, 0, NULL, dir.c_str(), &si, &pi))
    {
        ShellLog("cannot start program", exe + " (error " + std::to_string((int)GetLastError()) + ")", -1);
        return false;
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    ShellLog("started program", exe, 0);
    return true;
}

void Shell_Open(const std::string& path, bool reveal)
{
    std::string win = path;
    for (char& c : win)
        if (c == '/')
            c = '\\';
    ShellLog(reveal ? "show in Explorer" : "open", win, 0);
    /* On a thread of its own: ShellExecute can wait (for "Open with", or for the
     * app it starts), and the editor's window would stop answering meanwhile.
     * It wants COM on its thread. */
    std::thread([win, reveal]() {
        CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        if (reveal)
            ShellExecuteA(NULL, "open", "explorer.exe", ("/select," + QuoteArg(win)).c_str(), NULL, SW_SHOWNORMAL);
        else
            ShellExecuteA(NULL, "open", win.c_str(), NULL, NULL, SW_SHOWNORMAL);
        CoUninitialize();
    }).detach();
}

#else

int Shell_Run(const std::string& cmd)
{
    ShellLog("start", cmd, -999);
    int rc = system(cmd.c_str());
    ShellLog(InBackground(cmd) ? "left running" : "done", cmd, rc);
    return rc;
}

static std::string Quote(const std::string& s)
{
    std::string out = "'";
    for (char c : s)
    {
        if (c == '\'')
            out += "'\\''";
        else
            out += c;
    }
    return out + "'";
}

bool Shell_StartProgram(const std::string& exe, const std::string& dir)
{
    std::string cmd = "cd " + Quote(dir) + " && " + Quote(exe) + " &";
    return system(cmd.c_str()) == 0;
}

void Shell_Open(const std::string& path, bool reveal)
{
#ifdef __APPLE__
    std::string cmd = std::string("open ") + (reveal ? "-R " : "") + Quote(path);
#else
    (void)reveal;
    std::string cmd = "xdg-open " + Quote(path);
#endif
    if (system((cmd + " >/dev/null 2>&1 &").c_str()) != 0)
        fprintf(stderr, "[editor] failed: %s\n", cmd.c_str());
}
#endif
