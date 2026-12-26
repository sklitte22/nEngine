#ifndef HUD_LAYOUT_H
#define HUD_LAYOUT_H

#include "gfx.h"
#include "font.h"
#include <stddef.h>

/*
 * HUD layouts made in the editor's HUD Editor: assets/hud/<name>.nhud.
 *
 * Every element sticks to one of 9 anchor points of the screen (corners, edge
 * middles, center), with an offset and a size in units of the 640x480 HUD
 * canvas (hud.h). Sizes and offsets scale with the screen height, so a heart in
 * the top-left corner stays in the corner and keeps its shape on the wide 3DS
 * screen as well as on Wii and PC. The element's own corner/edge that matches
 * the anchor is the one placed there (a bottom-right element grows up and left).
 *
 * The game changes elements at runtime through PlayState.hudCtx:
 *
 *   HudItem* heart = HudCtx_FindItem(&play->hudCtx, "main", "heart0");
 *   heart->color.a = 128;            // alpha
 *   heart->x += 4.0f;                // move
 *   HudItem_SetTexture(heart, "hud/heart_half");
 *   heart->srcX = 16;                // another frame of an atlas
 *   heart->visible = 0;
 *
 * Text items draw a string with one of the fonts, spaced like message.c:
 *   HudItem* rupees = HudCtx_FindItem(&play->hudCtx, "main", "rupees");
 *   snprintf(rupees->text, sizeof(rupees->text), "%03d", count);
 * Their box is measured from the text, and the anchor pins that box: with the
 * anchor in the center and offset 0,0 the text is centered on the screen.
 *
 * A "message box" item places the dialogue of message.c (Message_Draw): the
 * text starts at the box's top-left corner, with the item's font and size.
 *
 * Format (little endian; the reader byteswaps on Wii):
 *   char magic[4] = "NHUD", u32 version = HUD_LAYOUT_VERSION, u32 count,
 *   count x { u8 nameLen, char name[], u8 texLen, char texName[],
 *             u8 anchor, u8 flags (bit 0 = visible),
 *             f32 x, y, w, h,  s16 srcX, srcY, srcW, srcH,  u8 r, g, b, a,
 *             version 2+: u8 type, u8 font, f32 textScale, u8 textLen, char text[]
 *             version 3+: f32 scale
 *             version 4+: u8 fontLen, char fontName[] (the font by name; `font` is used if it is gone) }
 */

#define HUD_LAYOUT_VERSION 4

/* The HUD's virtual canvas: positions and sizes in these units look the same on
 * every screen (Wii 640x480, 3DS 400x240, PC window), scaled to its size. Also
 * used by Debug_Text. */
#define HUD_VIRTUAL_W 640.0f
#define HUD_VIRTUAL_H 480.0f

#define HUD_NAME_LEN 32
#define HUD_TEXNAME_LEN 64
#define HUD_MAX_LAYOUTS 8

/* Anchor = row * 3 + column: 0 top-left, 1 top, 2 top-right, 3 left, 4 center,
 * 5 right, 6 bottom-left, 7 bottom, 8 bottom-right. */
enum
{
    HUD_ANCHOR_TOP_LEFT,
    HUD_ANCHOR_TOP,
    HUD_ANCHOR_TOP_RIGHT,
    HUD_ANCHOR_LEFT,
    HUD_ANCHOR_CENTER,
    HUD_ANCHOR_RIGHT,
    HUD_ANCHOR_BOTTOM_LEFT,
    HUD_ANCHOR_BOTTOM,
    HUD_ANCHOR_BOTTOM_RIGHT,
    HUD_ANCHOR_COUNT
};

enum
{
    HUD_ITEM_IMAGE,
    HUD_ITEM_TEXT,
    HUD_ITEM_MESSAGE, // where message.c draws the dialogue
    HUD_ITEM_TYPE_COUNT
};

#define HUD_TEXT_LEN 64

typedef struct HudItem
{
    char name[HUD_NAME_LEN];
    char texName[HUD_TEXNAME_LEN]; // as in assets/textures, e.g. "test/bow_icon", or an atlas sprite "hud/hearts:half"
    nTex* tex;                     // runtime: Texture_Find(texName)

    u8 anchor;  // HUD_ANCHOR_*
    u8 visible;

    f32 x, y; // offset from the anchor point (640x480 units; +x right, +y down)
    f32 w, h; // base size (640x480 units), e.g. the texture's own 64x128
    f32 scale; // images/message box: drawn size = w,h * scale (1 = as is). Text uses textScale.

    // The part of the texture to draw, in pixels. srcW/srcH 0 = the whole texture.
    s16 srcX, srcY, srcW, srcH;

    nColor color; // multiplied with the texture / the text color; a = alpha

    u8 type;       // HUD_ITEM_*
    u8 font;       // the game's fonts in name order: Font_Get(font) (text, message box)
    f32 textScale; // text: 640x480 units per font pixel
    char text[HUD_TEXT_LEN]; // text items; the game may change it ('\n' = new line)
} HudItem;

typedef struct HudLayout
{
    char name[HUD_NAME_LEN];
    u8 loaded;
    u8 visible;
    u8 alpha; // multiplies every element's alpha
    u16 count;
    HudItem* elements; // drawn in order: later ones on top
} HudLayout;

typedef struct HudContext
{
    HudLayout layouts[HUD_MAX_LAYOUTS];
    u8 alpha; // whole HUD (0 = hidden); HudCtx_Init sets 255
} HudContext;

/* Screen rectangle (pixels, top-left origin) of an element on a screen of
 * screenW x screenH pixels. Shared by the game and the editor's preview. */
void Hud_ElementRect(const HudItem* e, f32 screenW, f32 screenH, f32* outX, f32* outY, f32* outW, f32* outH);

/* Size of a text in 640x480 units (spaced like message.c). */
void Hud_MeasureText(const char* text, const nFont* font, f32 textScale, f32* outW, f32* outH);

/* Lays a text out glyph by glyph: calls fn for each glyph with its cell in the
 * font texture (pixels) and its place relative to the text's top-left corner
 * (in the same units as scale). Used for drawing by the game and the editor. */
typedef void (*HudGlyphFn)(void* user, s16 srcX, s16 srcY, s16 srcW, s16 srcH, f32 x, f32 y, f32 w, f32 h);
void Hud_LayoutText(const char* text, const nFont* font, f32 scale, HudGlyphFn fn, void* user);

/* A text item's measured box in w/h (other items: unchanged), ready for
 * Hud_ElementRect. */
HudItem Hud_ItemWithTextSize(const HudItem* e);

/* The first visible message-box item of the visible layouts, or NULL. */
const HudItem* HudCtx_FindMessageBox(const HudContext* ctx);

/* File I/O. Read allocates out->elements; free with HudLayout_Free. */
int HudLayout_Read(const char* fullPath, HudLayout* out);
void HudLayout_Free(HudLayout* layout);
#ifdef __EDITOR__
int HudLayout_Write(const char* fullPath, const HudLayout* layout);
#endif

/* Runtime */
void HudCtx_Init(HudContext* ctx);
HudLayout* HudCtx_Load(HudContext* ctx, const char* name); // assets/hud/<name>.nhud; NULL if missing
void HudCtx_Unload(HudContext* ctx, const char* name);
HudLayout* HudCtx_Find(HudContext* ctx, const char* name);
HudItem* HudCtx_FindItem(HudContext* ctx, const char* layout, const char* element);
void HudItem_SetTexture(HudItem* e, const char* texName);
void HudCtx_Draw(HudContext* ctx); // the main screen: every layout but HUD_BOTTOM

/* Every game has two HUDs, loaded at start; the HUD Editor names them (the
 * names are in config/game.h). In code:
 *   HudCtx_FindItem(&play->hudCtx, HUD_TOP, "heart0")     the screen's HUD
 *   HudCtx_FindItem(&play->hudCtx, HUD_BOTTOM, "map")     the 3DS bottom screen's
 * HUD_BOTTOM is drawn only on the 3DS bottom screen (320 x 240); while it is
 * empty, that screen shows the debug console. Wii and PC leave it out. Other
 * HUDs (the editor's New) are on the main screen: HudCtx_Load(ctx, "name"). */
const char* Game_HudTopName(void);    // game.c: GAME_HUD_TOP
const char* Game_HudBottomName(void); // game.c: GAME_HUD_BOTTOM
#define HUD_TOP Game_HudTopName()
#define HUD_BOTTOM Game_HudBottomName()
bool HudCtx_HasBottom(HudContext* ctx); // loaded, with at least one item
void HudCtx_DrawBottom(HudContext* ctx, f32 screenW, f32 screenH);

#include "hud_tools.h" // easy functions: HUD_Text_Set, HUD_Image_Set, ...

#endif
