#pragma once

/* The Cutscenes tab's "Run Function" command: which of the game's cutscene
 * functions (tables/cs_func_table.h, see cs_func.h) it calls, when, with what
 * Arg; "Open Code" and "New Function..." (adds the table line and a stub in
 * cutscenes/global.c or cutscenes/<scene>.c; the auto reload builds it in). */

typedef struct Inspector Inspector;
typedef struct CutsceneCommands CutsceneCommands;

void CsFuncEditor_DrawCommand(Inspector* inspector, CutsceneCommands* cmd);
