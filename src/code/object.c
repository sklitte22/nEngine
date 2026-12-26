#include "object.h"
#include "files.h"

static nObject* gLoadedObjects[OBJECT_ID_MAX + 1]; // + 1: a game with no objects yet

void Object_Load(s16 objectId)
{
    if (objectId < 0 || objectId >= OBJECT_ID_MAX)
    {
        return;
    }

    if (gLoadedObjects[objectId] != NULL)
    {
        return;
    }
    gLoadedObjects[objectId] =
        LoadNObject(gObjectTable[objectId].filepath);
}

nObject* Object_set(s16 objectId)
{
    if (objectId < 0 || objectId >= OBJECT_ID_MAX)
    {
        return NULL; // OBJECT_NONE
    }
    return gLoadedObjects[objectId];
}

nObject* Object(s16 objectId)
{
    return Object_set(objectId);
}

static const char* Object_Name(s16 objectId)
{
    return (objectId >= 0 && objectId < OBJECT_ID_MAX) ? objectNames[objectId] : "?";
}

/* The object's NMB nmbId, or NULL and a Debug_Error saying why (`who` is the
 * function asked). */
static Nmb* Object_NmbFor(s16 objectId, s16 nmbId, const char* who)
{
    nObject* object = Object_set(objectId);
    if (object == NULL)
    {
        Debug_Error("%s: object %s (%d) is not loaded", who, Object_Name(objectId), objectId);
        return NULL;
    }
    if (nmbId < 0 || nmbId >= object->nmbCount || object->nmb[nmbId] == NULL)
    {
        Debug_Error("%s: object %s has no nmb %d (it has %d)", who, Object_Name(objectId), nmbId, object->nmbCount);
        return NULL;
    }
    return object->nmb[nmbId];
}

/* Its mesh meshId, or NULL and a Debug_Error. */
static nMesh* Object_MeshFor(s16 objectId, s16 nmbId, s16 meshId, const char* who)
{
    Nmb* nmb = Object_NmbFor(objectId, nmbId, who);
    if (nmb == NULL)
    {
        return NULL;
    }
    if (meshId < 0 || meshId >= nmb->meshCount || nmb->mesh[meshId] == NULL)
    {
        Debug_Error("%s: object %s has no mesh %d (it has %d)", who, Object_Name(objectId), meshId, nmb->meshCount);
        return NULL;
    }
    return nmb->mesh[meshId];
}

void DrawNMesh(nMesh* nmesh, nSkeleton* skel)
{
    int count = nmesh->submesh_count;

    for (int i = 0; i < count; i++)
    {
        nSubMesh* submesh = &nmesh->submeshes[i];
        Platform_SubMesh_Draw(submesh, submesh->material, skel);
    }
}

void DrawNMeshFromNmb(Nmb* nmb, int idx)
{
    DrawNMesh(nmb->mesh[idx], nmb->skel);
}

void DrawFullNmb(Nmb* nmb)
{
    for (int i = 0; i < nmb->meshCount; i++)
    {
        DrawNMeshFromNmb(nmb, i);
    }
}

void Object_DrawObjectFull(s16 objectId)
{
    Nmb* nmb = Object_NmbFor(objectId, 0, "Object_DrawObjectFull");
    if (nmb != NULL)
    {
        DrawFullNmb(nmb);
    }
}

void Object_DrawObjectNmbMesh(s16 objectId, s16 nmbId, s16 meshId)
{
    Nmb* nmb = Object_NmbFor(objectId, nmbId, "Object_DrawObjectNmbMesh");
    if (Object_MeshFor(objectId, nmbId, meshId, "Object_DrawObjectNmbMesh") != NULL)
    {
        DrawNMeshFromNmb(nmb, meshId);
    }
}

void Object_DrawObjectNmbFull(s16 objectId, s16 nmbId)
{
    Nmb* nmb = Object_NmbFor(objectId, nmbId, "Object_DrawObjectNmbFull");
    if (nmb == NULL)
    {
        return;
    }
    for (int i = 0; i < nmb->meshCount; i++)
    {
        DrawNMeshFromNmb(nmb, i);
    }
}

void Object_Draw(s16 objectId, s16 nmbId, s16 meshId)
{
    nMesh* mesh = Object_MeshFor(objectId, nmbId, meshId, "Object_Draw");
    if (mesh != NULL)
    {
        Mesh_Draw(mesh);
    }
}

void Object_InitSeperateTextures(nTex* tex, u8 flipS, u8 flipT)
{
#ifdef __3DS__
    Platform_Tex_Init(tex, flipS, flipT);
#endif
}

nMaterialSlot* Nmb_FindMaterial(Nmb** nmbs, int count, const char* name)
{
    if (nmbs == NULL || name == NULL || name[0] == '\0')
    {
        return NULL;
    }
    // the code name first: it is the one meant for code
    for (int pass = 0; pass < 2; pass++)
    {
        for (int n = 0; n < count; n++)
        {
            Nmb* nmb = nmbs[n];
            for (int i = 0; nmb != NULL && i < nmb->materialCount; i++)
            {
                const char* have = pass == 0 ? nmb->materials[i].codeName : nmb->materials[i].name;
                if (strcmp(have, name) == 0)
                {
                    return &nmb->materials[i];
                }
            }
        }
    }
    return NULL;
}

nTex* Material_GetExtra(const nMaterialSlot* m, u8 index)
{
    if (m == NULL)
    {
        return NULL; // the lookup that gave NULL told already
    }
    if (index >= m->extraCount)
    {
        Debug_Error("Material_GetExtra: '%s' has no extra texture %u (it has %u)",
                    m->codeName[0] ? m->codeName : m->name, index, m->extraCount);
        return NULL;
    }
    return m->extraTex[index];
}

nTex* Material_GetTexture(const nMaterialSlot* m, u8 slot)
{
    return (m != NULL && slot < 3) ? m->mat.textures[slot] : NULL;
}

nMaterialSlot* Object_FindMaterial(s16 objectId, const char* name)
{
    nObject* object = Object_set(objectId);
    if (object == NULL)
    {
        Debug_Error("Object_FindMaterial '%s': object %s (%d) is not loaded", name ? name : "", Object_Name(objectId), objectId);
        return NULL;
    }
    nMaterialSlot* m = Nmb_FindMaterial(object->nmb, object->nmbCount, name);
    if (m == NULL)
    {
        Debug_Error("Object_FindMaterial: object %s has no material '%s'", Object_Name(objectId), name ? name : "");
    }
    return m;
}

nTex* Object_GetMaterialExtra(s16 objectId, const char* material, u8 index)
{
    return Material_GetExtra(Object_FindMaterial(objectId, material), index);
}

nTex* Object_GetMaterialTexture(s16 objectId, const char* material, u8 slot)
{
    return Material_GetTexture(Object_FindMaterial(objectId, material), slot);
}

void Object_ChangeMeshTexture(nMesh* mesh, u8 submeshId, u8 texSlot, nTex* texture)
{
    // mesh->submeshes[submeshId].material->textures[texSlot] = texture;
}



void Nmb_SetMaterialExtras(nMaterialSlot* slot, nTex** tex, int count)
{
    if (slot == NULL)
    {
        return;
    }
    if (count > NMAT_MAX_EXTRA)
    {
        count = NMAT_MAX_EXTRA;
    }

    // the old ones that are not in the new list go (a new order keeps them)
    for (int i = 0; i < slot->extraCount; i++)
    {
        int kept = 0;
        for (int j = 0; j < count && !kept; j++)
        {
            kept = (tex[j] == slot->extraTex[i]);
        }
        if (!kept)
        {
            Object_FreeTexture(slot->extraTex[i]);
        }
    }

    nTex** list = NULL;
    if (count > 0)
    {
        list = (nTex**)malloc(sizeof(nTex*) * (size_t)count);
        if (list == NULL)
        {
            count = 0;
        }
    }
    for (int i = 0; i < count; i++)
    {
        list[i] = tex[i];
    }
    free(slot->extraTex);
    slot->extraTex = list;
    slot->extraCount = (u8)count;
}

void Nmb_FreeSet(Nmb** nmbs, int count)
{
    if (!nmbs)
    {
        return;
    }

    // the GPU models before the textures
    for (int n = 0; n < count; n++)
    {
        Nmb* nmb = nmbs[n];
        if (!nmb)
        {
            continue;
        }

        for (int m = 0; m < nmb->meshCount; m++)
        {
            nMesh* mesh = nmb->mesh[m];
            if (!mesh)
            {
                continue;
            }

            for (int s = 0; s < mesh->submesh_count; s++)
            {
                Mesh_FreeGPU(&mesh->submeshes[s]);
            }
        }
    }

// each texture once: materials live in each NMB's
    // material table, and several may share a texture
    {
        int cap = 0, seenCount = 0;
        nTex** seen = NULL;

        for (int n = 0; n < count; n++)
        {
            Nmb* nmb = nmbs[n];
            for (int i = 0; nmb && i < nmb->materialCount; i++)
            {
                // the .nmat's extra textures belong to this slot alone
                for (int x = 0; x < nmb->materials[i].extraCount; x++)
                {
                    Object_FreeTexture(nmb->materials[i].extraTex[x]);
                }
                free(nmb->materials[i].extraTex);
                nmb->materials[i].extraTex = NULL;
                nmb->materials[i].extraCount = 0;

                nMaterial* mats[2] = { &nmb->materials[i].mat, NULL };
#ifdef __EDITOR__
                mats[1] = &nmb->materials[i].blenderMat;
#endif
                for (int k = 0; k < 2; k++)
                {
                    for (int t = 0; mats[k] && t < 4; t++)
                    {
                        nTex* tex = mats[k]->textures[t];
                        if (!tex)
                            continue;

                        int dup = 0;
                        for (int j = 0; j < seenCount && !dup; j++)
                            dup = (seen[j] == tex);
                        if (dup)
                            continue;

                        if (seenCount == cap)
                        {
                            cap = cap ? cap * 2 : 32;
                            seen = (nTex**)realloc(seen, cap * sizeof(nTex*));
                        }
                        seen[seenCount++] = tex;
                    }
                }
            }
        }

        for (int j = 0; j < seenCount; j++)
        {
            Object_FreeTexture(seen[j]);
        }
        free(seen);
    }

    // the CPU data, meshes and NMBs
    for (int n = 0; n < count; n++)
    {
        Nmb_Unload(nmbs[n]);
    }
}

void Object_Unload(s16 objectId)
{
    if (objectId < 0 || objectId >= OBJECT_ID_MAX)
    {
        return;
    }

    nObject* object = gLoadedObjects[objectId];
    if (!object)
    {
        return;
    }

    Nmb_FreeSet(object->nmb, object->nmbCount);

    // allocated with ENGINE_ALLOC in LoadNObject
    ENGINE_FREE(object->nmb);
    ENGINE_FREE(object);

    gLoadedObjects[objectId] = NULL;
}

void Object_UnloadScene(void)
{
    for (int i = 0; i < OBJECT_ID_MAX; i++)
    {
        if (gLoadedObjects[i] && !gObjectTable[i].keep)
        {
            Object_Unload((s16)i);
        }
    }
}

#ifdef __3DS__
#include "n3ds.h"
static void Platform_ReplaceTevStageColor(u8 stage, nColor color)
{
    TevEnvSetStageColor(stage, color);
}
static void Platform_ClearTevStageColors(void)
{
    for (int i = 0; i < N3DS_MAX_TEV_STAGES; i++)
    {
        g3dsTevOverrideEnabled[i] = 0;
    }
}
#endif
#ifdef __WII__
#include "nwii.h"
static void Platform_ReplaceTevStageColor(u8 stage, nColor color)
{
    TevEnvSetStageColor(stage, color);
}
static void Platform_ClearTevStageColors(void)
{
    TevEnvClearOverrides();
}
#endif
#ifdef __PC__
#include "npc.h"
static void Platform_ReplaceTevStageColor(u8 stage, nColor color)
{
    PC_TevEnvSetStageColor(stage, color);
}
static void Platform_ClearTevStageColors(void)
{
    PC_TevEnvClearStageOverrides();
}
#endif

/* The actor colors as the game set them, kept here too (not only in the
 * platform's registers), so a draw that is queued (Mesh_Draw) takes the colors
 * along and gets them back when it is drawn later. */
static nColor sStageColors[OBJECT_STAGE_COLORS];
static u8 sStageColorMask;

void Object_ReplaceTevStageColor(u8 stage, nColor color)
{
    if (stage < OBJECT_STAGE_COLORS)
    {
        sStageColors[stage] = color;
        sStageColorMask |= (u8)(1 << stage);
    }
    Platform_ReplaceTevStageColor(stage, color);
}

void Object_ClearTevStageColors(void)
{
    sStageColorMask = 0;
    Platform_ClearTevStageColors();
}

u8 Object_GetTevStageColors(nColor out[OBJECT_STAGE_COLORS])
{
    for (int i = 0; i < OBJECT_STAGE_COLORS; i++)
    {
        out[i] = sStageColors[i];
    }
    return sStageColorMask;
}

void Object_SetTevStageColors(const nColor colors[OBJECT_STAGE_COLORS], u8 mask)
{
    Object_ClearTevStageColors();
    for (int i = 0; i < OBJECT_STAGE_COLORS; i++)
    {
        if (mask & (1 << i))
        {
            Object_ReplaceTevStageColor((u8)i, colors[i]);
        }
    }
}
