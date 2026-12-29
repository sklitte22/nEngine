#ifndef HUD_H
#define HUD_H

#include "fade.h"
#include "gfx.h"
#include "hud_layout.h"
#include "font.h"

struct PlayState;

void Hud_Init();
void Hud_Draw(PlayState* play);
void Hud_Draw3dElementUV(nTex* texture, f32 x, f32 y, f32 w, f32 h, f32 u1, f32 v1, f32 u2, f32 v2, u8 r, u8 g, u8 b, u8 a);
void Hud_DrawTextureAtlas_Scaled(nTex* texture, f32 x, f32 y, f32 rectW, f32 rectH, s16 srcX, s16 srcY, s16 srcW, s16 srcH, f32 scale, u8 r, u8 g, u8 b, u8 a);
/* text with a drop shadow (font: Font_Get / Font_Find) */
void Hud_DrawAtlasText(const nFont* font, const char* text, f32 x, f32 y, f32 scale, u8 r, u8 g, u8 b, u8 a);

/* A filled triangle on the screen, in screen pixels (Hud_ToScreenX...): under
 * the HUD, over the world. Call it in each frame it should show, from anywhere
 * in the frame (an actor's Draw too): it is kept until the HUD's turn. */
void Hud_AddTriangle(const f32 x[3], const f32 y[3], nColor color);
/* gfx: a filled quad now, in the HUD's pass; corners clockwise on the screen */
void Platform_Quad2D(const f32 x[4], const f32 y[4], u8 r, u8 g, u8 b, u8 a);

extern u16 screenWidth;
extern u16 screenHeight;
extern f32 screenMultiply;

/* HUD_VIRTUAL_W/H: the HUD's 640x480 canvas, in hud_layout.h. */

static inline f32 Hud_ToScreenX(f32 v) { return v * (f32)screenWidth / HUD_VIRTUAL_W; }
static inline f32 Hud_ToScreenY(f32 v) { return v * (f32)screenHeight / HUD_VIRTUAL_H; }
/* Sizes (text, square icons): one factor from the height, so nothing gets squashed
 * on wide screens like the 3DS (5:3). */
static inline f32 Hud_SizeScale(void) { return (f32)screenHeight / HUD_VIRTUAL_H; }

/* A HUD item's font (its number: the game's fonts in name order, font.h). */
const nFont* Hud_GetFont(u8 font);

#ifdef __PC__
#include "raylib.h"
#endif

#endif
