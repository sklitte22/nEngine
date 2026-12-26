#include "gfx.h"
#include "debug.h"
#include "font.h"

/* str at screen pixels (startX, startY); scale = screen pixels per font pixel.
 * The debug font: src/boot/PressStart2P.ttf (SIL OFL, PressStart2P.OFL.txt) at 8 px,
 * made by font2c.py --debug. */
void DrawString(const char* str, float startX, float startY, float scale, u8 r, u8 g, u8 b, u8 a)
{
    Font_DrawText(Font_Debug(), str, startX, startY, scale, r, g, b, a);
}
