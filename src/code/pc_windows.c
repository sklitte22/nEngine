/* Windows-only helpers for the PC build: see pc_windows.h. */
#if defined(__PC__) && defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <GL/gl.h>
#include "pc_windows.h"

static PROCESS_MEMORY_COUNTERS_EX Counters(void)
{
    PROCESS_MEMORY_COUNTERS_EX pmc;
    ZeroMemory(&pmc, sizeof(pmc));
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pmc, sizeof(pmc));
    return pmc;
}

u32 PcWin_HeapUsed(void)
{
    return (u32)Counters().PrivateUsage;
}

u32 PcWin_Resident(void)
{
    return (u32)Counters().WorkingSetSize;
}

void PcWin_ClearColorOnly(void)
{
    glClear(GL_COLOR_BUFFER_BIT);
}

void PcWin_GetViewport(int out[4])
{
    glGetIntegerv(GL_VIEWPORT, out);
}
#endif
