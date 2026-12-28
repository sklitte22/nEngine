#include "hud_layout.h"
#include "hud.h"
#include "texture_table.h"
#include "files.h"
#include "debug.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* Placement                                                                 */
/* ------------------------------------------------------------------------- */

void Hud_ElementRect(const HudItem* e, f32 screenW, f32 screenH, f32* outX, f32* outY, f32* outW, f32* outH)
{
    int anchor = (e->anchor < HUD_ANCHOR_COUNT) ? e->anchor : HUD_ANCHOR_TOP_LEFT;
    f32 col = (f32)(anchor % 3) * 0.5f; // 0, 0.5, 1
    f32 row = (f32)(anchor / 3) * 0.5f;

    // One factor from the height for offsets and sizes: nothing is squashed on
    // wide screens, and the distance to the anchored edge keeps its share.
    f32 s = screenH / HUD_VIRTUAL_H;
    f32 k = (e->type != HUD_ITEM_TEXT) ? e->scale : 1.0f; // text: w/h are already the measured size
    f32 w = e->w * k * s;
    f32 h = e->h * k * s;

    *outX = col * screenW + e->x * s - col * w;
    *outY = row * screenH + e->y * s - row * h;
    *outW = w;
    *outH = h;
}

/* ------------------------------------------------------------------------- */
/* Text (spaced like Message_Draw in message.c)                              */
/* ------------------------------------------------------------------------- */

/* Walks the text like Message_Draw: calls fn per glyph (if fn), and returns the
 * width/height of the text in the units of scale. */
static void Hud_WalkText(const char* text, const nFont* font, f32 scale, HudGlyphFn fn, void* user,
                         f32* outW, f32* outH)
{
    f32 penX = 0.0f;
    f32 penY = 0.0f;
    f32 maxW = 0.0f;
    int lines = 1;
    if (!font)
    {
        font = Font_Get(0);
    }
    s16 cellW = font->cellW;
    s16 cellH = font->cellH;

    for (const char* p = text ? text : ""; *p != '\0';)
    {
        if (*p == '\n')
        {
            if (penX > maxW)
                maxW = penX;
            penX = 0.0f;
            penY += (f32)font->lineHeight * scale;
            lines++;
            p++;
            continue;
        }

        s16 bytes = 1;
        s16 idx = Font_FindIndex(p, &bytes);
        if (bytes <= 0)
        {
            bytes = 1;
        }

        if (idx > 0 && fn) // 0 is the space: nothing to draw
        {
            s16 srcX, srcY;
            Font_GlyphCell(font, idx, &srcX, &srcY);
            fn(user, srcX, srcY, cellW, cellH, penX, penY, (f32)cellW * scale, (f32)cellH * scale);
        }
        penX += Font_Advance(font, idx) * scale;

        p += bytes;
    }

    if (penX > maxW)
        maxW = penX;
    if (outW)
        *outW = maxW;
    if (outH)
        *outH = (f32)(lines - 1) * (f32)font->lineHeight * scale + (f32)cellH * scale;
}

void Hud_MeasureText(const char* text, const nFont* font, f32 textScale, f32* outW, f32* outH)
{
    Hud_WalkText(text, font, textScale, NULL, NULL, outW, outH);
}

void Hud_LayoutText(const char* text, const nFont* font, f32 scale, HudGlyphFn fn, void* user)
{
    Hud_WalkText(text, font, scale, fn, user, NULL, NULL);
}

HudItem Hud_ItemWithTextSize(const HudItem* e)
{
    HudItem m = *e;
    if (e->type == HUD_ITEM_TEXT)
    {
        Hud_MeasureText(e->text, Font_Get(e->font), e->textScale, &m.w, &m.h);
    }
    return m;
}

/* ------------------------------------------------------------------------- */
/* Reading                                                                   */
/* ------------------------------------------------------------------------- */

static void ReadString(FILE* f, char* out, size_t outSize)
{
    u8 len = ReadU8(f);
    char buf[256];
    if (len > 0)
    {
        ReadExact(f, buf, 1, len);
    }
    buf[len] = '\0';
    size_t keep = (len < outSize - 1) ? len : outSize - 1;
    memcpy(out, buf, keep);
    out[keep] = '\0';
}

int HudLayout_Read(const char* fullPath, HudLayout* out)
{
    memset(out, 0, sizeof(*out));

    FILE* f = fopen(fullPath, "rb");
    if (!f)
    {
        return -1;
    }

    char magic[4];
    if (!ReadExact(f, magic, 1, 4) || memcmp(magic, "NHUD", 4) != 0)
    {
        Debug_Log("NHUD: invalid file %s", fullPath);
        fclose(f);
        return -1;
    }

    u32 version = ReadU32(f);
    if (version < 1 || version > HUD_LAYOUT_VERSION)
    {
        Debug_Log("NHUD: version %u not supported (%s)", version, fullPath);
        fclose(f);
        return -1;
    }

    u32 count = ReadU32(f);
    if (count > 1024)
    {
        fclose(f);
        return -1;
    }

    out->elements = (HudItem*)calloc(count > 0 ? count : 1, sizeof(HudItem));
    if (!out->elements)
    {
        fclose(f);
        return -1;
    }

    u32 n = 0;
    for (; n < count; n++)
    {
        HudItem* e = &out->elements[n];
        ReadString(f, e->name, sizeof(e->name));
        ReadString(f, e->texName, sizeof(e->texName));
        e->anchor = ReadU8(f);
        e->visible = ReadU8(f) & 1;
        e->x = ReadFloat(f);
        e->y = ReadFloat(f);
        e->w = ReadFloat(f);
        e->h = ReadFloat(f);
        e->srcX = ReadS16(f);
        e->srcY = ReadS16(f);
        e->srcW = ReadS16(f);
        e->srcH = ReadS16(f);
        e->color.r = ReadU8(f);
        e->color.g = ReadU8(f);
        e->color.b = ReadU8(f);
        e->color.a = ReadU8(f);

        if (version >= 2)
        {
            e->type = ReadU8(f);
            e->font = ReadU8(f);
            e->textScale = ReadFloat(f);
            ReadString(f, e->text, sizeof(e->text));
        }
        else
        {
            e->type = HUD_ITEM_IMAGE;
            e->font = 0;
            e->textScale = 2.0f;
        }
        e->scale = (version >= 3) ? ReadFloat(f) : 1.0f;
        if (version < 4 && version >= 2)
        {
            // before version 4 the number was one of three fixed fonts (HUD_FONT_DEFAULT,
            // _MESSAGE, _WIDE): find them by name, now that the fonts are numbered by name
            static const char* const kOldFonts[] = { "font", "font3", "fontw" };
            s16 number = (e->font < 3) ? Font_Number(kOldFonts[e->font]) : -1;
            e->font = (u8)(number >= 0 ? number : 0);
        }
        if (version >= 4)
        {
            // the font by name: adding a font to assets/font moves the numbers
            char fontName[64];
            ReadString(f, fontName, sizeof(fontName));
            s16 number = Font_Number(fontName);
            if (number >= 0)
            {
                e->font = (u8)number;
            }
        }
        if (!(e->scale > 0.0f)) // also catches NaN
        {
            e->scale = 1.0f;
        }
        if (e->type >= HUD_ITEM_TYPE_COUNT)
        {
            e->type = HUD_ITEM_IMAGE;
        }

        if (feof(f) || ferror(f))
        {
            Debug_Log("NHUD: file ended too early (%s)", fullPath);
            break;
        }
    }

    fclose(f);
    out->count = (u16)n;
    out->loaded = 1;
    out->visible = 1;
    out->alpha = 255;
    return (int)n;
}

void HudLayout_Free(HudLayout* layout)
{
    free(layout->elements);
    memset(layout, 0, sizeof(*layout));
}

/* ------------------------------------------------------------------------- */
/* Writing (editor)                                                          */
/* ------------------------------------------------------------------------- */

#ifdef __EDITOR__
static void W8(FILE* f, u8 v) { fwrite(&v, 1, 1, f); }
static void W16(FILE* f, u16 v)
{
    u8 b[2] = { (u8)(v & 0xFF), (u8)(v >> 8) };
    fwrite(b, 1, 2, f);
}
static void W32(FILE* f, u32 v)
{
    u8 b[4] = { (u8)(v & 0xFF), (u8)((v >> 8) & 0xFF), (u8)((v >> 16) & 0xFF), (u8)(v >> 24) };
    fwrite(b, 1, 4, f);
}
static void WF(FILE* f, f32 v)
{
    u32 bits;
    memcpy(&bits, &v, 4);
    W32(f, bits);
}
static void WStr(FILE* f, const char* s)
{
    size_t len = strlen(s);
    if (len > 255)
        len = 255;
    W8(f, (u8)len);
    fwrite(s, 1, len, f);
}

int HudLayout_Write(const char* fullPath, const HudLayout* layout)
{
    char tmpPath[600];
    snprintf(tmpPath, sizeof(tmpPath), "%s.tmp", fullPath);

    FILE* f = fopen(tmpPath, "wb");
    if (!f)
    {
        return -1;
    }

    fwrite("NHUD", 1, 4, f);
    W32(f, HUD_LAYOUT_VERSION);
    W32(f, layout->count);

    for (int i = 0; i < layout->count; i++)
    {
        const HudItem* e = &layout->elements[i];
        WStr(f, e->name);
        WStr(f, e->texName);
        W8(f, e->anchor);
        W8(f, e->visible ? 1 : 0);
        WF(f, e->x);
        WF(f, e->y);
        WF(f, e->w);
        WF(f, e->h);
        W16(f, (u16)e->srcX);
        W16(f, (u16)e->srcY);
        W16(f, (u16)e->srcW);
        W16(f, (u16)e->srcH);
        W8(f, e->color.r);
        W8(f, e->color.g);
        W8(f, e->color.b);
        W8(f, e->color.a);
        W8(f, e->type);
        W8(f, e->font);
        WF(f, e->textScale);
        WStr(f, e->text);
        WF(f, e->scale);
        WStr(f, Font_Get(e->font)->name);
    }

    int ok = !ferror(f);
    ok &= (fclose(f) == 0);
    if (ok)
        remove(fullPath); // Windows (and some SD card file systems) do not rename over a file
    if (!ok || rename(tmpPath, fullPath) != 0)
    {
        remove(tmpPath);
        return -1;
    }
    return layout->count;
}
#endif

/* ------------------------------------------------------------------------- */
/* Runtime                                                                   */
/* ------------------------------------------------------------------------- */

void HudCtx_Init(HudContext* ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->alpha = 255;
}

HudLayout* HudCtx_Find(HudContext* ctx, const char* name)
{
    for (int i = 0; i < HUD_MAX_LAYOUTS; i++)
    {
        if (ctx->layouts[i].loaded && strcmp(ctx->layouts[i].name, name) == 0)
        {
            return &ctx->layouts[i];
        }
    }
    return NULL;
}

/* The item's texture from its name: an image ("hud/heart") or an atlas
 * sprite ("hud/hearts:half"), whose pixels the atlas gives (so an item follows
 * a sprite moved in the Atlas Editor). */
static void Hud_FindItemTexture(HudItem* e)
{
    if (strchr(e->texName, ':'))
    {
        s16 rect[4];
        e->tex = Sprite_Find(e->texName, rect);
        if (e->tex)
        {
            e->srcX = rect[0];
            e->srcY = rect[1];
            e->srcW = rect[2];
            e->srcH = rect[3];
        }
        return;
    }
    e->tex = Texture_Find(e->texName);
}

HudLayout* HudCtx_Load(HudContext* ctx, const char* name)
{
    HudLayout* existing = HudCtx_Find(ctx, name);
    if (existing)
    {
        return existing;
    }

    HudLayout* slot = NULL;
    for (int i = 0; i < HUD_MAX_LAYOUTS && !slot; i++)
    {
        if (!ctx->layouts[i].loaded)
        {
            slot = &ctx->layouts[i];
        }
    }
    if (!slot)
    {
        Debug_Log("HUD: no free layout slot for '%s'", name);
        return NULL;
    }

    char rel[128];
    snprintf(rel, sizeof(rel), "hud/%s.nhud", name);
    if (HudLayout_Read(Engine_GetAssetPath(rel), slot) < 0)
    {
        return NULL; // no such HUD
    }

    snprintf(slot->name, sizeof(slot->name), "%s", name);
    for (int i = 0; i < slot->count; i++)
    {
        Hud_FindItemTexture(&slot->elements[i]);
    }

    Debug_Log("HUD: '%s' loaded, %d elements", name, slot->count);
    return slot;
}

void HudCtx_Unload(HudContext* ctx, const char* name)
{
    HudLayout* l = HudCtx_Find(ctx, name);
    if (l)
    {
        HudLayout_Free(l); // the textures stay: they belong to the texture table
    }
}

HudItem* HudCtx_FindItem(HudContext* ctx, const char* layout, const char* element)
{
    HudLayout* l = HudCtx_Find(ctx, layout);
    if (!l)
    {
        return NULL;
    }
    for (int i = 0; i < l->count; i++)
    {
        if (strcmp(l->elements[i].name, element) == 0)
        {
            return &l->elements[i];
        }
    }
    return NULL;
}

void HudItem_SetTexture(HudItem* e, const char* texName)
{
    if (!e)
    {
        return;
    }
    bool wasSprite = strchr(e->texName, ':') != NULL;
    snprintf(e->texName, sizeof(e->texName), "%s", texName ? texName : "");
    if (wasSprite && !strchr(e->texName, ':'))
    {
        e->srcX = e->srcY = e->srcW = e->srcH = 0; // a whole image after a sprite
    }
    Hud_FindItemTexture(e);
}

/* A HUD text's letters, laid out first, then drawn as two runs (shadows, then
 * letters): on the 3DS one draw call each, not two per letter. */
#define HUD_TEXT_MAX 256
static FontGlyph sHudGlyphs[HUD_TEXT_MAX];

typedef struct
{
    f32 x, y;
    int count;
} HudTextDraw;

static void Hud_DrawGlyph(void* user, s16 srcX, s16 srcY, s16 srcW, s16 srcH, f32 x, f32 y, f32 w, f32 h)
{
    HudTextDraw* d = (HudTextDraw*)user;
    (void)srcW, (void)srcH, (void)w, (void)h; // a letter is a font cell: Font_DrawGlyphs knows its size
    if (d->count >= HUD_TEXT_MAX)
    {
        return;
    }
    FontGlyph* gl = &sHudGlyphs[d->count++];
    gl->x = d->x + x;
    gl->y = d->y + y;
    gl->srcX = srcX;
    gl->srcY = srcY;
}

const HudItem* HudCtx_FindMessageBox(const HudContext* ctx)
{
    for (int i = 0; i < HUD_MAX_LAYOUTS; i++)
    {
        const HudLayout* l = &ctx->layouts[i];
        if (!l->loaded || !l->visible)
            continue;
        for (int k = 0; k < l->count; k++)
        {
            if (l->elements[k].type == HUD_ITEM_MESSAGE && l->elements[k].visible)
                return &l->elements[k];
        }
    }
    return NULL;
}

static bool Hud_IsBottomLayout(const HudLayout* l)
{
    return strcmp(l->name, HUD_BOTTOM) == 0;
}

/* The layouts of one screen: the bottom one (bottom = true) or all the others. */
static void HudCtx_DrawLayouts(HudContext* ctx, bool bottom, f32 sw, f32 sh)
{
    if (ctx->alpha == 0)
    {
        return;
    }

    for (int i = 0; i < HUD_MAX_LAYOUTS; i++)
    {
        HudLayout* l = &ctx->layouts[i];
        if (!l->loaded || !l->visible || l->alpha == 0 || Hud_IsBottomLayout(l) != bottom)
        {
            continue;
        }

        for (int k = 0; k < l->count; k++)
        {
            HudItem* e = &l->elements[k];
            if (!e->visible || e->type == HUD_ITEM_MESSAGE) // message boxes: Hud_Draw / message.c
            {
                continue;
            }

            u32 a = (u32)e->color.a * l->alpha / 255u * ctx->alpha / 255u;
            if (a == 0)
            {
                continue;
            }

            if (e->type == HUD_ITEM_TEXT)
            {
                const nFont* font = Font_Get(e->font);
                if (!e->text[0])
                    continue;

                HudItem m = Hud_ItemWithTextSize(e);
                f32 x, y, w, h;
                Hud_ElementRect(&m, sw, sh, &x, &y, &w, &h);

                f32 scalePx = e->textScale * sh / HUD_VIRTUAL_H;
                HudTextDraw d = { x, y, 0 };
                Hud_LayoutText(e->text, font, scalePx, Hud_DrawGlyph, &d);
                f32 shadow = 1.5f * scalePx; // like message.c
                Font_DrawGlyphs(font, sHudGlyphs, d.count, shadow, shadow, scalePx, 0, 0, 0, (u8)((u32)a * 150u / 255u));
                Font_DrawGlyphs(font, sHudGlyphs, d.count, 0.0f, 0.0f, scalePx, e->color.r, e->color.g, e->color.b, (u8)a);
                continue;
            }

            if (!e->tex)
            {
                continue;
            }

            f32 x, y, w, h;
            Hud_ElementRect(e, sw, sh, &x, &y, &w, &h);

            s16 srcW = e->srcW > 0 ? e->srcW : (s16)e->tex->width;
            s16 srcH = e->srcH > 0 ? e->srcH : (s16)e->tex->height;

            Hud_DrawTextureAtlas_Scaled(e->tex, x, y, w, h, e->srcX, e->srcY, srcW, srcH, 1.0f,
                                        e->color.r, e->color.g, e->color.b, (u8)a);
        }
    }
}

void HudCtx_Draw(HudContext* ctx)
{
    HudCtx_DrawLayouts(ctx, false, (f32)screenWidth, (f32)screenHeight);
}

bool HudCtx_HasBottom(HudContext* ctx)
{
    HudLayout* l = HudCtx_Find(ctx, HUD_BOTTOM);
    return l && l->count > 0;
}

void HudCtx_DrawBottom(HudContext* ctx, f32 screenW, f32 screenH)
{
    HudCtx_DrawLayouts(ctx, true, screenW, screenH);
}
