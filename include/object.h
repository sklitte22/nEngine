#ifndef OBJECT_H
#define OBJECT_H
#include "gfx.h"

typedef struct
{
    s16 id;
    const char* name;
    const char* filepath;
    u8 keep; // DEFINE_OBJECT_KEEP: never unloaded
} ObjectInfo;

#define DEFINE_OBJECT(enumValue, name) enumValue,
#define DEFINE_OBJECT_KEEP(enumValue, name) enumValue,
#define DEFINE_OBJECT_UNSET(enumValue) enumValue,
#define DEFINE_OBJECT_EMPTY(enumValue) enumValue,

typedef enum
{
#include "tables/object_table.h"
    OBJECT_ID_MAX
} ObjectID;

#define OBJECT_NONE (-1) // an actor's profile: no model (a logic-only actor), nothing is loaded

// free it
#undef DEFINE_OBJECT
#undef DEFINE_OBJECT_KEEP
#undef DEFINE_OBJECT_UNSET
#undef DEFINE_OBJECT_EMPTY

#define DEFINE_OBJECT(enumValue, name) #name,
#define DEFINE_OBJECT_KEEP(enumValue, name) #name,
#define DEFINE_OBJECT_UNSET(enumValue) #enumValue,
#define DEFINE_OBJECT_EMPTY(enumValue) #enumValue,

__attribute__((unused)) static const char* objectNames[] = {
#include "tables/object_table.h"
};

#undef DEFINE_OBJECT
#undef DEFINE_OBJECT_KEEP
#undef DEFINE_OBJECT_UNSET
#undef DEFINE_OBJECT_EMPTY

extern ObjectInfo gObjectTable[];

void Object_Load(s16 objectId);
void Object_Unload(s16 objectId);
/* every loaded object but the DEFINE_OBJECT_KEEP ones (a scene change) */
void Object_UnloadScene(void);
/* the GPU data, the textures (each once) and the memory of a set of NMBs that
 * share textures (one object, one map's rooms); the NMBs are gone after it */
void Nmb_FreeSet(Nmb** nmbs, int count);
nObject* Object_set(s16 objectId);
nObject* Object(s16 objectId);

void Object_DrawObjectFull(s16 objectId);
void DrawNMesh(nMesh* nmesh, nSkeleton* skel);
void Object_DrawObjectNmbMesh(s16 objectId, s16 nmbId, s16 meshId);
void Object_DrawObjectNmbFull(s16 objectId, s16 nmbId);
void Object_Draw(s16 objectId, s16 nmbId, s16 meshId);
void DrawFullNmb(Nmb* nmb);
void DrawNMeshFromNmb(Nmb* nmb, int idx);

// CODE ACTORS CAN USE TO MANIPULATE MODEL
void Object_InitSeperateTextures(nTex* tex, u8 flipS, u8 flipT);
void Object_ChangeMeshTexture(nMesh* mesh, u8 submeshId, u8 texSlot, nTex* texture);
void Object_ReplaceTevStageColor(u8 stage, nColor color);
/* Materials by name: the code name set in the Material editor ("eyes"), or else
 * the Blender name. Look it up once (Init) and keep the pointer; it holds while
 * the object is loaded:
 *
 *   this->eyes = Object_FindMaterial(OBJECT_LINK_CHILD, "eyes");      // Init
 *   Gfx_SetSegment(8, Material_GetExtra(this->eyes, blink));          // Draw; NULL = its own
 *
 * NULL (and a log line) if the object has no such material. */
nMaterialSlot* Object_FindMaterial(s16 objectId, const char* name);
/* The same in one call (looks the name up every time): */
nTex* Object_GetMaterialTexture(s16 objectId, const char* material, u8 slot); // texture slot 0-2
nTex* Object_GetMaterialExtra(s16 objectId, const char* material, u8 index);  // extra texture
// Forget the colors above (done after each actor's draw, so they do not leak into what is drawn next).
void Object_ClearTevStageColors(void);
// The render queue saves the colors with each queued draw and puts them back when it draws.
#define OBJECT_STAGE_COLORS 6
u8 Object_GetTevStageColors(nColor out[OBJECT_STAGE_COLORS]); // returns the mask of stages set
void Object_SetTevStageColors(const nColor colors[OBJECT_STAGE_COLORS], u8 mask);


bool Object_TextureSeenBefore(
    nObject* object,
    int currentNmb,
    int currentMesh,
    int currentSub,
    int currentTex,
    nTex* target);

void Object_FreeTexture(nTex* tex);
void Mesh_Unload(nMesh* mesh);
void Nmb_Unload(Nmb* nmb);

#endif