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
#include <sys/stat.h>
#include <csignal>
#ifndef _WIN32
#include <unistd.h>
#endif

/* Every command, in nengine/.editor_shell.log: started (before it runs) and
 * done, with its exit code. If the editor ever hangs, the last "start" line
 * without a "done" is what it waits for. The file starts again past 256 KB. */
void Shell_Stage(const char* what);

static void ShellLog(const char* what, const std::string& cmd, int rc)
{
    Shell_Stage("writing .editor_shell.log (waiting for its lock)");
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    Shell_Stage("writing .editor_shell.log");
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
    Shell_Stage("after writing .editor_shell.log");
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
    /* Not the make that started the editor (make e): its jobserver and level.
     * GAME and TOPDIR came as C:/... (MSYS2 turns paths in the environment
     * into Windows ones for a Windows program); the makefiles take them back. */
    std::string line = "sh -c " + QuoteArg("unset MAKEFLAGS MFLAGS MAKELEVEL; " + cmd);
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    /* Below normal: a build on every core must not take the time the editor
     * needs to answer its window (make and gcc get it from sh). */
    if (!CreateProcessA(NULL, &line[0], NULL, NULL, FALSE, BELOW_NORMAL_PRIORITY_CLASS, NULL, NULL, &si, &pi))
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
    // what it prints (raylib's lines too) in nengine/.editor_out.log: no terminal waits for it
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    std::string outPath = std::string(NENGINE_TOP_DIR) + "/.editor_out.log";
    HANDLE out = CreateFileA(outPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, NULL);
    if (out != INVALID_HANDLE_VALUE)
    {
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = NULL;
        si.hStdOutput = out;
        si.hStdError = out;
    }
    BOOL started = CreateProcessA(exe.c_str(), &line[0], NULL, NULL, out != INVALID_HANDLE_VALUE, 0, NULL,
                                  dir.c_str(), &si, &pi);
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    if (!started)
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

#ifdef _WIN32
void Shell_QuitNow()
{
    fflush(NULL);
    TerminateProcess(GetCurrentProcess(), 0);
}
#else
void Shell_QuitNow()
{
    fflush(NULL);
    _exit(0);
}
#endif

/* ---------- file times ---------- */

#ifdef _WIN32
long long Shell_FileTime(const std::string& path, long long* size)
{
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &d))
    {
        if (size)
            *size = 0;
        return 0;
    }
    if (size)
        *size = ((long long)d.nFileSizeHigh << 32) | d.nFileSizeLow;
    return ((long long)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}
#else
long long Shell_FileTime(const std::string& path, long long* size)
{
    struct stat st;
    if (stat(path.c_str(), &st) != 0)
    {
        if (size)
            *size = 0;
        return 0;
    }
    if (size)
        *size = (long long)st.st_size;
#ifdef __APPLE__
    return (long long)st.st_mtimespec.tv_sec * 1000000000LL + st.st_mtimespec.tv_nsec;
#else
    return (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec;
#endif
}
#endif

/* ---------- the main loop's watch ---------- */

static std::atomic<unsigned> sTicks{ 0 };
static std::atomic<const char*> sStage{ "starting" };
static std::thread::id sMainId;

void Shell_Watchdog_Tick()
{
    sTicks++;
}

void Shell_Stage(const char* what)
{
    if (std::this_thread::get_id() == sMainId)
        sStage = what;
}

#ifdef _WIN32
static HANDLE sMainThread = NULL;
static char sWatchPath[MAX_PATH * 2];

/* A line in nengine/.editor_watch.log, by Windows itself: no C stdio, no lock
 * and no heap that the stuck main thread could be holding. */
static void WatchWrite(const char* text)
{
    HANDLE f = CreateFileA(sWatchPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    char line[1200];
    int n = wsprintfA(line, "%02d:%02d:%02d %s\r\n", t.wHour, t.wMinute, t.wSecond, text);
    DWORD wrote;
    WriteFile(f, line, (DWORD)n, &wrote, NULL);
    CloseHandle(f);
}

/* The main thread's return addresses, up to max: read while it is stopped.
 * Nothing here may use the heap (the main thread may hold its lock). */
// return addresses from a thread's registers on, up to max (no heap)
static int WalkStack(CONTEXT ctx, DWORD64* pcs, int max)
{
    int n = 0;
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
    return n;
}

/* The main thread's return addresses, up to max: read while it is stopped.
 * Nothing here may use the heap (the main thread may hold its lock). */
static int MainStack(DWORD64* pcs, int max)
{
    if (SuspendThread(sMainThread) == (DWORD)-1)
        return 0;
    static CONTEXT ctx;
    ZeroMemory(&ctx, sizeof(ctx));
    ctx.ContextFlags = CONTEXT_FULL;
    int n = 0;
    if (GetThreadContext(sMainThread, &ctx))
        n = WalkStack(ctx, pcs, max);
    ResumeThread(sMainThread);
    return n;
}

// the exe's ImageBase as its file says (what addr2line counts from)
static DWORD64 FileImageBase(const char* exe)
{
    DWORD64 base = 0x140000000ULL;
    HANDLE f = CreateFileA(exe, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return base;
    static unsigned char h[4096];
    DWORD got = 0;
    ReadFile(f, h, sizeof(h), &got, NULL);
    CloseHandle(f);
    if (got < 0x40)
        return base;
    DWORD pe = *(DWORD*)(h + 0x3c);
    if (pe + 24 + 32 > got || h[pe] != 'P' || h[pe + 1] != 'E' || h[pe + 2] || h[pe + 3])
        return base;
    unsigned char* opt = h + pe + 24;
    if (*(WORD*)opt == 0x20b) // PE32+
        base = *(DWORD64*)(opt + 24);
    return base;
}

// each address with its module, then addr2line's names for the editor's own
static void WriteStack(const DWORD64* pcs, int n)
{
    char line[1200];
    static char exe[MAX_PATH];
    GetModuleFileNameA(NULL, exe, MAX_PATH);
    HMODULE self = GetModuleHandleA(NULL);
    DWORD64 fileBase = FileImageBase(exe);
    static char ours[48 * 24];
    ours[0] = '\0';
    for (int i = 0; i < n; i++)
    {
        HMODULE mod = NULL;
        static char name[MAX_PATH];
        lstrcpyA(name, "?");
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)pcs[i], &mod);
        if (mod)
            GetModuleFileNameA(mod, name, MAX_PATH);
        const char* shortName = name;
        for (const char* c = name; *c; c++)
            if (*c == '\\' || *c == '/')
                shortName = c + 1;
        DWORD64 off = pcs[i] - (DWORD64)(uintptr_t)mod;
        wsprintfA(line, "  #%d %s+0x%I64x", i, shortName, off);
        WatchWrite(line);
        if (mod == self && lstrlenA(ours) < (int)sizeof(ours) - 24)
            wsprintfA(ours + lstrlenA(ours), " 0x%I64x", off + fileBase);
    }
    if (!ours[0])
        return;
    // the names, by addr2line (MSYS2's binutils), straight into the watch log
    static char cmd[MAX_PATH * 4 + sizeof(ours) + 64];
    wsprintfA(cmd, "sh -c \"addr2line -f -C -p -e '%s'%s >> '%s' 2>&1\"", exe, ours, sWatchPath);
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    if (CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
    {
        WaitForSingleObject(pi.hProcess, 20000);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    else
        WatchWrite("  (could not start addr2line)");
}

static void ReportStuck(int seconds)
{
    char line[1200];
    wsprintfA(line, "STUCK: no frame for %d s. The main thread's last step: %s", seconds, (const char*)sStage);
    WatchWrite(line);
    static DWORD64 pcs[48];
    int n = MainStack(pcs, 48);
    WriteStack(pcs, n);
}

// a crash anywhere: what and where, before Windows ends the editor
static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* ep)
{
    static LONG once = 0;
    if (InterlockedExchange(&once, 1))
        return EXCEPTION_CONTINUE_SEARCH;
    char line[600];
    wsprintfA(line, "CRASH: exception 0x%08lx at 0x%I64x (thread %lu%s). The main thread's last step: %s",
              (unsigned long)ep->ExceptionRecord->ExceptionCode, (DWORD64)(uintptr_t)ep->ExceptionRecord->ExceptionAddress,
              (unsigned long)GetCurrentThreadId(), std::this_thread::get_id() == sMainId ? ", the main one" : "",
              (const char*)sStage);
    WatchWrite(line);
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && ep->ExceptionRecord->NumberParameters >= 2)
    {
        wsprintfA(line, "  (it %s address 0x%I64x)",
                  ep->ExceptionRecord->ExceptionInformation[0] == 1 ? "wrote to" : "read from",
                  (DWORD64)ep->ExceptionRecord->ExceptionInformation[1]);
        WatchWrite(line);
    }
    static DWORD64 pcs[48];
    int n = WalkStack(*ep->ContextRecord, pcs, 48);
    WriteStack(pcs, n);
    return EXCEPTION_CONTINUE_SEARCH;
}

// abort() (a failed assert, std::terminate): no exception, so here
static void AbortHandler(int)
{
    char line[600];
    wsprintfA(line, "CRASH: abort() (thread %lu). The main thread's last step: %s", (unsigned long)GetCurrentThreadId(),
              (const char*)sStage);
    WatchWrite(line);
    static CONTEXT ctx;
    RtlCaptureContext(&ctx);
    static DWORD64 pcs[48];
    int n = WalkStack(ctx, pcs, 48);
    WriteStack(pcs, n);
}

void Shell_Watchdog_Start()
{
    sMainId = std::this_thread::get_id();
    std::string path = std::string(NENGINE_TOP_DIR) + "/.editor_watch.log";
    lstrcpynA(sWatchPath, path.c_str(), sizeof(sWatchPath));
    // one run in it; the run before in .editor_watch.old.log
    std::string old = std::string(NENGINE_TOP_DIR) + "/.editor_watch.old.log";
    MoveFileExA(sWatchPath, old.c_str(), MOVEFILE_REPLACE_EXISTING);
    SetUnhandledExceptionFilter(CrashFilter);
    signal(SIGABRT, AbortHandler);
    char line[300];
    wsprintfA(line, "watch on the main loop started (editor built %s %s)", __DATE__, __TIME__);
    WatchWrite(line);
    Shell_Note(line);
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &sMainThread,
                    THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
    std::thread([]() {
        unsigned last = sTicks;
        int still = 0; // half seconds without a frame
        for (;;)
        {
            Sleep(500);
            unsigned now = sTicks;
            if (now != last)
            {
                if (still >= 6)
                {
                    char l[200];
                    wsprintfA(l, "the editor draws again (it stood %d s)", still / 2);
                    WatchWrite(l);
                }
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
    sMainId = std::this_thread::get_id();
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
                Shell_Note(std::string("STUCK: no frame for 3 s. The main thread's last step: ") + (const char*)sStage);
        }
    }).detach();
}
#endif
