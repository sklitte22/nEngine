#ifndef GFX_H
#define GFX_H

#include "types.h"
#include <stddef.h>
#include "animation.h"
#include "actor.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>

#ifdef __3DS__
#include <tex3ds.h>
#endif

#ifdef __WII__
#include <gccore.h>
#endif

#ifdef __PC__
#include "raylib.h"
#endif

#define TRUE 1
#define FALSE 0

typedef enum
{
    TBM_NEAREST,
    TBM_LINEAR
} TXD_BLEND_MODE;

typedef enum
{
    TRM_REPEAT,
    TRM_MIRROR,
    TRM_CLAMP
} TXD_REPEAT_MODE;

typedef enum
{
    CC_0,
    CC_TEX0,
    CC_TEX1,
    CC_TEX2,
    CC_CLR0,
    CC_CLR1,
    CC_1,
    CC_TEX0a,
    CC_TEX1a,
    CC_TEX2a,
    CC_VTXa,
    CC_CLR0a,
    CC_CLR1a,
    CC_LIGHT,
    MAX
} ColorCominerModes;

typedef enum
{
    BLEND_MODE_OPAQUE,
    BLEND_MODE_TRANSPARENT,
    BLEND_MODE_CUTOUT
} AlphaBlendModes;

typedef struct
{
    u8 r;
    u8 g;
    u8 b;
    u8 a;
} nColor;

static inline u32 nColorToU32(nColor c, u8 rev)
{
    if (rev)
    {
        return ((u32)c.a << 24) |
               ((u32)c.b << 16) |
               ((u32)c.g << 8) |
               ((u32)c.r);
    }

    return ((u32)c.r << 24) |
           ((u32)c.g << 16) |
           ((u32)c.b << 8) |
           ((u32)c.a);
}

typedef struct
{
    const unsigned char* data;
    u16 width;
    u16 height;
    u8 format;
#ifdef __3DS__
    C3D_Tex gpu;
    void* convertedData; // Pekeren til minneallokert teksturdata for Wii
    u16 w;
    u16 h;
#endif

#ifdef __WII__
    GXTexObj gpu;
    void* convertedData; // Pekeren til minneallokert teksturdata for Wii
#endif

#ifdef __PC__
    Texture2D gpu;
#endif
    u8 uploaded;
    u8 blendMode;
    u8 repeatX, repeatY;
} nTex;

typedef struct
{
    u8 srcA;
    u8 srcB;
    u8 srcC;
    u8 srcA_alpha;
    u8 srcB_alpha;
    u8 srcC_alpha;

    u8 modeA;
    u8 modeB;
    u8 modeC;
    u8 modeA_alpha;
    u8 modeB_alpha;
    u8 modeC_alpha;

    u8 func;
    u8 func_alpha;

    u8 scale;
    u8 scale_alpha;

    u8 saveToBuffer; // NMAT_BUF_* bits (stages 0-3 only on 3DS hardware)
    u8 overrideConstant;
    nColor constant;
} nTevStage;

/* ---------------------------------------------------------------------------
 * Materials per platform
 *
 * 3DS / PC: nMaterial.stages[] (citro3d GPU_* enums, max 6 stages).
 * Wii:      nMaterial.wii (native GX TEV, max 16 stages). NULL = Wii uses the
 *           automatic translation of the 3DS stages.
 *
 * Both can be overridden per submesh through an .nmat file next to the
 * .nobj/.nmap (see nmat.h).
 * ------------------------------------------------------------------------- */

#define NMAT_3DS_MAX_STAGES 6
#define NMAT_WII_MAX_STAGES 16
#define NMAT_WII_KCOLORS 4
#define NMAT_WII_TEVREGS 3

/* saveToBuffer bits: write the output of this stage to the combiner buffer. */
#define NMAT_BUF_RGB 0x01
#define NMAT_BUF_ALPHA 0x02

/* GX values, the same numbers as in libogc gx.h (checked with
 * _Static_assert in nwii.h), so the editor and PC can use them without
 * libogc. */
enum
{
    NWII_CC_CPREV = 0,
    NWII_CC_APREV = 1,
    NWII_CC_C0 = 2,
    NWII_CC_A0 = 3,
    NWII_CC_C1 = 4,
    NWII_CC_A1 = 5,
    NWII_CC_C2 = 6,
    NWII_CC_A2 = 7,
    NWII_CC_TEXC = 8,
    NWII_CC_TEXA = 9,
    NWII_CC_RASC = 10,
    NWII_CC_RASA = 11,
    NWII_CC_ONE = 12,
    NWII_CC_HALF = 13,
    NWII_CC_KONST = 14,
    NWII_CC_ZERO = 15,
};

enum
{
    NWII_CA_APREV = 0,
    NWII_CA_A0 = 1,
    NWII_CA_A1 = 2,
    NWII_CA_A2 = 3,
    NWII_CA_TEXA = 4,
    NWII_CA_RASA = 5,
    NWII_CA_KONST = 6,
    NWII_CA_ZERO = 7,
};

enum
{
    NWII_TEV_ADD = 0,
    NWII_TEV_SUB = 1,
    NWII_TEV_COMP_R8_GT = 8,
    NWII_TEV_COMP_R8_EQ = 9,
    NWII_TEV_COMP_GR16_GT = 10,
    NWII_TEV_COMP_GR16_EQ = 11,
    NWII_TEV_COMP_BGR24_GT = 12,
    NWII_TEV_COMP_BGR24_EQ = 13,
    NWII_TEV_COMP_RGB8_GT = 14, // A8_GT for alpha
    NWII_TEV_COMP_RGB8_EQ = 15, // A8_EQ for alpha
};

enum
{
    NWII_TB_ZERO = 0,
    NWII_TB_ADDHALF = 1,
    NWII_TB_SUBHALF = 2,
};

enum
{
    NWII_CS_SCALE_1 = 0,
    NWII_CS_SCALE_2 = 1,
    NWII_CS_SCALE_4 = 2,
    NWII_CS_DIVIDE_2 = 3,
};

enum
{
    NWII_TEVPREV = 0,
    NWII_TEVREG0 = 1,
    NWII_TEVREG1 = 2,
    NWII_TEVREG2 = 3,
};

/* Raster channel per stage. */
enum
{
    NWII_CHAN_VERTEX = 0, // GX_COLOR0A0: vertex color
    NWII_CHAN_LIGHT = 1,  // GX_COLOR1A1: lighting
    NWII_CHAN_NULL = 0xFF,
};

/* Texture swap per stage (GX swap tables 0-3): TEXA can read a color channel,
 * so a texture without alpha (black background) can still give alpha.
 * TEXC stays the texture's own color. */
enum
{
    NWII_TEXSWAP_RGBA = 0,   // normal: TEXA = alpha
    NWII_TEXSWAP_A_RED = 1,  // TEXA = red   (grayscale/black-background textures)
    NWII_TEXSWAP_A_GREEN = 2,
    NWII_TEXSWAP_A_BLUE = 3,
    NWII_TEXSWAP_COUNT
};

#define NWII_TEXCOORD_NULL 0xFF
#define NWII_TEXMAP_NULL 0xFF

/* KCSEL/KASEL use the raw GX values:
 * 0x00-0x07 = 1, 7/8, 3/4, 5/8, 1/2, 3/8, 1/4, 1/8
 * 0x0C-0x0F = K0-K3 RGB (KCSEL only)
 * 0x10-0x13 = K0-K3 R, 0x14-0x17 = G, 0x18-0x1B = B, 0x1C-0x1F = A */
#define NWII_KSEL_1 0x00
#define NWII_KCSEL_K(n) (0x0C + (n))
#define NWII_KSEL_K_R(n) (0x10 + (n))
#define NWII_KSEL_K_G(n) (0x14 + (n))
#define NWII_KSEL_K_B(n) (0x18 + (n))
#define NWII_KSEL_K_A(n) (0x1C + (n))

typedef struct
{
    u8 texCoord; // 0-2 or NWII_TEXCOORD_NULL (texCoord n uses texCoords[n] scale/scroll)
    u8 texMap;   // 0-2 or NWII_TEXMAP_NULL (texture slot)
    u8 channel;  // NWII_CHAN_*

    u8 colorIn[4]; // a, b, c, d: NWII_CC_*
    u8 colorOp;    // NWII_TEV_*
    u8 colorBias;  // NWII_TB_*
    u8 colorScale; // NWII_CS_*
    u8 colorClamp;
    u8 colorDest; // NWII_TEVPREV / REG0-2

    u8 alphaIn[4]; // a, b, c, d: NWII_CA_*
    u8 alphaOp;
    u8 alphaBias;
    u8 alphaScale;
    u8 alphaClamp;
    u8 alphaDest;

    u8 kColorSel;
    u8 kAlphaSel;

    u8 texSwap; // NWII_TEXSWAP_*: which texture channel TEXA reads (GX swap table)
} nWiiTevStage;

typedef struct
{
    u8 stageCount; // 1-16
    nColor kColors[NMAT_WII_KCOLORS];
    nColor tevRegs[NMAT_WII_TEVREGS]; // initial values of C0/C1/C2
    // Actor colors: which 3DS stage's Object_ReplaceTevStageColor() replaces this
    // register. NWII_LINK_NONE or NWII_LINK_STAGE(3DS stage).
    u8 kLink[NMAT_WII_KCOLORS];
    u8 regLink[NMAT_WII_TEVREGS];
    nWiiTevStage stages[NMAT_WII_MAX_STAGES];
} nWiiMaterial;

#define NWII_LINK_NONE 0
#define NWII_LINK_STAGE(stage) ((u8)((stage) + 1))

/* nMaterial.cullMode: which side of a triangle is not drawn. A triangle's front
 * is the side its vertices go counter-clockwise on (Blender's normal side). */
#define MAT_CULL_BACK 0  // one-sided: the back is hidden (the default)
#define MAT_CULL_NONE 1  // both sides drawn (leaves, cloth, thin walls)
#define MAT_CULL_FRONT 2 // only the back drawn (e.g. a sky or room seen from inside)

// nMaterial.texGen: where a texture slot's coordinates come from
#define MAT_TEXGEN_UV 0     // the model's UVs (the default)
#define MAT_TEXGEN_SPHERE 1 // the way the surface faces the camera, no UVs (N64: G_TEXTURE_GEN):
                            // the middle of the texture faces the camera, its top faces up. For
                            // shine and metal; the texture is a picture of a shaded ball.


/* Texture segments: a material's texture slot can say
 * "segment 8" instead of a fixed texture (editor: Material > Texture n > Source).
 * What is drawn there is set while the game runs:
 *
 *   actor draw:  Gfx_SetSegment(8, sEyeTex[this->eyeIndex]);   // this actor only
 *                Object_DrawObjectNmbFull(...);
 *   scene:       Scene_SetSegment(8, waterTex);                 // until changed (scene.h)
 *
 * A segment nobody set draws the material's own texture. Each draw keeps the
 * segments it was given, so two actors with the same model can blink apart. */
#define GFX_SEGMENT_FIRST 8
#define GFX_SEGMENT_COUNT 8 // segments 8..15

void Gfx_SetSegment(u8 segment, nTex* tex); // NULL: back to the material's texture
void Gfx_ClearSegments(void);                       // done before every actor's draw
nTex* Gfx_GetSegment(u8 segment);
void Platform_Tex_EnsureUploaded(nTex* tex); // a texture no mesh used yet

/* nMaterial.nmatFlags: which parts come from (or are saved to) the .nmat. */
#define NMAT_FLAG_COMMON 0x01
#define NMAT_FLAG_3DS 0x02
#define NMAT_FLAG_WII 0x04
#define NMAT_FLAG_TEX 0x08 // textures taken from other submeshes in the same file
#define NMAT_FLAG_EXTRA 0x10 // extra textures stored in the .nmat (nMaterialSlot.extraTex)
#define NMAT_FLAG_NAME 0x20  // the material's code name (nMaterialSlot.codeName)

typedef struct
{
    f32 scaleX;
    f32 scaleY;

    f32 tileX;
    f32 tileY;

    f32 scrollX;
    f32 scrollY;
} TexCoord;

typedef struct
{
    u8 tevStages;
    u8 a;
    u8 b;
    u8 c;
    u8 d;
    u8 a2;
    u8 b2;
    u8 c2;
    u8 d2;
    u8 aa;
    u8 ba;
    u8 ca;
    u8 da;
    u8 aa2;
    u8 ba2;
    u8 ca2;
    u8 da2;
    u8 useVtxColor;
    f32 multiply;
    u8 scale;
    nTex* textures[4];
    nColor colPrim;
    nColor colEnv;
    u8 blendMode;
    nTevStage stages[NMAT_3DS_MAX_STAGES];
    TexCoord texCoords[3];
    nColor bufferColor; // initial value of the 3DS combiner buffer
    nWiiMaterial* wii;  // NULL = automatic translation from stages[]
    u8 nmatFlags;       // NMAT_FLAG_*
    u8 cullMode;        // MAT_CULL_*: which side is hidden (0 = the back)
    u8 texSegment[3];   // per texture slot: 0 = its own texture, 8..15 = that segment (Gfx_SetSegment)
    u8 texGen[3];       // per texture slot: MAT_TEXGEN_*
    u32 scrollFrame;    // gGfxFrame of the last texture scroll step (a shared material scrolls once per frame)
} nMaterial;

/* The side to hide for this material with the model matrix of the draw
 * (gCurrentModelMatrix): a mirrored model (negative scale) swaps the sides. */
u8 Material_CullFor(const nMaterial* mat);

/* Counts drawn frames: a material used by several submeshes scrolls its
 * textures only once per frame. Each platform's main loop increments it. */
extern u32 gGfxFrame;

#define NMAT_NAME_LEN 48
#define NMAT_MAX_EXTRA 32 // extra textures per material
#define NMAT_CODE_NAME_LEN 32

/* One material of an .nmb. Submeshes point to these, so a material that is
 * used by many submeshes (e.g. "hand") is stored, edited and saved once. */
typedef struct nMaterialSlot
{
    char name[NMAT_NAME_LEN]; // the Blender material's name (.nmat entries match by it)
    /* The name the game's code uses for it ("eyes"), set in the Material editor and
     * stored in the .nmat, so renaming the material in Blender does not break code.
     * Empty: not set (the Blender name still works). See Object_FindMaterial. */
    char codeName[NMAT_CODE_NAME_LEN];
    nMaterial mat;
#ifdef __EDITOR__
    nMaterial blenderMat; // the material as it came from the Blender export (for "reset")
#endif
    u16 users; // submeshes that use it
    /* Extra textures that no mesh draws by itself (eyes open/half/closed, water
     * frames, ...), added in the Material editor and stored in the .nmat. The
     * game hands one to a segment: Object_GetMaterialExtra / Scene_GetMaterialExtra.
     * Owned by the slot, freed with the nmb. */
    nTex** extraTex;
    u8 extraCount;
} nMaterialSlot;

/* Replaces the slot's extra textures with `tex` (the slot takes them over and
 * frees the old ones). count 0 removes them all. */
void Nmb_SetMaterialExtras(nMaterialSlot* slot, nTex** tex, int count);


#pragma pack(push, 1)
typedef struct nVtx
{
    f32 x, y, z;
    f32 nx, ny, nz;
    f32 s, t;
    u32 rgba;
} nVtx;

typedef struct nVtxSkinned
{
    nVtx vtx;
    u8 bones[4];
    u8 weights[4];
} nVtxSkinned;
#pragma pack(pop)

typedef struct
{
    void* vertices;
    u8 skinned;
    u16 vertex_count;
    u16* indices;
    u16 index_count;
    int material_id;

    u16 bone_count;
    u16* bone_palette;

#ifdef __WII__
    nVtx* skinned_vertices; // static meshes: the GX vertex array (skinned ones use a per-frame arena)
    void* displayList;      // the indices as a GX display list, built on first draw
    u32 displayListSize;
#endif

#ifdef __3DS__
    void* gpu_vertices;
    void* gpu_indices;
#endif

#ifdef __PC__
    Model gpu_model;
#endif
    u8 is_initialized;
    u8 stream;           // its vertices change (Platform_SubMesh_Stream): no display list
    nMaterial* material; // = &nmb->materials[material_id].mat (shared with the other users)

    f32 center[3];   // bounding box center of the vertices (render queue sorting), set on first use
    u8 centerReady;
} nSubMesh;

typedef struct
{
    int32_t parent;
    nMtx inverseBind;
    nMtx bindLocal;
    nMtx local;
    nMtx world;
} nBone;

typedef struct nSkeleton
{
    nBone* bones;
    u16 bone_count;
} nSkeleton;

typedef struct
{
    char name[64];
    nSubMesh* submeshes;
    u16 submesh_count;
    nSkeleton* skel;
} nMesh;

typedef struct nMatrix
{
    f32 m0, m4, m8, m12;
    f32 m1, m5, m9, m13;
    f32 m2, m6, m10, m14;
    f32 m3, m7, m11, m15;
} nMatrix;

typedef struct Nmb
{
    nSkeleton* skel;
    nMesh** mesh;
    int meshCount;
    nMaterialSlot* materials; // the material table (version 2 files; version 1 gets one per submesh)
    u16 materialCount;
} Nmb;

typedef struct
{
    char magic[5];
    uint32_t count;
    char name[64];
    Nmb** nmb; // an array of Nmb pointers
    int nmbCount;
} nObject;

typedef struct
{
    f32 time;
    f32 duration;
    u16 bone_count;
    nMtx* poses;
} nAnimation;

#define VTX(x, y, z, nx, ny, nz, s, t, rgba) { x, y, z, nx, ny, nz, s, t, rgba }

#define VTX_SKINNED(x, y, z, nx, ny, nz, s, t, rgba, b0, b1, b2, b3, w0, w1, w2, w3) \
    {                                                                                \
        VTX(x, y, z, nx, ny, nz, s, t, rgba), { b0, b1, b2, b3 },                    \
        {                                                                            \
            w0, w1, w2, w3                                                           \
        }                                                                            \
    }

typedef struct
{
    float x;
    float y;
    float width;
    float height;
    nTex* texture;
} HudElement;

#pragma pack(push, 1)
typedef struct
{
    f32 x, y, z;
    f32 nx, ny, nz;
    f32 s, t;
    f32 r, g, b, a;
} GpuVtx3ds;

typedef struct GpuVtxSkinned3ds
{
    GpuVtx3ds vtx;
    u8 bones[4];
    u8 weights[4];
} GpuVtxSkinned3ds;
#pragma pack(pop)

#define MAX_TEXTURES 256
typedef struct
{
    nTex* textures[MAX_TEXTURES];
    int count;
} nTexTable;

#define MAX_SKINNED_VERTICES 4096
#define DEG_TO_RAD(x) ((x) * (M_PI / 180.0f))
#define RAD_TO_DEG(x) ((x) * (180.0f / M_PI))

void Mesh_UploadToGPU(nMesh* mesh);
void Mesh_Draw(nMesh* mesh);

void Platform_SubMesh_Draw(nSubMesh* mesh, nMaterial* mat, nSkeleton* skel);
void Platform_SubMesh_Init(nSubMesh* mesh);
/* For a mesh with changing vertices (stream = 1; Init with room for the most):
 * its first vertexCount vertices (place and color) to the GPU again, before the draw. */
void Platform_SubMesh_Stream(nSubMesh* mesh, int vertexCount);

void Mesh_DrawTransparent(nMesh* mesh);
void Mesh_DrawOpaque(nMesh* mesh);

void Mesh_Rendering();
#ifdef __WII__
// End of a frame, after its GX_DrawDone: the per-frame skinning arena can be reused.
void Wii_FrameDone(void);
#endif
// Where the camera is, for sorting transparent submeshes back to front (call before Mesh_Rendering).
void Mesh_SetSortCamera(f32 x, f32 y, f32 z);
void Mesh_ResetOrder();

void DrawString(const char* str, float startX, float startY, float scale, u8 r, u8 g, u8 b, u8 a);
void Debug_Text(float x, float y, float r, float g, float b, const char* format, ...);
// Shown even while debug text is off (BTN_R), for the frame rate line.
void Debug_TextAlways(float x, float y, float r, float g, float b, const char* format, ...);
extern bool gDebugTextOn;
void Debug_Log(const char* format, ...);
// A missing or broken asset, or code asking for one that is not there: logged
// once per different message, and shown in red for a while in debug builds.
void Debug_Error(const char* format, ...) __attribute__((format(printf, 1, 2)));
int Debug_ErrorCount(void); // different errors since the start
void Debug_ErrorsDraw(void); // Hud_Draw: the red lines, under the debug text

#ifdef __WII__
void UI_BeginTextured(GXTexObj* tex);
void UI_DrawTexturedSquare(f32 x, f32 y, f32 w, f32 h, f32 u1, f32 v1, f32 u2, f32 v2, u8 r, u8 g, u8 b, u8 a);
void Wii_SceneMatrix();
#endif

#ifdef __3DS__
void Platform_DrawInit(void);
void Platform_DrawExit(void);
void HUD_DrawQuad(nTex* tex, float x, float y, float width, float height);
void HUD_Begin(void);
void HUD_FlushQuads(void);
void Load_RawTex(nTex* nTex, bool flipS, bool flipT);
void HUD_DrawQuadUV(nTex* tex, f32 x, f32 y, f32 width, f32 height, f32 u1, f32 v1, f32 u2, f32 v2, u8 r, u8 g, u8 b, u8 a);
/* HUD_DrawQuadUV calls between these are one draw call: the same texture and
 * TEV setup for all of them (text in one color). Nothing else draws in between. */
void HUD_BatchBegin(void);
void HUD_BatchEnd(void);
void Hud_BeginTexture(nTex* tex);
void n3ds_Hud_TevSetColor(u8 stage, u8 r, u8 g, u8 b, u8 a);
#endif

extern f32 gDeltaTime;
/* Moves the texture scroll of a material once per frame, even when many
   submeshes share the material. */
static inline void NMat_StepScroll(nMaterial* mat)
{
    if (mat->scrollFrame == gGfxFrame + 1u)
        return;
    mat->scrollFrame = gGfxFrame + 1u; // +1: a new material (0) still scrolls on frame 0
    for (int i = 0; i < 3; i++)
    {
        mat->texCoords[i].tileX += mat->texCoords[i].scrollX * gDeltaTime;
        mat->texCoords[i].tileY += mat->texCoords[i].scrollY * gDeltaTime;
    }
}

#if defined(__PC__) || defined(__EDITOR__)
void PC_HUD_DrawQuadUV(nTex* tex, f32 x, f32 y, f32 width, f32 height, f32 u1, f32 v1, f32 u2, f32 v2, u8 r, u8 g, u8 b, u8 a);
void PC_HUD_DrawQuadUVFlip(nTex* tex, f32 x, f32 y, f32 width, f32 height, f32 u1, f32 v1, f32 u2, f32 v2, u8 r, u8 g, u8 b, u8 a);
void PC_Debug_Bone(nSkeleton* skel);
void PC_Set_Matrix_vec(Vector3 pos, Vector3 rot, Vector3 scl);
void PC_Set_Matrix_Vec_ScaleSep(Vector3 pos, Vector3 rot, float scl);
extern Shader shader0;
extern f32 gDeltaTime;

#endif


void Skeleton_Init(nSkeleton* skel);

void Skeleton_UpdateWorld(nSkeleton* skel, u8 mask);
void Skeleton_RotateTest(nSkeleton* skel, int boneIndex, f32 angle);
void Skeleton_Init(nSkeleton* skel);
void Skeleton_SetupBindPose(nSkeleton* skel);

void AnimPlayer_Evaluate(nSkeleton* skel, AnimClip* clip, float time, int maskRootBone);

void Platform_Tex_Init(nTex* tex, u8 flipX, u8 flipY);

f32 Platform_GetDeltaTime(void);

const char* Engine_GetAssetPath(const char* relative_path);
#ifdef __PC__
/* the game project's assets folder (PC and editor); default: the makefile's GAME */
void Engine_SetAssetDir(const char* dir);
#endif
Nmb* LoadNmbFromFile(FILE* file);
Nmb* loadfile(FILE* file);

nObject* LoadNObject(const char* filename_relative);

extern nMatrix gCurrentModelMatrix;
void Nmb_UploadToGPU(Nmb* nmb);
typedef struct NmbTexCache NmbTexCache;
nMesh* LoadNMesh(FILE* file, Nmb* nmb, u32 version, long tex_origin_offset, NmbTexCache* cache);
nMaterialSlot* Nmb_AddMaterialSlot(Nmb* nmb);

/* The material in `nmbs` with this code name (Material editor), or else this
 * Blender name. NULL if none. */
nMaterialSlot* Nmb_FindMaterial(Nmb** nmbs, int count, const char* name);

/* For a material found once (Object_FindMaterial / Scene_FindMaterial in Init):
 *   Material_GetExtra(m, 1)    extra texture 1 (Material editor > Extra textures)
 *   Material_GetTexture(m, 0)  its texture slot 0-2
 * Both NULL if m is NULL or the number is out of range. */
nTex* Material_GetExtra(const nMaterialSlot* m, u8 index);
nTex* Material_GetTexture(const nMaterialSlot* m, u8 slot);
/* The material slot of a submesh, or NULL. */
nMaterialSlot* Nmb_SlotOf(Nmb* nmb, const nSubMesh* sub);

void Mesh_FreeGPU(nSubMesh* mesh);

void Platform_EnableDepthWrite(u8 state);

#endif