#ifndef NMAT_H
#define NMAT_H

/*
 * .nmat: material overrides per submesh, written by the editor.
 *
 * The file sits next to the asset it belongs to:
 *   objects/flame/flame.nobj  ->  objects/flame/flame.nmat
 *   scenes/x/room.nmap        ->  scenes/x/room.nmat  (nmbIndex = room)
 *
 * Blender still owns the geometry and the textures; the .nmat only replaces
 * the parts of the material that were edited in the editor, so you can export
 * again from Blender without losing your edits.
 *
 * Format (little endian, the same as .nobj; the reader byteswaps on Wii):
 *
 *   char magic[4] = "NMAT"
 *   u32  version  = NMAT_VERSION
 *   u32  entryCount
 *   entry[entryCount]:
 *     version 4: u16 nmbIndex, u8 nameLen, char materialName[nameLen]
 *                (the material in that nmb's material table; one entry
 *                changes every submesh that uses the material)
 *     version 1-3: u16 nmbIndex, u16 meshIndex, u16 submeshIndex,
 *                u8 nameLen, char meshName[nameLen]
 *                (read as the material name "meshName#submesh", see below)
 *     u8  flags (NMAT_FLAG_*)
 *     COMMON: u8 prim[4], u8 env[4], u8 blendMode,
 *             3 x { f32 scaleX, scaleY, tileX, tileY, scrollX, scrollY },
 *             version 6+: u8 cullMode (MAT_CULL_*; older files: the back)
 *             version 7+: u8 texSegment[3] (0 or 8..15, see gfx.h)
 *             version 10+: u8 texGen[3] (MAT_TEXGEN_*; older files: the UVs)
 *     3DS:    u8 stageCount, stageCount x 22 bytes (same order as in .nmesh),
 *             u8 bufferColor[4]
 *     WII:    u8 stageCount, u8 kColors[4][4], u8 tevRegs[3][4],
 *             u8 kLink[4], u8 regLink[3]   (version 2+; see nWiiMaterial),
 *             stageCount x 23 bytes (nWiiTevStage, field by field;
 *             version 5+: 24 bytes, + u8 texSwap)
 *     TEX:    3 x { u8 kind (NMAT_TEX_*);  if REF:
 *                   v4:   u16 nmbIndex, u8 nameLen, char materialName[], u8 slot
 *                   v3:   u16 nmbIndex, u8 nameLen, char meshName[], u16 submesh, u8 slot }
 *             (version 3+: a slot uses the texture of another material in the
 *             same file, with that texture's own wrap and filter)
 *     EXTRA:  (version 8+, NMAT_FLAG_EXTRA) u8 count, count x texture, each as
 *             in the .nmb: u8 present, u16 w, u16 h, u8 repeatX, u8 repeatY,
 *             u8 blend, u32 size (= w*h*4), RGBA8 pixels (bottom row first).
 *             Textures for segments that no mesh draws itself (nMaterialSlot.extraTex).
 *     NAME:   (version 9+, NMAT_FLAG_NAME) u8 len, char codeName[len]: the name
 *             the game's code finds the material by (nMaterialSlot.codeName).
 *
 *   A material name "mesh#N" that is not in the table means "the material of
 *   submesh N of that mesh". Old .nmb files (version 1, no material table) name
 *   their materials that way, and old .nmat entries are read that way, so edits
 *   survive a new export from Blender.
 *
 *   Version 1 files are still read: they have no links, and K<n> follows
 *   3DS stage n.
 */

#include "gfx.h"
#include <stddef.h>

#define NMAT_VERSION 10

/* Texture slots in the .nmat (TEX block). */
#define NMAT_TEX_SLOTS 3
#define NMAT_TEX_KEEP 0 // the Blender texture
#define NMAT_TEX_NONE 1 // empty
#define NMAT_TEX_REF 2  // the texture of another material in the same file

typedef struct
{
    u8 kind;       // NMAT_TEX_*
    u16 nmb;       // REF: room / nmb index
    char name[64]; // REF: material name ("mesh#N" for old files)
    u8 slot;       // REF: texture slot 0-2 in that material
} NMatTexRef;

/* "objects/a/a.nobj" -> "objects/a/a.nmat" */
void NMat_PathFor(const char* assetPath, char* out, size_t outSize);

/* The material slot for a name in an .nmat: the table entry with that name,
 * or for "mesh#N" the material of submesh N of that mesh. NULL if none. */
nMaterialSlot* NMat_FindSlot(Nmb* nmb, const char* name);

/* Reads the .nmat (if it exists) and applies it to the materials. Returns
 * the number of materials that were changed, or -1 if the file does not
 * exist or is invalid. */
int NMat_ApplyFile(const char* fullPath, Nmb** nmbs, int nmbCount);

/* Wii material */
nWiiMaterial* NMat_AllocWii(void);
void NMat_FreeWii(nMaterial* mat);
/* True if the material's alpha comes from a stage colour under 255 (a colour
 * picked see-through in the Material editor, or set so by an actor this draw:
 * stageColors/stageColorMask as Object_GetTevStageColors gives them, or NULL).
 * An Opaque material like that is drawn with the transparent ones (engine.c),
 * so it blends over what is behind it and not over the background colour. */
bool NMat_SeeThrough(const nMaterial* mat, const nColor stageColors[], u8 stageColorMask);
void NMat_WiiStageDefault(nWiiTevStage* st);
void NMat_InitWiiDefault(nWiiMaterial* w);

/* Builds a native Wii material that gives the same result as the 3DS stages.
 * What GX cannot do directly (1-x operands, R/G/B operands on non-constants,
 * the combiner buffer, DOT3, ...) is approximated and described in
 * `warnings` (may be NULL). Returns the number of warnings. */
int NMat_ConvertToWii(const nMaterial* mat, nWiiMaterial* out, char* warnings, size_t warningsSize);

#ifdef __EDITOR__
/* Writes every material with nmatFlags != 0 (or picked textures). Returns the number of entries,
 * or -1 on error. With no entries the file is deleted (no overrides left). */
int NMat_SaveFile(const char* fullPath, Nmb** nmbs, int nmbCount);
#endif

#endif
