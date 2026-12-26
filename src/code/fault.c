#include "fault.h"
#include "gfx.h"
#include "hud.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void UI_DrawFullscreenColor(u8 r, u8 g, u8 b, u8 a); // hud.c

static bool sActive = false;
static char sTitle[64];
static char sText[768];

void Fault_Show(const char* title, const char* format, ...)
{
    if (sActive)
    {
        return; // the first one is the cause; keep it on screen
    }
    sActive = true;
    snprintf(sTitle, sizeof(sTitle), "%s", title ? title : "Error");
    va_list args;
    va_start(args, format);
    vsnprintf(sText, sizeof(sText), format, args);
    va_end(args);
    Debug_Log("FAULT: %s: %s", sTitle, sText);
}

bool Fault_Active(void)
{
    return sActive;
}

/* on the 640x480 HUD canvas: 8x8 font at 2x = 16 units a letter */
#define FAULT_CHAR 16.0f
#define FAULT_LINE 22.0f
#define FAULT_LEFT 40.0f
#define FAULT_RIGHT 600.0f

static f32 Fault_Line(const char* text, int len, f32 y, u8 r, u8 g, u8 b)
{
    char line[128];
    if (len > (int)sizeof(line) - 1)
    {
        len = sizeof(line) - 1;
    }
    memcpy(line, text, len);
    line[len] = '\0';
    DrawString(line, Hud_ToScreenX(FAULT_LEFT), Hud_ToScreenY(y), 2.0f * Hud_SizeScale(), r, g, b, 255);
    return y + FAULT_LINE;
}

void Fault_Draw(void)
{
    if (!sActive)
    {
        return;
    }
    UI_DrawFullscreenColor(0, 0, 0, 255);

    f32 y = 40.0f;
    y = Fault_Line(sTitle, (int)strlen(sTitle), y, 255, 80, 80);
    y += FAULT_LINE * 0.5f;

    // word wrap at the right edge, and break at '\n'
    int perLine = (int)((FAULT_RIGHT - FAULT_LEFT) / FAULT_CHAR);
    const char* p = sText;
    while (*p && y < 400.0f)
    {
        int len = 0, lastSpace = -1;
        while (p[len] && p[len] != '\n' && len < perLine)
        {
            if (p[len] == ' ')
            {
                lastSpace = len;
            }
            len++;
        }
        int cut = len;
        if (p[len] && p[len] != '\n' && lastSpace > 0)
        {
            cut = lastSpace; // break between words
        }
        y = Fault_Line(p, cut, y, 255, 255, 255);
        p += cut;
        if (*p == ' ' || *p == '\n')
        {
            p++;
        }
    }

    Fault_Line("The game has stopped.", 21, y + FAULT_LINE, 140, 140, 140);
}
