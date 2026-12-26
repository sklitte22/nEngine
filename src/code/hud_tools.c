/* Easy HUD functions: see hud_tools.h. */
#include "hud_tools.h"
#include "hud_layout.h"
#include "play.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void Debug_Log(const char* format, ...);

HudItem* HUD_Item_Get(PlayState* play, const char* hud, const char* item)
{
    if (!play || !hud || !item)
    {
        return NULL;
    }
    HudItem* e = HudCtx_FindItem(&play->hudCtx, hud, item);
    if (!e)
    {
        // named once, not every frame
        static char last[80];
        char now[80];
        snprintf(now, sizeof(now), "%s/%s", hud, item);
        if (strcmp(now, last) != 0)
        {
            snprintf(last, sizeof(last), "%s", now);
            Debug_Log("HUD: no item \"%s\" in the HUD \"%s\" (HUD Editor)", item, hud);
        }
    }
    return e;
}

void HUD_Text_Set(PlayState* play, const char* hud, const char* item, const char* format, ...)
{
    HudItem* e = HUD_Item_Get(play, hud, item);
    if (!e || !format)
    {
        return;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(e->text, sizeof(e->text), format, args); // too long: cut, never past the end
    va_end(args);
}

void HUD_Image_Set(PlayState* play, const char* hud, const char* item, const char* texture)
{
    HudItem_SetTexture(HUD_Item_Get(play, hud, item), texture);
}

void HUD_Item_Show(PlayState* play, const char* hud, const char* item, bool show)
{
    HudItem* e = HUD_Item_Get(play, hud, item);
    if (e)
    {
        e->visible = show ? 1 : 0;
    }
}

void HUD_Item_SetPos(PlayState* play, const char* hud, const char* item, f32 x, f32 y)
{
    HudItem* e = HUD_Item_Get(play, hud, item);
    if (e)
    {
        e->x = x;
        e->y = y;
    }
}

void HUD_Item_SetScale(PlayState* play, const char* hud, const char* item, f32 scale)
{
    HudItem* e = HUD_Item_Get(play, hud, item);
    if (e)
    {
        if (e->type == HUD_ITEM_TEXT)
            e->textScale = scale;
        else
            e->scale = scale;
    }
}

void HUD_Item_SetColor(PlayState* play, const char* hud, const char* item, u8 r, u8 g, u8 b, u8 a)
{
    HudItem* e = HUD_Item_Get(play, hud, item);
    if (e)
    {
        e->color.r = r;
        e->color.g = g;
        e->color.b = b;
        e->color.a = a;
    }
}

void HUD_Item_SetAlpha(PlayState* play, const char* hud, const char* item, u8 alpha)
{
    HudItem* e = HUD_Item_Get(play, hud, item);
    if (e)
    {
        e->color.a = alpha;
    }
}

void HUD_Show(PlayState* play, const char* hud, bool show)
{
    HudLayout* l = play && hud ? HudCtx_Find(&play->hudCtx, hud) : NULL;
    if (l)
    {
        l->visible = show ? 1 : 0;
    }
}

bool HUD_Open(PlayState* play, const char* hud)
{
    HudLayout* l = play && hud ? HudCtx_Load(&play->hudCtx, hud) : NULL;
    if (!l)
    {
        Debug_Log("HUD: no HUD \"%s\" (assets/hud/%s.nhud)", hud ? hud : "", hud ? hud : "");
        return false;
    }
    l->visible = 1;
    return true;
}

void HUD_Close(PlayState* play, const char* hud)
{
    if (play && hud)
    {
        HudCtx_Unload(&play->hudCtx, hud);
    }
}
