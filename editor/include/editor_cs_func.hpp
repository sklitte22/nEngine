#pragma once

/* The Cutscenes tab's "Run Function" command: which of the game's cutscene
 * functions (tables/cs_func_table.h, see cs_func.h) it calls, when, with what
 * Arg; "Open Code" and "New Function..." (adds the table line and a stub in
 * cutscenes/global.c or cutscenes/<scene>.c; the auto reload builds it in). */

typedef struct Inspector Inspector;
typedef struct CutsceneCommands CutsceneCommands;

void CsFuncEditor_DrawCommand(Inspector* inspector, CutsceneCommands* cmd);

/* Shared with the camera modes (camera_editor.cpp): open a game file in VS Code
 * at a line, read one, add text to the end of one (folders made as needed). */
#include <string>
void EditorCode_Open(const std::string& path, int line);
std::string EditorCode_Read(const std::string& path);
bool EditorCode_Append(const std::string& path, const std::string& text, std::string* error);
bool EditorCode_IsCKeyword(const std::string& s);
