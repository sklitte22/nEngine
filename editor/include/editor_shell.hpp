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

/* A line of its own in nengine/.editor_shell.log (what the editor saw or did). */
void Shell_Note(const std::string& text);
