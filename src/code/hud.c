#include "hud.h"
#include "debug.h"
#include "play.h"
#include "message.h"
#include "fault.h"
#include "debug_draw.h"

u16 screenWidth;
u16 screenHeight;
f32 screenMultiply;

const nFont* Hud_GetFont(u8 font)
{
    return Font_Get(font);
}

void Hud_Init()
{
    // the fonts and the HUD's textures are uploaded when first drawn
}

void UI_DrawFullscreenColor(u8 r, u8 g, u8 b, u8 a)
{
#ifdef __WII__
    GX_SetNumTevStages(1);

    GX_SetTevOrder(
        GX_TEVSTAGE0,
        GX_TEXCOORDNULL,
        GX_TEXMAP_NULL,
        GX_COLOR0A0);

    GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);

    GX_SetBlendMode(
        GX_BM_BLEND,
        GX_BL_SRCALPHA,
        GX_BL_INVSRCALPHA,
        GX_LO_CLEAR);

    UI_DrawTexturedSquare(
        0,
        0,
        400 * 2,
        240 * 2,
        0,
        0,
        0,
        0,
        r,
        g,
        b,
        a);
#endif

#ifdef __3DS__
    Hud_BeginTexture(NULL);
    n3ds_Hud_TevSetColor(0, r, g, b, a);
    C3D_TexEnv* env = C3D_GetTexEnv(0);
    C3D_TexEnvSrc(env, C3D_Both, GPU_CONSTANT, GPU_CONSTANT, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    HUD_DrawQuadUV(NULL, 0, 0, screenWidth, screenHeight, 0, 0, 1, 1, r, g, b, a);
#endif

#ifdef __PC__
    if (a > 0)
    {
        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), (Color){ r, g, b, a });
    }
#endif
}

void Hud_Draw3dElementUV(nTex* texture, f32 x, f32 y, f32 w, f32 h, f32 u1, f32 v1, f32 u2, f32 v2, u8 r, u8 g, u8 b, u8 a)
{

#ifdef __WII__
    UI_BeginTextured(&texture->gpu);
    GX_InitTexObjFilterMode(&texture->gpu, GX_NEAR, GX_NEAR);
    UI_DrawTexturedSquare(
        x,
        y,
        w,
        h,
        u1,
        v1,
        u2,
        v2,
        r,
        g,
        b,
        a);
#endif

#ifdef __PC__
    PC_HUD_DrawQuadUV(texture, x, y, w, h, u1, v1, u2, v2, r, g, b, a);
#endif

#ifdef __3DS__
    Hud_BeginTexture(texture);
    n3ds_Hud_TevSetColor(0, r, g, b, a);
    HUD_DrawQuadUV(texture, x, y, w, h, u1, v1, u2, -v2, r, g, b, a);
#endif
}

void Hud_DrawTextureAtlas_Scaled(nTex* texture, f32 x, f32 y, f32 rectW, f32 rectH, s16 srcX, s16 srcY, s16 srcW, s16 srcH, f32 scale, u8 r, u8 g, u8 b, u8 a)
{
    f32 u1;
    f32 v1;
    f32 u2;
    f32 v2;

#ifdef __3DS__
    u1 = (f32)srcX / (f32)texture->w;
    v1 = -(f32)srcY / (f32)texture->h;
    u2 = (f32)(srcX + srcW) / (f32)texture->w;
    v2 = (f32)(srcY + srcH) / (f32)texture->h;
#else
    u1 = (f32)srcX / (f32)texture->width;
    v1 = (f32)srcY / (f32)texture->height;
    u2 = (f32)(srcX + srcW) / (f32)texture->width;
    v2 = (f32)(srcY + srcH) / (f32)texture->height;
#endif

    f32 finalW = rectW * scale;
    f32 finalH = rectH * scale;

    Hud_Draw3dElementUV(texture, x, y, finalW, finalH, u1, v1, u2, v2, r, g, b, a);
}

void Hud_DrawAtlasText(const nFont* font, const char* text, f32 x, f32 y, f32 scale, u8 r, u8 g, u8 b, u8 a)
{
    if (!font || !text)
    {
        return;
    }
    Font_DrawText(font, text, x + scale, y + scale, scale, 0, 0, 0, (u8)((u32)a * 200u / 255u));
    Font_DrawText(font, text, x, y, scale, r, g, b, a);
}

#define HUD_MAX_TRIANGLES 256

static struct
{
    f32 x[4]; // the last corner twice: a quad for Platform_Quad2D
    f32 y[4];
    nColor color;
} sTriangles[HUD_MAX_TRIANGLES];
static int sTriangleCount;

void Hud_AddTriangle(const f32 x[3], const f32 y[3], nColor color)
{
    if (sTriangleCount >= HUD_MAX_TRIANGLES || color.a == 0)
    {
        return;
    }
    // clockwise on the screen, like every HUD quad
    bool turned = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]) < 0.0f;
    static const u8 kOrder[2][4] = { { 0, 1, 2, 2 }, { 0, 2, 1, 1 } };
    for (int i = 0; i < 4; i++)
    {
        sTriangles[sTriangleCount].x[i] = x[kOrder[turned][i]];
        sTriangles[sTriangleCount].y[i] = y[kOrder[turned][i]];
    }
    sTriangles[sTriangleCount].color = color;
    sTriangleCount++;
}

static void Hud_DrawTriangles(void)
{
    for (int i = 0; i < sTriangleCount; i++)
    {
        nColor c = sTriangles[i].color;
        Platform_Quad2D(sTriangles[i].x, sTriangles[i].y, c.r, c.g, c.b, c.a);
    }
    sTriangleCount = 0;
}

void Hud_Draw(PlayState* play)
{
    int size = 42;

    DebugDraw_Render(&play->mainCam); // debug_draw.h: over the world, under the HUD
    Hud_DrawTriangles();
    HudCtx_Draw(&play->hud); // under the debug text, the fade and the messages

    Debug_ErrorsDraw();
    Debug_TextRender();

    UI_DrawFullscreenColor(play->fade.color.r, play->fade.color.g, play->fade.color.b, play->fade.color.a);

    // The dialogue: where the HUD's message box says (HUD Editor), or the old spot.
    const HudItem* box = HudCtx_FindMessageBox(&play->hud);
    if (box)
    {
        f32 x, y, w, h;
        Hud_ElementRect(box, (f32)screenWidth, (f32)screenHeight, &x, &y, &w, &h);
        // Message_Draw starts the text 16/12 pixels inside (boxX, boxY).
        Message_Draw(&play->message, Hud_GetFont(box->font), x - 16.0f, y - 12.0f, box->textScale * Hud_SizeScale());
    }
    else
    {
        // 1.6 font pixels per HUD unit: same size relative to the screen everywhere (PC's old 4.0 * 0.8 at 960 px tall).
        Message_Draw(&play->message, Font_Get(0), screenWidth * 0.1f, screenHeight * 0.7f, 1.6f * Hud_SizeScale());
    }

    Fault_Draw(); // the crash screen, over everything
}