#ifndef TEXTURE_TABLE_H
#define TEXTURE_TABLE_H

#include "gfx.h"

/* Every texture in assets/textures, compiled in by tex2c.py and found by name:
 * the path under assets/textures without extension, e.g. "test/bow_icon". */

typedef struct
{
    const char* name;
    nTex* tex;
} TextureTableEntry;

/* A sprite of an atlas (the editor's Atlas Editor): a named part of an image. */
typedef struct
{
    const char* name; // "<image>:<sprite>", e.g. "hud/hearts:half"
    s16 x, y, w, h;   // its pixels in the image
} SpriteTableEntry;

/* The texture, ready to draw (sent to the GPU the first time), or NULL. */
nTex* Texture_Find(const char* name);

/* An atlas sprite ("hud/hearts:half"): its image (as Texture_Find) and its
 * pixels (x, y, w, h); NULL if there is no such sprite. */
nTex* Sprite_Find(const char* name, s16 rect[4]);

int Texture_Count(void);
const char* Texture_NameAt(int index);

#endif
