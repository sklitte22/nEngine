#ifndef FONT_H
#define FONT_H

/*
 * Fonts: the game's (its assets/font: .ttf/.otf, or a hand-drawn .png atlas)
 * and the engine's debug font. font2c.py (run by make) turns each into an
 * atlas of 16 x 7 cells with the characters of kFontCharset, and measures how
 * far each one moves the pen.
 *
 *     const nFont* f = Font_Find("dialogue");
 *     Font_DrawText(f, "Hei!", x, y, 2.0f, 255, 255, 255, 255);
 */

#include "types.h"
#include "gfx.h"

#define FONT_GRID_COLS 16
#define FONT_GRID_ROWS 7
#define FONT_GLYPH_COUNT 101

typedef struct nFont
{
    const char* name;  // the file's name without extension ("debug" for the debug font)
    nTex* tex;         // the atlas (Font_Texture uploads it)
    u8 cellW, cellH;   // one character's cell in the atlas, in pixels
    u8 baseline;       // from the top of a cell to the line the letters stand on
    u8 lineHeight;     // from one line to the next, in pixels
    const u8* advance; // per character: pixels to the next one
} nFont;

/* The game's fonts, in name order (a HUD item's font is a number in this order). */
u8 Font_Count(void);
/* index < Font_Count(): that font; else the first, or the debug font if the game has none */
const nFont* Font_Get(u8 index);
/* by name, or NULL */
const nFont* Font_Find(const char* name);
/* a font's number (for Font_Get) by name, or -1 */
s16 Font_Number(const char* name);
/* the engine's own font (Debug_Text, crash screens) */
const nFont* Font_Debug(void);

/* The character at chPtr (UTF-8): its index in the font (-1 if the font has
 * none) and in outBytes how many bytes it takes. */
s16 Font_FindIndex(const char* chPtr, s16* outBytes);
/* pixels from this character to the next (glyph from Font_FindIndex; -1: a space's) */
f32 Font_Advance(const nFont* font, s16 glyph);
/* where the character's cell starts in the atlas, in pixels */
void Font_GlyphCell(const nFont* font, s16 glyph, s16* outX, s16* outY);
/* the atlas, uploaded on first use */
nTex* Font_Texture(const nFont* font);

/* Text in one color at screen pixels (x, y) = the top-left of the first line;
 * scale = screen pixels per font pixel. '\n' starts a new line. No shadow. */
void Font_DrawText(const nFont* font, const char* text, f32 x, f32 y, f32 scale, u8 r, u8 g, u8 b, u8 a);

/* Letters already laid out (screen pixels, atlas cell), drawn in one color,
 * moved by (dx, dy): on the 3DS one draw call for all of them. */
typedef struct FontGlyph
{
    f32 x, y;
    s16 srcX, srcY;
} FontGlyph;
void Font_DrawGlyphs(const nFont* font, const FontGlyph* glyphs, int count, f32 dx, f32 dy, f32 scale, u8 r, u8 g,
                     u8 b, u8 a);

#endif
