#ifndef HUD_TOOLS_H
#define HUD_TOOLS_H

/*
 * Easy HUD functions: change what the HUD Editor laid out, by the HUD's and
 * the item's names. The HUD is HUD_TOP (the screen), HUD_BOTTOM (the 3DS
 * bottom screen) or another one's name.
 *
 *   HUD_Text_Set(play, HUD_TOP, "hp", "HP %d", this->hp);   // like printf
 *   HUD_Image_Set(play, HUD_BOTTOM, "map", "hud/map_town");  // assets/textures/hud/map_town.png
 *   HUD_Image_Set(play, HUD_TOP, "heart0", "hud/hearts:half"); // a sprite of an atlas (Atlas Editor)
 *   HUD_Item_Show(play, HUD_TOP, "key_icon", this->hasKey);
 *   HUD_Item_SetPos(play, HUD_TOP, "arrow", 20.0f, 40.0f);
 *   HUD_Show(play, HUD_TOP, false);                          // the whole HUD
 *
 * Positions and sizes are in 640x480 units from the item's anchor, as in the
 * HUD Editor. An item that is not there changes nothing (and is named once in
 * the log), so the same code runs where a HUD lacks it. For anything else:
 * HUD_Item_Get gives the item itself (hud_layout.h: HudItem), or NULL.
 */

#include <stdbool.h>
#include "types.h"

struct PlayState;
struct HudItem;

struct HudItem* HUD_Item_Get(struct PlayState* play, const char* hud, const char* item);

void HUD_Text_Set(struct PlayState* play, const char* hud, const char* item, const char* format, ...)
    __attribute__((format(printf, 4, 5)));
void HUD_Image_Set(struct PlayState* play, const char* hud, const char* item, const char* texture);

void HUD_Item_Show(struct PlayState* play, const char* hud, const char* item, bool show);
void HUD_Item_SetPos(struct PlayState* play, const char* hud, const char* item, f32 x, f32 y);
void HUD_Item_SetScale(struct PlayState* play, const char* hud, const char* item, f32 scale); // text: its size (Text scale)
void HUD_Item_SetColor(struct PlayState* play, const char* hud, const char* item, u8 r, u8 g, u8 b, u8 a);
void HUD_Item_SetAlpha(struct PlayState* play, const char* hud, const char* item, u8 alpha);

void HUD_Show(struct PlayState* play, const char* hud, bool show); // the whole HUD
bool HUD_Open(struct PlayState* play, const char* hud);  // another HUD (the editor's New): load and show it
void HUD_Close(struct PlayState* play, const char* hud); // ... and away again

#endif
