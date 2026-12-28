/* See editor_shell.hpp. No raylib here: <windows.h> and raylib.h clash. */
#include "editor_shell.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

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
        HINSTANCE r;
        if (reveal)
            r = ShellExecuteA(NULL, "open", "explorer.exe", ("/select," + QuoteArg(win)).c_str(), NULL, SW_SHOWNORMAL);
        else
            r = ShellExecuteA(NULL, "open", win.c_str(), NULL, NULL, SW_SHOWNORMAL);
        CoUninitialize();
        ShellLog("opened (>32 is ok)", win, (int)(intptr_t)r);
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

static std::string ShQuote(const std::string& s)
{
    std::string out = "'";
    for (char c : s)
        out += (c == '\'') ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}

void Shell_OpenCode(const std::string& path, int line, const std::string& root)
{
    std::thread([path, line, root]() {
        std::string where = ShQuote(path + ":" + std::to_string(line));
        const char* appCli = "/Applications/Visual Studio Code.app/Contents/Resources/app/bin/code";
        FILE* f = fopen(appCli, "rb");
        if (f)
        {
            fclose(f);
            Shell_Run(ShQuote(appCli) + " " + ShQuote(root) + " -g " + where + " >/dev/null 2>&1 &");
        }
        else if (Shell_Run("command -v code >/dev/null 2>&1") == 0)
            Shell_Run("code " + ShQuote(root) + " -g " + where + " >/dev/null 2>&1 &");
        else
            Shell_Open(path);
    }).detach();
}

/* ---------- the main loop's watch ---------- */

static std::atomic<unsigned> sTicks{ 0 };

void Shell_Watchdog_Tick()
{
    sTicks++;
}

#ifdef _WIN32
static HANDLE sMainThread = NULL;

/* The main thread's return addresses, up to max: read while it is stopped.
 * Nothing here may use the heap (the main thread may hold its lock). */
static int MainStack(DWORD64* pcs, int max)
{
    if (SuspendThread(sMainThread) == (DWORD)-1)
        return 0;
    CONTEXT ctx;
    ZeroMemory(&ctx, sizeof(ctx));
    ctx.ContextFlags = CONTEXT_FULL;
    int n = 0;
    if (GetThreadContext(sMainThread, &ctx))
    {
        while (n < max && ctx.Rip)
        {
            pcs[n++] = ctx.Rip;
            DWORD64 base = 0;
            PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(ctx.Rip, &base, NULL);
            if (fn)
            {
                PVOID data;
                DWORD64 frame;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, ctx.Rip, fn, &ctx, &data, &frame, NULL);
            }
            else
            {
                ctx.Rip = *(DWORD64*)ctx.Rsp; // a leaf function: the return address is on top
                ctx.Rsp += 8;
            }
        }
    }
    ResumeThread(sMainThread);
    return n;
}

// the exe's ImageBase as its file says (what addr2line counts from)
static DWORD64 FileImageBase(const char* exe)
{
    DWORD64 base = 0x140000000ULL;
    FILE* f = fopen(exe, "rb");
    if (!f)
        return base;
    unsigned char h[4096];
    size_t got = fread(h, 1, sizeof(h), f);
    fclose(f);
    if (got < 0x40)
        return base;
    DWORD pe = *(DWORD*)(h + 0x3c);
    if (pe + 24 + 32 > got || memcmp(h + pe, "PE\0\0", 4) != 0)
        return base;
    unsigned char* opt = h + pe + 24;
    if (*(WORD*)opt == 0x20b) // PE32+
        base = *(DWORD64*)(opt + 24);
    return base;
}

static void ReportStuck(int seconds)
{
    DWORD64 pcs[48];
    int n = MainStack(pcs, 48);
    char exe[MAX_PATH] = { 0 };
    GetModuleFileNameA(NULL, exe, MAX_PATH);
    HMODULE self = GetModuleHandleA(NULL);
    DWORD64 fileBase = FileImageBase(exe);
    Shell_Note("STUCK: the editor has drawn no frame for " + std::to_string(seconds) + " s; the main thread stands in:");
    std::string ours;
    for (int i = 0; i < n; i++)
    {
        HMODULE mod = NULL;
        char name[MAX_PATH] = "?";
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)pcs[i], &mod);
        if (mod)
            GetModuleFileNameA(mod, name, MAX_PATH);
        const char* shortName = strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name;
        char line[400];
        snprintf(line, sizeof(line), "  #%d %s+0x%llx", i, shortName,
                 (unsigned long long)(pcs[i] - (DWORD64)(uintptr_t)mod));
        Shell_Note(line);
        if (mod == self)
        {
            char a[32];
            snprintf(a, sizeof(a), " 0x%llx", (unsigned long long)(pcs[i] - (DWORD64)(uintptr_t)self + fileBase));
            ours += a;
        }
    }
    if (!ours.empty())
    {
        std::string log = std::string(NENGINE_TOP_DIR) + "/.editor_shell.log";
        Shell_Run("addr2line -f -C -p -e " + ShQuote(exe) + ours + " >> " + ShQuote(log) + " 2>&1");
    }
}

void Shell_Watchdog_Start()
{
    Shell_Note(std::string("watch on the main loop started (editor built ") + __DATE__ + " " + __TIME__ + ")");
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &sMainThread,
                    THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
    std::thread([]() {
        unsigned last = sTicks;
        int still = 0; // half seconds without a frame
        for (;;)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            unsigned now = sTicks;
            if (now != last)
            {
                if (still >= 6)
                    Shell_Note("the editor draws again (it stood " + std::to_string(still / 2) + " s)");
                last = now;
                still = 0;
                continue;
            }
            still++;
            if (still == 6 || still == 30) // 3 s, and again at 15 s
                ReportStuck(still / 2);
        }
    }).detach();
}
#else
void Shell_Watchdog_Start()
{
    Shell_Note(std::string("watch on the main loop started (editor built ") + __DATE__ + " " + __TIME__ + ")");
    std::thread([]() {
        unsigned last = sTicks;
        int still = 0;
        for (;;)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            unsigned now = sTicks;
            if (now != last)
            {
                if (still >= 6)
                    Shell_Note("the editor draws again (it stood " + std::to_string(still / 2) + " s)");
                last = now;
                still = 0;
                continue;
            }
            if (++still == 6)
                Shell_Note("STUCK: the editor has drawn no frame for 3 s");
        }
    }).detach();
}
#endif
