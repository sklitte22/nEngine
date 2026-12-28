/* See editor_shell.hpp. No raylib here: <windows.h> and raylib.h clash. */
#include "editor_shell.hpp"
#include <cstdio>
#include <cstdlib>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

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
    std::string line = "sh -c " + QuoteArg(cmd);
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcessA(NULL, &line[0], NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
    {
        fprintf(stderr, "[editor] cannot start sh (is MSYS2's usr/bin in PATH?): %s\n", cmd.c_str());
        return -1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return (int)code;
}

void Shell_Open(const std::string& path, bool reveal)
{
    std::string win = path;
    for (char& c : win)
        if (c == '/')
            c = '\\';
    if (reveal)
        ShellExecuteA(NULL, "open", "explorer.exe", ("/select," + QuoteArg(win)).c_str(), NULL, SW_SHOWNORMAL);
    else
        ShellExecuteA(NULL, "open", win.c_str(), NULL, NULL, SW_SHOWNORMAL);
}

#else

int Shell_Run(const std::string& cmd)
{
    int rc = system(cmd.c_str());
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
