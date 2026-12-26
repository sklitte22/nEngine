#ifndef DEBUG_STATS_H
#define DEBUG_STATS_H

/* The stats overlay (debug builds only): what the frame costs and what is left.
 *
 *   60fps 14.2ms                     frame rate, frame time
 *   cpu #################+---- 97%   the frame's CPU use: '#' average, '+' slowest frame
 *   ram ########------------ 45.2M   memory in use of the game's (Wii/3DS), and what is left
 *   upd 3.1 draw 11.1 gpu 4.0        update / draw (CPU) / GPU, in ms
 *   act 23 dc 140 tri 12k            actors, draw calls, triangles
 *
 * "cpu" is how much of a 60 fps frame (16.7 ms) the game's own work took:
 * over 100% and frames are lost. Yellow from 80%, red from 100%.
 *
 * Debug buttons (debug builds only; nothing reaches the game):
 *   Wii (GC pad) / 3DS:  hold L + R, then
 *       START      overlay: off -> fps -> short (cpu/ram bars) -> full (+ memory, audio)
 *       D-pad down debug text on/off (Debug_Text from actors)
 *       D-pad up   load the scene again
 *       D-pad right the music player: every song of tables/music_table.h
 *                  (up/down choose, left/right a page, A play, B stop; the game waits)
 *       D-pad left  the save test: a number saved to savetest.nsav and read back
 *                  (left/right +-1, up/down +-10, A save, B close)
 *   PC:  F4 overlay, F5 debug text, F6 load the scene again, F7 music player,
 *        F8 save test
 *        (arrows, Enter play, Backspace stop) (F1 tools, F2 pause, F3 step) */

#include "types.h"

typedef struct PlayState PlayState;

extern u32 gDebugDrawCalls; // this frame's draw calls and triangles (Platform_SubMesh_Draw)
extern u32 gDebugTris;
extern u32 gDebugGpuUs; // the GPU's time this frame where the platform tells it (Wii: the wait for it)

#ifdef NE_DEBUG
#define NE_COUNT_DRAW(tris) (gDebugDrawCalls++, gDebugTris += (u32)(tris))
#else
#define NE_COUNT_DRAW(tris) ((void)0)
#endif

typedef enum DebugOverlay
{
    DEBUG_OVERLAY_OFF,
    DEBUG_OVERLAY_FPS, // only the fps line
    DEBUG_OVERLAY_SHORT,
    DEBUG_OVERLAY_FULL,
} DebugOverlay;

extern u8 gDebugOverlay; // DebugOverlay

typedef struct DebugMemory
{
    u32 heapUsed;   // malloc'd and in use
    u32 free;       // left for the game (0: not known)
    u32 total;      // the machine's memory for the game (0: not known)
    u32 mem1Free;   // Wii: MEM1 / MEM2 arenas left
    u32 mem2Free;
    u32 linearFree; // 3DS: linear heap (GPU buffers, textures) and VRAM left
    u32 linearTotal;
    u32 vramFree;
    u32 resident;   // PC: the process's memory in RAM
} DebugMemory;

u64 DebugStats_TimeUs(void); // a microsecond clock
void DebugStats_GetMemory(DebugMemory* mem);

/* game.c, around the update and the draw */
void DebugStats_UpdateBegin(void);
void DebugStats_UpdateEnd(void);
void DebugStats_DrawBegin(void);
void DebugStats_DrawEnd(void);

/* Play_Update: the debug buttons, right after the input is read (they are
 * taken away from the game), and the overlay at the end */
void DebugStats_Input(PlayState* play);
void DebugStats_Draw(PlayState* play);

#endif
