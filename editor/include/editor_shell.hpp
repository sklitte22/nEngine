#pragma once
/* The editor's shell commands (builds, make, tools): one place for every
 * platform. src/shell.cpp. */
#include <string>

/* A sh command, as system() runs it on macOS and Linux. On Windows it runs in
 * MSYS2's sh (not cmd.exe, which knows no 'quotes', && or /dev/null).
 * Returns the command's exit code (0: it worked). */
int Shell_Run(const std::string& cmd);

/* A file or folder in the system's own way: Finder or the default app on
 * macOS, File Explorer on Windows. reveal: show it selected in its folder. */
void Shell_Open(const std::string& path, bool reveal = false);

/* A program started on its own (not through sh), in the folder dir; nobody
 * waits for it. Windows: where execv would be used elsewhere. */
bool Shell_StartProgram(const std::string& exe, const std::string& dir);

/* When a file last changed (in no set unit: only compare), and its size in
 * *size if given; 0 if there is no such file. Windows asks Windows itself. */
long long Shell_FileTime(const std::string& path, long long* size = nullptr);

/* The editor ends at once: no clean-up, which on Windows (the GL driver's,
 * at process exit) can hang. Its files must be written before. */
void Shell_QuitNow();

/* A line of its own in nengine/.editor_shell.log (what the editor saw or did). */
void Shell_Note(const std::string& text);

/* A code file at a line: in VS Code (the window with folder root open) when
 * it is there, else in the system's app for .c files. Never waits: the
 * looking and starting run on a thread of their own. */
void Shell_OpenCode(const std::string& path, int line, const std::string& root);

/* A watch on the editor's main loop: Start once before the loop, Tick once a
 * frame. If no frame comes for 3 seconds, the log says so with the main
 * thread's last Shell_Stage; on Windows in .editor_watch.log, with its stack
 * (functions named by addr2line). */
void Shell_Watchdog_Start();
void Shell_Watchdog_Tick();
/* What the main thread does now (a string that stays): the watch names it. */
void Shell_Stage(const char* what);
