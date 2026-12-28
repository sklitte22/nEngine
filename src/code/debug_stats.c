/* The stats overlay and the debug buttons: see debug_stats.h. */
#include "debug_stats.h"
#include "play.h"
#include "gfx.h"
#include "input_keys.h"
#include "music.h"
#include "save.h"
#include "audio.h"

#include <stdbool.h>
#include <string.h>

#if defined(__WII__)
#include <gccore.h>
#include <malloc.h>
#include <ogc/lwp_watchdog.h>
#elif defined(__3DS__)
#include <3ds.h>
#include <citro3d.h>
#include <malloc.h>
#elif defined(__PC__) && defined(__APPLE__)
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <sys/time.h>
#elif defined(__PC__) && defined(_WIN32)
#include "pc_windows.h"
#include <sys/time.h>
#elif defined(__PC__)
#include <malloc.h>
#include <sys/time.h>
#include <stdio.h>
#endif

u32 gDebugDrawCalls = 0;
u32 gDebugTris = 0;
u32 gDebugGpuUs = 0;
#ifdef NE_DEBUG
u8 gDebugOverlay = DEBUG_OVERLAY_FPS;
#else
u8 gDebugOverlay = DEBUG_OVERLAY_OFF; // release: no overlay
#endif

/* ---------------------------------------------------------------- clock and memory */

u64 DebugStats_TimeUs(void)
{
#if defined(__WII__)
    return ticks_to_microsecs(gettime());
#elif defined(__3DS__)
    return svcGetSystemTick() / (u64)(SYSCLOCK_ARM11 / 1000000);
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (u64)tv.tv_sec * 1000000u + (u64)tv.tv_usec;
#endif
}

void DebugStats_GetMemory(DebugMemory* mem)
{
    memset(mem, 0, sizeof(*mem));
#if defined(__WII__)
    struct mallinfo mi = mallinfo();
    mem->heapUsed = (u32)mi.uordblks;
    mem->mem1Free = SYS_GetArena1Size();
    mem->mem2Free = SYS_GetArena2Size();
    mem->free = mem->mem1Free + mem->mem2Free + (u32)mi.fordblks;
    mem->total = (24 + 64) * 1024 * 1024; // MEM1 + MEM2
#elif defined(__3DS__)
    // libctru takes the whole app memory for the heap (and the linear heap) at
    // the start, so the system always says it is full: what counts is the heap
    struct mallinfo mi = mallinfo();
    mem->heapUsed = (u32)mi.uordblks;
    mem->total = envGetHeapSize();
    mem->free = mem->total > mem->heapUsed ? mem->total - mem->heapUsed : 0;
    mem->linearFree = (u32)linearSpaceFree();
    mem->linearTotal = envGetLinearHeapSize();
    mem->vramFree = (u32)vramSpaceFree();
#elif defined(__PC__) && defined(__APPLE__)
    malloc_statistics_t st;
    malloc_zone_statistics(NULL, &st);
    mem->heapUsed = (u32)st.size_in_use;
    mach_task_basic_info_data_t info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) == KERN_SUCCESS)
        mem->resident = (u32)info.resident_size;
#elif defined(__PC__) && defined(_WIN32)
    mem->heapUsed = PcWin_HeapUsed();
    mem->resident = PcWin_Resident();
#elif defined(__PC__)
    struct mallinfo mi = mallinfo();
    mem->heapUsed = (u32)mi.uordblks;
    FILE* f = fopen("/proc/self/statm", "r");
    if (f)
    {
        unsigned long size, res;
        if (fscanf(f, "%lu %lu", &size, &res) == 2)
            mem->resident = (u32)(res * 4096u);
        fclose(f);
    }
#endif
}

#ifdef NE_DEBUG

/* ---------------------------------------------------------------- timing */

#define FRAME_BUDGET_US (1000000.0f / (f32)Game_TargetFps()) // the frame at the cap (config/game.h)
#define SHOW_EVERY_US 500000u  // the numbers change twice a second, so they can be read

static u64 sUpdateStart, sDrawStart, sLastFrame;
static u32 sUpdateUs, sDrawUs; // this frame

// summed over the half second, then shown
static u64 sSumUpdate, sSumDraw, sSumGpu, sSumFrame, sWindowStart;
static u32 sFrames, sMaxWorkUs;
static u32 sDrawCalls, sTris;

typedef struct Shown
{
    f32 fps, frameMs, updMs, drawMs, gpuMs, cpu, cpuMax;
    u32 drawCalls, tris;
} Shown;
static Shown sShown;

void DebugStats_UpdateBegin(void)
{
    u64 now = DebugStats_TimeUs();
    if (sLastFrame != 0)
        sSumFrame += now - sLastFrame;
    sLastFrame = now;
    sUpdateStart = now;
}

void DebugStats_UpdateEnd(void)
{
    sUpdateUs = (u32)(DebugStats_TimeUs() - sUpdateStart);
}

void DebugStats_DrawBegin(void)
{
    gDebugDrawCalls = 0;
    gDebugTris = 0;
    sDrawStart = DebugStats_TimeUs();
}

void DebugStats_DrawEnd(void)
{
    u64 now = DebugStats_TimeUs();
    sDrawUs = (u32)(now - sDrawStart);
#ifdef __3DS__
    gDebugGpuUs = (u32)(C3D_GetDrawingTime() * 1000.0f); // the last frame's GPU time
#endif

    u32 work = sUpdateUs + sDrawUs;
    sSumUpdate += sUpdateUs;
    sSumDraw += sDrawUs;
    sSumGpu += gDebugGpuUs;
    if (work > sMaxWorkUs)
        sMaxWorkUs = work;
    sDrawCalls = gDebugDrawCalls;
    sTris = gDebugTris;
    sFrames++;

    if (sWindowStart == 0)
        sWindowStart = now;
    if (now - sWindowStart >= SHOW_EVERY_US && sFrames > 0)
    {
        f32 n = (f32)sFrames;
        sShown.frameMs = sSumFrame / n / 1000.0f;
        sShown.fps = sShown.frameMs > 0.0f ? 1000.0f / sShown.frameMs : 0.0f;
        sShown.updMs = sSumUpdate / n / 1000.0f;
        sShown.drawMs = sSumDraw / n / 1000.0f;
        sShown.gpuMs = sSumGpu / n / 1000.0f;
        sShown.cpu = (sSumUpdate + sSumDraw) / n * 100.0f / FRAME_BUDGET_US;
        sShown.cpuMax = sMaxWorkUs * 100.0f / FRAME_BUDGET_US;
        sShown.drawCalls = sDrawCalls;
        sShown.tris = sTris;
        sSumUpdate = sSumDraw = sSumGpu = sSumFrame = 0;
        sFrames = 0;
        sMaxWorkUs = 0;
        sWindowStart = now;
    }
}

/* ---------------------------------------------------------------- debug buttons */

#ifdef __PC__
extern bool IsKeyPressed(int key); // raylib
extern bool IsKeyDown(int key);
#include "pc_gamepad.h"
extern u8 gInputBlocked;           // controller.c: the F1 tools have the keyboard
#endif

typedef enum DebugAction
{
    DEBUG_ACT_NONE,
    DEBUG_ACT_OVERLAY,
    DEBUG_ACT_TEXT,
    DEBUG_ACT_RELOAD,
    DEBUG_ACT_MUSIC,
    DEBUG_ACT_SAVE,
} DebugAction;

static DebugAction ReadDebugButtons(void)
{
#if defined(__WII__)
    u32 held = PAD_ButtonsHeld(0), down = PAD_ButtonsDown(0);
    if ((held & (PAD_TRIGGER_L | PAD_TRIGGER_R)) != (PAD_TRIGGER_L | PAD_TRIGGER_R))
        return DEBUG_ACT_NONE;
    if (down & PAD_BUTTON_START)
        return DEBUG_ACT_OVERLAY;
    if (down & PAD_BUTTON_DOWN)
        return DEBUG_ACT_TEXT;
    if (down & PAD_BUTTON_UP)
        return DEBUG_ACT_RELOAD;
    if (down & PAD_BUTTON_RIGHT)
        return DEBUG_ACT_MUSIC;
    if (down & PAD_BUTTON_LEFT)
        return DEBUG_ACT_SAVE;
#elif defined(__3DS__)
    u32 held = hidKeysHeld(), down = hidKeysDown();
    if ((held & (KEY_L | KEY_R)) != (KEY_L | KEY_R))
        return DEBUG_ACT_NONE;
    if (down & KEY_START)
        return DEBUG_ACT_OVERLAY;
    if (down & KEY_DDOWN)
        return DEBUG_ACT_TEXT;
    if (down & KEY_DUP)
        return DEBUG_ACT_RELOAD;
    if (down & KEY_DRIGHT)
        return DEBUG_ACT_MUSIC;
    if (down & KEY_DLEFT)
        return DEBUG_ACT_SAVE;
#elif defined(__PC__)
    if (gInputBlocked)
        return DEBUG_ACT_NONE;
    if (IsKeyPressed(NE_KEY_F4))
        return DEBUG_ACT_OVERLAY;
    if (IsKeyPressed(NE_KEY_F5))
        return DEBUG_ACT_TEXT;
    if (IsKeyPressed(NE_KEY_F6))
        return DEBUG_ACT_RELOAD;
    if (IsKeyPressed(NE_KEY_F7))
        return DEBUG_ACT_MUSIC;
    if (IsKeyPressed(NE_KEY_F8))
        return DEBUG_ACT_SAVE;
    // a gamepad: L+R held, then START or the D-pad, as on Wii and 3DS
    // (raylib's numbers: 9/11 the shoulders, 15 START, 1-4 the D-pad up/right/down/left)
    if (NE_Pad_Available() && NE_Pad_Down(9) && NE_Pad_Down(11))
    {
        if (NE_Pad_Pressed(15))
            return DEBUG_ACT_OVERLAY;
        if (NE_Pad_Pressed(3))
            return DEBUG_ACT_TEXT;
        if (NE_Pad_Pressed(1))
            return DEBUG_ACT_RELOAD;
        if (NE_Pad_Pressed(2))
            return DEBUG_ACT_MUSIC;
        if (NE_Pad_Pressed(4))
            return DEBUG_ACT_SAVE;
    }
#endif
    return DEBUG_ACT_NONE;
}

/* ---------------------------------------------------------------- the music player */

// what the music player reads: pressed now, or held long enough to repeat
enum
{
    NAV_UP = 1 << 0,
    NAV_DOWN = 1 << 1,
    NAV_LEFT = 1 << 2,
    NAV_RIGHT = 1 << 3,
    NAV_A = 1 << 4,
    NAV_B = 1 << 5,
};

static u32 ReadNav(void)
{
    u32 down = 0, held = 0;
#if defined(__WII__)
    u32 d = PAD_ButtonsDown(0), h = PAD_ButtonsHeld(0);
    down |= (d & PAD_BUTTON_UP) ? NAV_UP : 0;
    down |= (d & PAD_BUTTON_DOWN) ? NAV_DOWN : 0;
    down |= (d & PAD_BUTTON_LEFT) ? NAV_LEFT : 0;
    down |= (d & PAD_BUTTON_RIGHT) ? NAV_RIGHT : 0;
    down |= (d & PAD_BUTTON_A) ? NAV_A : 0;
    down |= (d & PAD_BUTTON_B) ? NAV_B : 0;
    held |= (h & PAD_BUTTON_UP) ? NAV_UP : 0;
    held |= (h & PAD_BUTTON_DOWN) ? NAV_DOWN : 0;
#elif defined(__3DS__)
    u32 d = hidKeysDown(), h = hidKeysHeld();
    down |= (d & KEY_UP) ? NAV_UP : 0; // KEY_UP: the D-pad or the circle pad
    down |= (d & KEY_DOWN) ? NAV_DOWN : 0;
    down |= (d & KEY_LEFT) ? NAV_LEFT : 0;
    down |= (d & KEY_RIGHT) ? NAV_RIGHT : 0;
    down |= (d & KEY_A) ? NAV_A : 0;
    down |= (d & KEY_B) ? NAV_B : 0;
    held |= (h & KEY_UP) ? NAV_UP : 0;
    held |= (h & KEY_DOWN) ? NAV_DOWN : 0;
#elif defined(__PC__)
    down |= IsKeyPressed(NE_KEY_UP) ? NAV_UP : 0;
    down |= IsKeyPressed(NE_KEY_DOWN) ? NAV_DOWN : 0;
    down |= IsKeyPressed(NE_KEY_LEFT) ? NAV_LEFT : 0;
    down |= IsKeyPressed(NE_KEY_RIGHT) ? NAV_RIGHT : 0;
    down |= IsKeyPressed(NE_KEY_ENTER) ? NAV_A : 0;
    down |= IsKeyPressed(NE_KEY_BACKSPACE) ? NAV_B : 0;
    held |= IsKeyDown(NE_KEY_UP) ? NAV_UP : 0;
    held |= IsKeyDown(NE_KEY_DOWN) ? NAV_DOWN : 0;
#endif
    // held up/down: again after 20 frames, then every 4th
    static int sHeldFrames = 0;
    if (held & (NAV_UP | NAV_DOWN))
    {
        sHeldFrames++;
        if (sHeldFrames > 20 && (sHeldFrames % 4) == 0)
            down |= held & (NAV_UP | NAV_DOWN);
    }
    else
    {
        sHeldFrames = 0;
    }
    return down;
}

static bool sMusicOpen = false;
static int sMusicSel = 0;
static int sMusicPlaying = -1; // the table row started here
static u64 sMusicStartUs = 0;

#define MUSIC_ROWS 12 // rows of the list on screen

static void MusicPlayer_Update(PlayState* play)
{
    // the game gets no input while it is open
    memset(&play->input.cur, 0, sizeof(play->input.cur));
    memset(&play->input.press, 0, sizeof(play->input.press));
    play->input.actCur = 0;
    play->input.actPrev = 0;

    int count = Music_Count();
    if (count <= 0)
        return;
    u32 nav = ReadNav();
    if (nav & NAV_UP)
        sMusicSel = (sMusicSel + count - 1) % count;
    if (nav & NAV_DOWN)
        sMusicSel = (sMusicSel + 1) % count;
    if (nav & NAV_LEFT)
        sMusicSel = sMusicSel - MUSIC_ROWS < 0 ? 0 : sMusicSel - MUSIC_ROWS;
    if (nav & NAV_RIGHT)
        sMusicSel = sMusicSel + MUSIC_ROWS >= count ? count - 1 : sMusicSel + MUSIC_ROWS;
    if (nav & NAV_A)
    {
        Music_Restart(Music_File(sMusicSel));
        sMusicPlaying = sMusicSel;
        sMusicStartUs = DebugStats_TimeUs();
    }
    if (nav & NAV_B)
    {
        Music_Stop(0);
        sMusicPlaying = -1;
    }
}

static void MusicPlayer_Draw(void)
{
    int count = Music_Count();
    bool playing = Music_IsPlaying();
    Debug_TextAlways(1, 17, 255, 220, 120, "MUSIC  %d/%d", count ? sMusicSel + 1 : 0, count);
    if (count == 0)
    {
        Debug_TextAlways(1, 19, 255, 255, 255, "tables/music_table.h is empty");
        Debug_TextAlways(1, 21, 200, 200, 200, "(editor: Tools > Music)");
        return;
    }
    int first = sMusicSel - MUSIC_ROWS / 2;
    if (first > count - MUSIC_ROWS)
        first = count - MUSIC_ROWS;
    if (first < 0)
        first = 0;
    for (int r = 0; r < MUSIC_ROWS && first + r < count; r++)
    {
        int i = first + r;
        bool sel = i == sMusicSel;
        bool on = playing && i == sMusicPlaying;
        const char* title = Music_Title(i);
        Debug_TextAlways(1, 19 + r * 2, sel ? 255 : 200, sel ? 255 : 200, on ? 120 : (sel ? 255 : 200), "%s%s %.28s",
                         sel ? ">" : " ", on ? "*" : " ", title && title[0] ? title : Music_File(i));
    }
    int shown = count < MUSIC_ROWS ? count : MUSIC_ROWS;
    int line = 19 + shown * 2 + 1; // under the list
    if (playing && sMusicPlaying >= 0)
    {
        u32 s = (u32)((DebugStats_TimeUs() - sMusicStartUs) / 1000000u);
        Debug_TextAlways(1, line, 120, 255, 120, "* %.24s %u:%02u", Music_File(sMusicPlaying), s / 60, s % 60);
    }
    else
    {
        const char* cur = Music_Current();
        Debug_TextAlways(1, line, 200, 200, 200, cur ? "* %.30s" : "no music", cur);
    }
#ifdef __PC__
    Debug_TextAlways(1, line + 2, 200, 200, 200, "Enter play  Bksp stop  F7 close");
#else
    Debug_TextAlways(1, line + 2, 200, 200, 200, "A play  B stop  L+R+> close");
#endif
}

/* ---------------------------------------------------------------- the save test */

// A number saved to savetest.nsav with the slots' own code (save.h): change it,
// save, turn the console off and on, open this again and see what was read.
static bool sSaveOpen = false;
static u32 sSaveValue = 0;
static int sSaveFile = 0;     // what the file held when read: 1 read, 0 none, -1 broken
static u32 sSaveFileValue = 0;
static int sSaveResult = 0;   // the last A: 1 saved and read back the same, -1 failed

static void SaveTest_ReadFile(void)
{
    sSaveFile = Save_TestRead(&sSaveFileValue);
}

static void SaveTest_Update(PlayState* play)
{
    // the game gets no input while it is open
    memset(&play->input.cur, 0, sizeof(play->input.cur));
    memset(&play->input.press, 0, sizeof(play->input.press));
    play->input.actCur = 0;
    play->input.actPrev = 0;

    u32 nav = ReadNav();
    if (nav & NAV_LEFT)
        sSaveValue = sSaveValue > 0 ? sSaveValue - 1 : 999;
    if (nav & NAV_RIGHT)
        sSaveValue = sSaveValue < 999 ? sSaveValue + 1 : 0;
    if (nav & NAV_UP)
        sSaveValue = sSaveValue + 10 <= 999 ? sSaveValue + 10 : 999;
    if (nav & NAV_DOWN)
        sSaveValue = sSaveValue >= 10 ? sSaveValue - 10 : 0;
    if (nav & NAV_A)
    {
        bool ok = Save_TestWrite(sSaveValue);
        SaveTest_ReadFile(); // read back what is on the card now
        sSaveResult = (ok && sSaveFile == 1 && sSaveFileValue == sSaveValue) ? 1 : -1;
    }
    if (nav & NAV_B)
        sSaveOpen = false;
}

#define SAVE_ROW 7 // under the fps line and the cpu/ram bars

static void SaveTest_Draw(void)
{
    int y = SAVE_ROW;
    Debug_TextAlways(1, y, 255, 220, 120, "SAVE TEST");
    Debug_TextAlways(1, y + 2, 255, 255, 255, "value  < %u >", sSaveValue);
    if (sSaveFile == 1)
        Debug_TextAlways(1, y + 4, 120, 255, 120, "file   %u", sSaveFileValue);
    else if (sSaveFile == 0)
        Debug_TextAlways(1, y + 4, 200, 200, 200, "file   none yet");
    else
        Debug_TextAlways(1, y + 4, 255, 80, 80, "file   BROKEN");
    if (sSaveResult == 1)
        Debug_TextAlways(1, y + 6, 120, 255, 120, "saved and read back: ok");
    else if (sSaveResult == -1)
        Debug_TextAlways(1, y + 6, 255, 80, 80, "SAVE FAILED (see log)");
    {
        // the end of the path: the folder and the file name are what tell
        const char* path = Save_TestPath();
        size_t n = strlen(path);
        Debug_TextAlways(1, y + 8, 160, 160, 160, "%s%s", n > 38 ? ".." : "", n > 38 ? path + n - 36 : path);
    }
#ifdef __PC__
    Debug_TextAlways(1, y + 10, 200, 200, 200, "<> +1 up/dn +10 Enter save F8 close");
#else
    Debug_TextAlways(1, y + 10, 200, 200, 200, "<> +1 ^v +10  A save  B close");
#endif
}

void DebugStats_Input(PlayState* play)
{
    DebugAction act = ReadDebugButtons();
    if (act == DEBUG_ACT_SAVE)
    {
        sSaveOpen = !sSaveOpen;
        sMusicOpen = false;
        if (sSaveOpen)
        {
            SaveTest_ReadFile(); // what the card holds now: after a restart, the saved value
            sSaveValue = sSaveFile == 1 ? sSaveFileValue : 0;
            sSaveResult = 0;
        }
    }
    if (sSaveOpen)
    {
        SaveTest_Update(play);
        return;
    }
    if (act == DEBUG_ACT_MUSIC)
    {
        sMusicOpen = !sMusicOpen;
        if (sMusicOpen)
        {
            int at = Music_Find(Music_Current()); // start on what plays now
            sMusicSel = at >= 0 ? at : 0;
        }
    }
    if (sMusicOpen)
    {
        MusicPlayer_Update(play);
        return;
    }
    if (act == DEBUG_ACT_NONE)
        return;

    // the button that did it is not pressed for the game
    play->input.press.button = 0;
    play->input.actPrev = play->input.actCur;

    switch (act)
    {
        case DEBUG_ACT_OVERLAY:
            gDebugOverlay = (u8)((gDebugOverlay + 1) % (DEBUG_OVERLAY_FULL + 1));
            break;
        case DEBUG_ACT_TEXT:
            gDebugTextOn = !gDebugTextOn;
            break;
        case DEBUG_ACT_RELOAD:
            Play_SetTransition(play, play->sceneId, SPAWN_NONE, TRANS_FADE_BLACK);
            break;
        default:
            break;
    }
}

/* ---------------------------------------------------------------- the overlay */

// a text row is 10 units and the letters 16: two rows a line
#define ROW(line) (1 + (line) * 2)

static void CpuColor(f32 cpu, f32* r, f32* g, f32* b)
{
    if (cpu >= 100.0f)
        *r = 255, *g = 80, *b = 80;
    else if (cpu >= 80.0f)
        *r = 255, *g = 220, *b = 60;
    else
        *r = 140, *g = 255, *b = 140;
}

static f32 MB(u32 bytes)
{
    return bytes / 1048576.0f;
}

/* A bar of `cells` letters: '#' up to `value`, '+' on to `peak`, '-' for what is
 * left (both 0..1 of the whole). */
static void Bar(char* out, int cells, f32 value, f32 peak)
{
    int full = (int)(value * cells + 0.5f);
    int top = (int)(peak * cells + 0.5f);
    for (int i = 0; i < cells; i++)
        out[i] = i < full ? '#' : (i < top ? '+' : '-');
    out[cells] = '\0';
}

static f32 Clamp01(f32 v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

#define BAR_CELLS 20 // a line has room for 40 letters

void DebugStats_Draw(PlayState* play)
{
    if (sMusicOpen)
        MusicPlayer_Draw();
    if (sSaveOpen)
        SaveTest_Draw();
    if (gDebugOverlay == DEBUG_OVERLAY_OFF)
        return;

    const Shown* s = &sShown;
    char bar[BAR_CELLS + 1];
    f32 r, g, b;
    CpuColor(s->cpuMax > s->cpu ? s->cpuMax : s->cpu, &r, &g, &b);
    Debug_TextAlways(1, ROW(0), r, g, b, "%.0ffps %.1fms", s->fps, s->frameMs);
    if (gDebugOverlay == DEBUG_OVERLAY_FPS)
        return;
    // the frame's time: '#' the average, '+' the slowest frame of the half second
    Bar(bar, BAR_CELLS, Clamp01(s->cpu / 100.0f), Clamp01(s->cpuMax / 100.0f));
    Debug_TextAlways(1, ROW(1), r, g, b, "cpu %s %.0f%%", bar, s->cpuMax > s->cpu ? s->cpuMax : s->cpu);

    DebugMemory mem;
    DebugStats_GetMemory(&mem);
#if defined(__PC__)
    Debug_TextAlways(1, ROW(2), 160, 220, 255, "ram %.1fM heap %.1fM", MB(mem.resident), MB(mem.heapUsed));
#else
    // in use of the game's memory; yellow from 80%, red from 95% (or under 1M left)
    u32 used = mem.total > mem.free ? mem.total - mem.free : 0;
    f32 frac = mem.total ? (f32)used / (f32)mem.total : 0.0f;
    bool red = frac >= 0.95f || mem.free < 1024 * 1024;
    bool yellow = frac >= 0.8f;
    Bar(bar, BAR_CELLS, Clamp01(frac), 0.0f);
    Debug_TextAlways(1, ROW(2), red ? 255 : (yellow ? 255 : 160), red ? 80 : (yellow ? 220 : 220), red ? 80 : (yellow ? 60 : 255),
                     "ram %s %.1fM", bar, MB(mem.free));
#endif

    if (gDebugOverlay != DEBUG_OVERLAY_FULL || sSaveOpen) // the save test sits where the rest goes
        return;

#if defined(__PC__)
    Debug_TextAlways(1, ROW(3), 255, 255, 255, "upd %.1f draw %.1f", s->updMs, s->drawMs);
#else
    Debug_TextAlways(1, ROW(3), 255, 255, 255, "upd %.1f draw %.1f gpu %.1f", s->updMs, s->drawMs, s->gpuMs);
#endif
    Debug_TextAlways(1, ROW(4), 255, 255, 255, "act %d dc %u tri %.1fk", play->actorList.count, s->drawCalls, s->tris / 1000.0f);
#if defined(__WII__)
    Debug_TextAlways(1, ROW(5), 160, 220, 255, "mem1 %.1fM mem2 %.1fM free", MB(mem.mem1Free), MB(mem.mem2Free));
#elif defined(__3DS__)
    // the linear heap (vertex buffers, textures the GPU reads) and VRAM (6M)
    Bar(bar, BAR_CELLS, mem.linearTotal ? Clamp01(1.0f - (f32)mem.linearFree / mem.linearTotal) : 0.0f, 0.0f);
    Debug_TextAlways(1, ROW(5), 160, 220, 255, "lin %s %.1fM", bar, MB(mem.linearFree));
    Bar(bar, BAR_CELLS, Clamp01(1.0f - mem.vramFree / (6.0f * 1048576.0f)), 0.0f);
    Debug_TextAlways(1, ROW(6), 160, 220, 255, "vrm %s %.1fM", bar, MB(mem.vramFree));
#endif
    Debug_TextAlways(1, ROW(7), 200, 200, 200, "scene %d  changes %d", play->sceneId, play->transition.count);
}

#else /* release: nothing */

void DebugStats_UpdateBegin(void) {}
void DebugStats_UpdateEnd(void) {}
void DebugStats_DrawBegin(void) {}
void DebugStats_DrawEnd(void) {}
void DebugStats_Input(PlayState* play) { (void)play; }
void DebugStats_Draw(PlayState* play) { (void)play; }

#endif
