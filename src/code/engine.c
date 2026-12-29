#include <string.h>
#include "sky.h"
#include "effect_quads.h"
#include "fog.h"
#include "nmat.h"
#include "gfx.h"
#include "matrix.h"
#include "object.h"

/* The game's name (project.json), from the makefile: its folder on the SD
 * card (sd:/3ds/<name>/, sd:/apps/<name>/). */
#ifndef NENGINE_APP_NAME
#define NENGINE_APP_NAME "nengine"
#endif
#include <math.h>

#ifdef __3DS__
#include <citro3d.h>
#include <malloc.h>
#include <string.h>
#endif
#ifdef __WII__
#include <ogc/cache.h> // For DCFlushRange
#include <gccore.h>
#include <sys/stat.h>
#endif
#ifdef __PC__
#include <raylib.h>
#include "rlgl.h"
#endif

nMatrix gCurrentModelMatrix;

#ifdef __PC__
#ifndef NENGINE_ASSET_DIR
#define NENGINE_ASSET_DIR "../../assets/"
#endif
static char sPcAssetDir[512] = NENGINE_ASSET_DIR;

void Engine_SetAssetDir(const char* dir)
{
    size_t n = strlen(dir);
    snprintf(sPcAssetDir, sizeof(sPcAssetDir), "%s%s", dir, (n && dir[n - 1] == '/') ? "" : "/");
}
#endif

const char* Engine_GetAssetPath(const char* relative_path)
{
    static char full_path[512];

#ifdef __3DS__
    snprintf(full_path, sizeof(full_path), "romfs:/%s", relative_path);
#endif

#ifdef __WII__
    // Chosen at run time, so one boot.dol works on both: a real Wii (Homebrew
    // Channel, assets in sd:/apps/<game name>/assets) and Dolphin (assets at
    // the root of its virtual SD card).
    static const char* sWiiAssetRoot = NULL;
    if (sWiiAssetRoot == NULL)
    {
        struct stat st;
        sWiiAssetRoot = (stat("sd:/apps/" NENGINE_APP_NAME "/assets", &st) == 0) ? "sd:/apps/" NENGINE_APP_NAME "/assets/" : "sd:/";
    }
    snprintf(full_path, sizeof(full_path), "%s%s", sWiiAssetRoot, relative_path);
#endif

#ifdef __PC__
    // the game project's assets folder (the makefile's GAME), or one set at run
    // time (Engine_SetAssetDir: the editor opening a project)
    snprintf(full_path, sizeof(full_path), "%s%s", sPcAssetDir, relative_path);
#endif

    return full_path;
}

void Mesh_UploadToGPU(nMesh* mesh)
{
    for (int i = 0; i < mesh->submesh_count; i++)
    {
        Platform_SubMesh_Init(&mesh->submeshes[i]);
    }
    if (mesh->skel != NULL)
    {
        Skeleton_Init(mesh->skel);
    }
}

/*
 * Render queue (Mesh_Draw puts submeshes here, Mesh_Rendering draws them).
 *
 * Done the way most engines do it (render queues: opaque first, see-through
 * last), and the same on Wii, 3DS and PC:
 *   1. opaque      - depth write on, in the order queued
 *   2. cutout      - alpha test, depth write on (no sorting needed: no blending)
 *   3. transparent - depth write off, sorted back to front by the distance from
 *                    the camera to the submesh's center, so what is behind is
 *                    blended first. Each draw keeps its depth test, so opaque
 *                    things in front still hide it.
 * Sorting is per submesh, not per triangle: two transparent parts that cut
 * through each other can still be wrong (every engine has that; split the mesh
 * or use cutout for those).
 *
 * Each queued draw keeps its model matrix and the actor's
 * Object_ReplaceTevStageColor() colors, because it is drawn after the actor's
 * draw function has returned.
 */
#define MAX_RENDER_ITEMS 1024
typedef struct
{
    nMesh* mesh;
    int submesh_index;
    f32 sortDistance; // squared distance camera -> submesh center (transparent)
    Vec3f center;     // submesh center in world space
    nMatrix modelMatrix;
    nColor stageColors[OBJECT_STAGE_COLORS];
    u8 stageColorMask;
    u8 segSet; // its texture segments: an entry of sSegSets (0: none set)
} RenderItem;

typedef struct nMeshOrder
{
    RenderItem opaque[MAX_RENDER_ITEMS];
    u32 opaqueCount;

    RenderItem cutout[MAX_RENDER_ITEMS];
    u32 cutOutCount;

    RenderItem transparent[MAX_RENDER_ITEMS];
    u32 transparentCount;
} nMeshOrder;

nMeshOrder meshOrder;
static Vec3f sSortEye;

/* ---- texture segments (gfx.h) ----
 * The segments set now, and the sets that queued draws took along: draws with
 * the same segments share one set, so a draw keeps only a number (Wii/3DS memory). */
#define MAX_SEG_SETS 128
static nTex* sSegCurrent[GFX_SEGMENT_COUNT];
static bool sSegAny;      // a segment is set now
static bool sSegChanged;  // changed since the last set was made
static u8 sSegCurrentSet; // the set the current segments are in
static nTex* sSegSets[MAX_SEG_SETS][GFX_SEGMENT_COUNT]; // set 0: none
static u32 sSegSetCount = 1;

void Gfx_SetSegment(u8 segment, nTex* tex)
{
    if (segment < GFX_SEGMENT_FIRST || segment >= GFX_SEGMENT_FIRST + GFX_SEGMENT_COUNT)
    {
        return;
    }
    if (tex)
    {
        Platform_Tex_EnsureUploaded(tex);
    }
    sSegCurrent[segment - GFX_SEGMENT_FIRST] = tex;
    sSegChanged = true;
    sSegAny = false;
    for (int i = 0; i < GFX_SEGMENT_COUNT; i++)
    {
        sSegAny |= sSegCurrent[i] != NULL;
    }
}

nTex* Gfx_GetSegment(u8 segment)
{
    if (segment < GFX_SEGMENT_FIRST || segment >= GFX_SEGMENT_FIRST + GFX_SEGMENT_COUNT)
    {
        return NULL;
    }
    return sSegCurrent[segment - GFX_SEGMENT_FIRST];
}

void Gfx_ClearSegments(void)
{
    memset(sSegCurrent, 0, sizeof(sSegCurrent));
    sSegAny = false;
    sSegChanged = false;
    sSegCurrentSet = 0;
}

// the set a draw queued now takes along
static u8 Gfx_SegmentSetForDraw(void)
{
    if (!sSegAny)
    {
        return 0;
    }
    if (sSegChanged || sSegCurrentSet == 0)
    {
        if (sSegSetCount >= MAX_SEG_SETS)
        {
            return sSegCurrentSet; // full (a very busy frame): the last set
        }
        memcpy(sSegSets[sSegSetCount], sSegCurrent, sizeof(sSegCurrent));
        sSegCurrentSet = (u8)sSegSetCount++;
        sSegChanged = false;
    }
    return sSegCurrentSet;
}

void Mesh_ResetOrder(void)
{
    meshOrder.opaqueCount = 0;
    meshOrder.cutOutCount = 0;
    meshOrder.transparentCount = 0;
    EffectQuads_Reset();
    sSegSetCount = 1; // the sets of the last frame are drawn
    sSegCurrentSet = 0;
    sSegChanged = sSegAny;
}

void Mesh_SetSortCamera(f32 x, f32 y, f32 z)
{
    sSortEye.x = x;
    sSortEye.y = y;
    sSortEye.z = z;
}

void Platform_EnableDepthWrite(u8 state)
{
#ifdef __PC__
    if (state)
    {
        rlEnableDepthMask();
    }
    else
    {
        rlDisableDepthMask();
    }
#endif

#ifdef __WII__
    // depth test stays on: only the depth write changes
    GX_SetZMode(GX_ENABLE, GX_LEQUAL, state ? GX_TRUE : GX_FALSE);
#endif

#ifdef __3DS__
    // depth test stays on: only the depth write changes (GPU_WRITE_ALL / GPU_WRITE_COLOR)
    C3D_DepthTest(true, GPU_GREATER, state ? GPU_WRITE_ALL : GPU_WRITE_COLOR);
#endif
}

void Mesh_DrawNmb(Nmb* model)
{
    for (int i = 0; i < model->meshCount; i++)
    {
        nMesh* mesh = model->mesh[i];
    }
}

static void Mesh_DrawItem(RenderItem* item)
{
    nSubMesh* sub = &item->mesh->submeshes[item->submesh_index];

    gCurrentModelMatrix = item->modelMatrix;
    Platform_SetCurrentMatrix(&item->modelMatrix);
    Object_SetTevStageColors(item->stageColors, item->stageColorMask);

    // texture segments: the slot draws the segment's texture for this draw only
    // (the material is shared: it gets its own texture back right after)
    nMaterial* mat = sub->material;
    nTex* own[3] = { NULL, NULL, NULL };
    bool swapped = false;
    if (item->segSet != 0)
    {
        for (int t = 0; t < 3; t++)
        {
            u8 seg = mat->texSegment[t];
            if (seg >= GFX_SEGMENT_FIRST && seg < GFX_SEGMENT_FIRST + GFX_SEGMENT_COUNT)
            {
                nTex* tex = sSegSets[item->segSet][seg - GFX_SEGMENT_FIRST];
                if (tex)
                {
                    own[t] = mat->textures[t];
                    mat->textures[t] = tex;
                    swapped = true;
                }
            }
        }
    }

    Platform_SubMesh_Draw(sub, mat, item->mesh->skel);

    if (swapped)
    {
        for (int t = 0; t < 3; t++)
        {
            if (own[t])
            {
                mat->textures[t] = own[t];
            }
        }
    }
}

/* Insertion sort, farthest first. Stable, so equal distances keep the order
 * they were queued in, and fast for the small lists games have. */
static void Mesh_SortBackToFront(RenderItem* items, u32 count)
{
    for (u32 i = 1; i < count; i++)
    {
        RenderItem tmp = items[i];
        s32 j = (s32)i - 1;
        while (j >= 0 && items[j].sortDistance < tmp.sortDistance)
        {
            items[j + 1] = items[j];
            j--;
        }
        items[j + 1] = tmp;
    }
}

void Mesh_Rendering(void)
{
    // --- OPAQUE --- (the env's fog on the world, off for sky and what comes after)
    Fog_Enable(true);
    Platform_EnableDepthWrite(true);
    for (u32 i = 0; i < meshOrder.opaqueCount; i++)
    {
        Mesh_DrawItem(&meshOrder.opaque[i]);
    }

    // --- CUTOUT ---
    for (u32 i = 0; i < meshOrder.cutOutCount; i++)
    {
        Mesh_DrawItem(&meshOrder.cutout[i]);
    }

    // --- SKY: only where nothing was drawn, and before what blends over it ---
    Fog_Enable(false);
    Sky_Render();
    Fog_Enable(true);

    // --- TRANSPARENT: back to front ---
    for (u32 i = 0; i < meshOrder.transparentCount; i++)
    {
        RenderItem* item = &meshOrder.transparent[i];
        f32 dx = item->center.x - sSortEye.x;
        f32 dy = item->center.y - sSortEye.y;
        f32 dz = item->center.z - sSortEye.z;
        item->sortDistance = dx * dx + dy * dy + dz * dz;
    }
    Mesh_SortBackToFront(meshOrder.transparent, meshOrder.transparentCount);

    Platform_EnableDepthWrite(false);
    for (u32 i = 0; i < meshOrder.transparentCount; i++)
    {
        Mesh_DrawItem(&meshOrder.transparent[i]);
    }
    Fog_Enable(false);
    EffectQuads_Render(); // trails and the like (effect_quads.h), over the rest
    Platform_EnableDepthWrite(true);

    Object_ClearTevStageColors();
}

/* The middle of a submesh's vertices (bounding box center), worked out once. */
static Vec3f SubMesh_LocalCenter(nSubMesh* sub)
{
    if (!sub->centerReady)
    {
        f32 mn[3] = { 1e30f, 1e30f, 1e30f };
        f32 mx[3] = { -1e30f, -1e30f, -1e30f };
        const nVtxSkinned* v = (const nVtxSkinned*)sub->vertices;
        for (int i = 0; v != NULL && i < sub->vertex_count; i++)
        {
            f32 p[3] = { v[i].vtx.x, v[i].vtx.y, v[i].vtx.z };
            for (int k = 0; k < 3; k++)
            {
                mn[k] = fminf(mn[k], p[k]);
                mx[k] = fmaxf(mx[k], p[k]);
            }
        }
        for (int k = 0; k < 3; k++)
        {
            sub->center[k] = (sub->vertex_count > 0 && v != NULL) ? (mn[k] + mx[k]) * 0.5f : 0.0f;
        }
        sub->centerReady = 1;
    }
    return (Vec3f){ sub->center[0], sub->center[1], sub->center[2] };
}

void Mesh_Draw(nMesh* mesh)
{
    for (int i = 0; i < mesh->submesh_count; i++)
    {
        nSubMesh* sub = &mesh->submeshes[i];

        if (sub->material_id < 0)
        {
            continue;
        }

        nMaterial* mat = sub->material;

        // the colours an actor set for this draw (Object_SetTevStageColor)
        nColor stageColors[OBJECT_STAGE_COLORS];
        u8 stageColorMask = Object_GetTevStageColors(stageColors);

        // Opaque, but its colour is see-through: drawn with the transparent ones
        // (after the sky, back to front), or it blends over the background colour
        bool seeThrough = mat->blendMode == BLEND_MODE_OPAQUE && NMat_SeeThrough(mat, stageColors, stageColorMask);

        RenderItem* item = NULL;
        if (mat->blendMode == BLEND_MODE_TRANSPARENT || seeThrough)
        {
            if (meshOrder.transparentCount < MAX_RENDER_ITEMS)
                item = &meshOrder.transparent[meshOrder.transparentCount++];
        }
        else if (mat->blendMode == BLEND_MODE_CUTOUT)
        {
            if (meshOrder.cutOutCount < MAX_RENDER_ITEMS)
                item = &meshOrder.cutout[meshOrder.cutOutCount++];
        }
        else
        {
            if (meshOrder.opaqueCount < MAX_RENDER_ITEMS)
                item = &meshOrder.opaque[meshOrder.opaqueCount++];
        }

        if (item == NULL)
        {
            continue; // queue full
        }

        const nMatrix* m = &gCurrentModelMatrix;
        Vec3f lc = SubMesh_LocalCenter(sub);

        item->mesh = mesh;
        item->submesh_index = i;
        item->modelMatrix = *m;
        item->center = nMatrix_MulPoint(m, lc); // 3DS: its own matrix layout (matrix.h)
        item->sortDistance = 0.0f;
        memcpy(item->stageColors, stageColors, sizeof(stageColors));
        item->stageColorMask = stageColorMask;
        item->segSet = Gfx_SegmentSetForDraw();
    }
}

bool Object_TextureSeenBefore(
    nObject* object,
    int currentNmb,
    int currentMesh,
    int currentSub,
    int currentTex,
    nTex* target)
{
    if (!target)
    {
        return true;
    }

    for (int n = 0; n <= currentNmb; n++)
    {
        Nmb* nmb = object->nmb[n];
        if (!nmb)
        {
            continue;
        }

        int meshLimit = (n == currentNmb)
                            ? currentMesh + 1
                            : nmb->meshCount;

        for (int m = 0; m < meshLimit; m++)
        {
            nMesh* mesh = nmb->mesh[m];
            if (!mesh)
            {
                continue;
            }

            int subLimit = (n == currentNmb && m == currentMesh)
                               ? currentSub + 1
                               : mesh->submesh_count;

            for (int s = 0; s < subLimit; s++)
            {
                nSubMesh* sub = &mesh->submeshes[s];

                int texLimit =
                    (n == currentNmb &&
                     m == currentMesh &&
                     s == currentSub)
                        ? currentTex
                        : 4;

                for (int t = 0; t < texLimit; t++)
                {
                    if (sub->material->textures[t] == target)
                    {
                        return true;
                    }
                }
            }
        }
    }

    return false;
}

void Object_FreeTexture(nTex* tex)
{
    if (!tex)
    {
        return;
    }

#ifdef __PC__
    if (tex->gpu.id > 0)
    {
        UnloadTexture(tex->gpu);
    }
#endif

#ifdef __3DS__
    if (tex->uploaded)
    {
        C3D_TexDelete(&tex->gpu);
    }

    if (tex->convertedData)
    {
        linearFree(tex->convertedData);
    }
#endif

#ifdef __WII__
    // matches the texture loader's allocators
    free(tex->convertedData);
#endif

    // tex and its pixels come from ENGINE_ALLOC (files.h, ReadNMeshTexture):
    // linearAlloc on 3DS, so they go back with linearFree. free() of linear
    // memory broke the heap (crash on scene change / reload).
#ifdef __3DS__
    linearFree((void*)tex->data);
    linearFree(tex);
#else
    free((void*)tex->data);
    free(tex);
#endif
}

void Mesh_Unload(nMesh* mesh)
{
    if (!mesh)
    {
        return;
    }

    for (int i = 0; i < mesh->submesh_count; i++)
    {
        nSubMesh* sub = &mesh->submeshes[i];

        Mesh_FreeGPU(sub);

        free(sub->vertices);
        free(sub->indices);
        free(sub->bone_palette);
#ifdef __WII__
        free(sub->skinned_vertices);
#endif
    }

    free(mesh->submeshes);
    free(mesh);
}

void Nmb_Unload(Nmb* nmb)
{
    if (!nmb)
    {
        return;
    }

    for (int i = 0; i < nmb->meshCount; i++)
    {
        Mesh_Unload(nmb->mesh[i]);
    }

    free(nmb->mesh);

    for (int i = 0; i < nmb->materialCount; i++)
    {
        NMat_FreeWii(&nmb->materials[i].mat);
    }
    free(nmb->materials);

    if (nmb->skel)
    {
        free(nmb->skel->bones);
        free(nmb->skel);
    }

    free(nmb);
}