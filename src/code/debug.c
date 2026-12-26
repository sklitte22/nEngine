#include "hud.h"
#include "debug.h"
#include "gfx.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// the text of this frame (debug.h): only this file draws it
static DebugTextEntry debugTextBuffer[MAX_DEBUG_TEXT];
static int debugTextCount = 0;


void Debug_Log(const char* format, ...)
{
    char buffer[512];

    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    // add a \n if it has none
    int len = strlen(buffer);
    if (len > 0 && buffer[len - 1] != '\n')
    {
        if (len < (int)sizeof(buffer) - 2)
        {
            buffer[len] = '\n';
            buffer[len + 1] = '\0';
        }
    }

#ifdef __WII__
    SYS_Report("%s", buffer);
#endif
#ifdef __3DS__
    printf("%s", buffer);
#endif

#ifdef __PC__
    TraceLog(LOG_INFO, "%s", buffer);
#endif
}


/* Debug_Text(x, y): x/y are cells of 10 units on the 640x480 HUD canvas, and a
 * character is 16 units, the same share of the screen on every platform. */
#define DEBUG_TEXT_CELL 10.0f
#define DEBUG_TEXT_CHAR_SCALE 2.0f // the debug font is 8x8: 2.0 = 16 units
#ifdef __WII__
// A TV cuts off the edges of the Wii's picture (overscan): the debug text starts
// inside the part every TV shows.
#define DEBUG_TEXT_SAFE_X 32.0f
#define DEBUG_TEXT_SAFE_Y 24.0f
#else
#define DEBUG_TEXT_SAFE_X 0.0f
#define DEBUG_TEXT_SAFE_Y 0.0f
#endif

static void Debug_TextImpl(float x, float y, float r, float g, float b, const char* text)
{
    float px = Hud_ToScreenX(x * DEBUG_TEXT_CELL + DEBUG_TEXT_SAFE_X);
    float py = Hud_ToScreenY(y * DEBUG_TEXT_CELL + DEBUG_TEXT_SAFE_Y);
    float scale = DEBUG_TEXT_CHAR_SCALE * Hud_SizeScale();
    float shadow = scale * 0.5f; // one font pixel / 2

    DrawString(text, px + shadow, py + shadow, scale, 0, 0, 0, 150);
    DrawString(text, px, py, scale, r, g, b, 255);
}

void Debug_TextRender(void)
{

    for (int i = 0; i < debugTextCount; i++)
    {
        DebugTextEntry* entry = &debugTextBuffer[i];
        Debug_TextImpl(
            entry->x,
            entry->y,
            entry->r,
            entry->g,
            entry->b,
            entry->text);
    }
    debugTextCount = 0;
}

bool gDebugTextOn = true; // the debug buttons toggle it (debug_stats.h)

static DebugTextEntry* Debug_TextAdd(float x, float y, float r, float g, float b)
{
    if (debugTextCount >= MAX_DEBUG_TEXT)
    {
        return NULL;
    }
    DebugTextEntry* entry = &debugTextBuffer[debugTextCount++];
    entry->x = x;
    entry->y = y;
    entry->r = r;
    entry->g = g;
    entry->b = b;
    return entry;
}

void Debug_TextAlways(float x, float y, float r, float g, float b, const char* format, ...)
{
#ifndef NE_DEBUG
    return; // release build: no debug text
#endif
    DebugTextEntry* entry = Debug_TextAdd(x, y, r, g, b);
    if (entry == NULL)
    {
        return;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(entry->text, sizeof(entry->text), format, args);
    va_end(args);
}

void Debug_Text(float x, float y, float r, float g, float b, const char* format, ...)
{
#ifndef NE_DEBUG
    return; // release build: no debug text
#endif
    if (!gDebugTextOn || debugTextCount >= MAX_DEBUG_TEXT)
    {
        return; // off: not even formatted, so it costs nothing
    }

    DebugTextEntry* entry = &debugTextBuffer[debugTextCount++];
    entry->x = x;
    entry->y = y;
    entry->r = r;
    entry->g = g;
    entry->b = b;
    va_list args;
    va_start(args, format);
    vsnprintf(
        entry->text,
        sizeof(entry->text),
        format,
        args);
    va_end(args);
}
/* ---- Debug_Error -----------------------------------------------------------
 * A broken or missing asset, or code asking for something that is not there.
 * Each different message is logged once (not every frame), and in debug builds
 * the last few stay on screen in red for a while: on 3DS and Wii nobody sees
 * the log. */
#define DEBUG_ERROR_SEEN 64     // different messages remembered (not logged again)
#define DEBUG_ERROR_SHOWN 4     // on screen at once
#define DEBUG_ERROR_FRAMES 600  // frames each stays on screen
#define DEBUG_ERROR_LINE 38     // characters on one line of the debug font

static u32 sErrorSeen[DEBUG_ERROR_SEEN];
static int sErrorSeenCount;
static int sErrorTotal; // every different error since the start

#ifdef NE_DEBUG
static struct
{
    char text[DEBUG_ERROR_LINE * 3 + 1];
    int frames;
} sErrorShown[DEBUG_ERROR_SHOWN];
#endif

static u32 Debug_ErrorHash(const char* s)
{
    u32 h = 2166136261u; // FNV-1a
    while (*s)
    {
        h = (h ^ (u8)*s++) * 16777619u;
    }
    return h;
}

void Debug_Error(const char* format, ...)
{
    char text[256];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);

    u32 h = Debug_ErrorHash(text);
    for (int i = 0; i < sErrorSeenCount; i++)
    {
        if (sErrorSeen[i] == h)
        {
            return; // told already
        }
    }
    if (sErrorSeenCount < DEBUG_ERROR_SEEN)
    {
        sErrorSeen[sErrorSeenCount++] = h;
    }
    else
    {
        sErrorSeen[sErrorTotal % DEBUG_ERROR_SEEN] = h; // the oldest goes
    }
    sErrorTotal++;

    Debug_Log("ERROR: %s", text);

#ifdef NE_DEBUG
    // newest first
    for (int i = DEBUG_ERROR_SHOWN - 1; i > 0; i--)
    {
        sErrorShown[i] = sErrorShown[i - 1];
    }
    snprintf(sErrorShown[0].text, sizeof(sErrorShown[0].text), "%.*s", (int)sizeof(sErrorShown[0].text) - 1, text);
    sErrorShown[0].frames = DEBUG_ERROR_FRAMES;
#endif
}

int Debug_ErrorCount(void)
{
    return sErrorTotal;
}

void Debug_ErrorsDraw(void)
{
#ifdef NE_DEBUG
    float y = 4.0f;
    for (int i = 0; i < DEBUG_ERROR_SHOWN; i++)
    {
        if (sErrorShown[i].frames <= 0)
        {
            continue;
        }
        sErrorShown[i].frames--;

        // three lines at most: the debug font is large
        const char* t = sErrorShown[i].text;
        int len = (int)strlen(t);
        for (int start = 0; start < len; start += DEBUG_ERROR_LINE)
        {
            DebugTextEntry* e = Debug_TextAdd(1, y, 255, 70, 70);
            if (e == NULL)
            {
                return;
            }
            snprintf(e->text, sizeof(e->text), "%.*s", DEBUG_ERROR_LINE, t + start);
            y += 2.5f;
        }
        y += 0.5f;
    }
#endif
}
