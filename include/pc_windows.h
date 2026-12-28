#pragma once
/* Windows-only helpers for the PC build (src/code/pc_windows.c). They live in a
 * file of their own because <windows.h> and raylib.h both name Rectangle,
 * CloseWindow, ShowCursor, ...: no file may include both. */
#include "types.h"

#if defined(__PC__) && defined(_WIN32)
#ifdef __cplusplus
extern "C" {
#endif

u32 PcWin_HeapUsed(void);      // the process's own memory in use (private bytes)
u32 PcWin_Resident(void);      // its memory in RAM (working set)
void PcWin_ClearColorOnly(void); // glClear(GL_COLOR_BUFFER_BIT): the depth stays
void PcWin_GetViewport(int out[4]); // glGetIntegerv(GL_VIEWPORT)

#ifdef __cplusplus
}
#endif
#endif
