#include "debug.h"
#include <math.h>
#include "memory.h"
#ifndef __PC__
#include <malloc.h>
#endif

#include "files.h"
#include "nmat.h"
#include "matrix.h"
#ifdef __WII__
#include <gccore.h>
#endif

u32 gGfxFrame = 0;

nMaterialSlot* Nmb_SlotOf(Nmb* nmb, const nSubMesh* sub)
{
    if (!nmb || !sub || sub->material_id < 0 || sub->material_id >= nmb->materialCount)
    {
        return NULL;
    }
    return &nmb->materials[sub->material_id];
}

/* Textures of one .nmb by their offset in the file: materials that use the
 * same image share one nTex. */
struct NmbTexCache
{
    u32 offset[64];
    nTex* tex[64];
    int count;
};

static nTex* LoadTextureCached(FILE* file, u32 offset, long tex_origin_offset, NmbTexCache* cache)
{
    for (int i = 0; i < cache->count; i++)
    {
        if (cache->offset[i] == offset)
        {
            return cache->tex[i];
        }
    }

    long temp_pos = ftell(file);
    fseek(file, offset + tex_origin_offset + 4, SEEK_SET);
    nTex* tex = NULL;
    if (!ReadNMeshTexture(file, &tex))
    {
        Debug_Log("could not read texture at %u", offset);
    }
    fseek(file, temp_pos, SEEK_SET);

    if (cache->count < 64)
    {
        cache->offset[cache->count] = offset;
        cache->tex[cache->count] = tex;
        cache->count++;
    }
    return tex;
}

/* The material as the Blender export writes it (both versions): stages, colors,
 * blend mode, texture coordinates, then 3 texture offsets. */
static void ReadMaterialBody(FILE* file, nMaterial* mat, const char* name, long tex_origin_offset, NmbTexCache* cache)
{
    memset(mat, 0, sizeof(*mat));

    u8 fileStages = ReadU8(file);
    mat->tevStages = (fileStages > NMAT_3DS_MAX_STAGES) ? NMAT_3DS_MAX_STAGES : fileStages;

    if (fileStages > NMAT_3DS_MAX_STAGES)
    {
        Debug_Log("Material %s: %d TEV stages, max %d (rest ignored)", name, fileStages, NMAT_3DS_MAX_STAGES);
    }

    for (int i = 0; i < fileStages; i++)
    {
        nTevStage discard;
        nTevStage* stage = (i < NMAT_3DS_MAX_STAGES) ? &mat->stages[i] : &discard;

        stage->srcA = ReadU8(file);
        stage->srcB = ReadU8(file);
        stage->srcC = ReadU8(file);
        stage->srcA_alpha = ReadU8(file);
        stage->srcB_alpha = ReadU8(file);
        stage->srcC_alpha = ReadU8(file);
        stage->modeA = ReadU8(file);
        stage->modeB = ReadU8(file);
        stage->modeC = ReadU8(file);
        stage->modeA_alpha = ReadU8(file);
        stage->modeB_alpha = ReadU8(file);
        stage->modeC_alpha = ReadU8(file);
        stage->func = ReadU8(file);
        stage->func_alpha = ReadU8(file);
        stage->scale = ReadU8(file);
        stage->scale_alpha = ReadU8(file);
        stage->saveToBuffer = ReadU8(file);
        stage->overrideConstant = ReadU8(file);
        stage->constant.r = ReadU8(file);
        stage->constant.g = ReadU8(file);
        stage->constant.b = ReadU8(file);
        stage->constant.a = ReadU8(file);

        // The Blender export writes 1 = "save", which used to mean both RGB and alpha.
        if (stage->saveToBuffer == 1)
        {
            stage->saveToBuffer = NMAT_BUF_RGB | NMAT_BUF_ALPHA;
        }
    }

    mat->colPrim.r = ReadU8(file);
    mat->colPrim.g = ReadU8(file);
    mat->colPrim.b = ReadU8(file);
    mat->colPrim.a = ReadU8(file);

    mat->colEnv.r = ReadU8(file);
    mat->colEnv.g = ReadU8(file);
    mat->colEnv.b = ReadU8(file);
    mat->colEnv.a = ReadU8(file);

    mat->blendMode = ReadU8(file);

    for (int tc = 0; tc < 3; tc++)
    {
        mat->texCoords[tc].scaleX = ReadFloat(file);
        mat->texCoords[tc].scaleY = ReadFloat(file);
        mat->texCoords[tc].tileX = ReadFloat(file);
        mat->texCoords[tc].tileY = ReadFloat(file);
        mat->texCoords[tc].scrollX = ReadFloat(file);
        mat->texCoords[tc].scrollY = ReadFloat(file);
    }

    for (int t = 0; t < 3; t++)
    {
        u32 offset = ReadU32(file);
        mat->textures[t] = offset ? LoadTextureCached(file, offset, tex_origin_offset, cache) : NULL;
    }
}

nMaterialSlot* Nmb_AddMaterialSlot(Nmb* nmb)
{
    nMaterialSlot* grown = (nMaterialSlot*)realloc(nmb->materials, sizeof(nMaterialSlot) * (nmb->materialCount + 1));
    if (!grown)
    {
        return NULL;
    }
    nmb->materials = grown;
    nMaterialSlot* slot = &nmb->materials[nmb->materialCount++];
    memset(slot, 0, sizeof(*slot));
    return slot;
}

nMesh* LoadNMesh(FILE* file, Nmb* nmb, u32 version, long tex_origin_offset, NmbTexCache* cache)
{
    nMesh* mesh = calloc(1, sizeof(nMesh));
    if (!mesh)
    {
        Debug_Log("Failed to allocate memory for nMesh");
        return NULL;
    }

    mesh->skel = nmb->skel;
    uint16_t name_count = ReadU16(file);

    char name[name_count + 1];
    ReadExact(file, name, name_count, 1);
    name[name_count] = '\0';

    uint32_t subset_count = ReadU32(file);

    snprintf(mesh->name, sizeof(mesh->name), "%s", name);
    mesh->submesh_count = subset_count;

    mesh->submeshes = calloc(subset_count, sizeof(nSubMesh));

    if (!mesh->submeshes)
    {
        free(mesh);
        return NULL;
    }

    for (int i = 0; i < subset_count; i++)
    {
        nSubMesh* submesh = &mesh->submeshes[i];
        char subsName[4 + 1];
        ReadExact(file, subsName, 4, 1);
        subsName[4] = '\0';

        if (memcmp(subsName, "SUBS", 4) != 0)
        {
            Debug_Log("SUBSET ERROR");
            return NULL;
        }

        submesh->bone_count = ReadU16(file);

        if (submesh->bone_count > 0)
        {
            submesh->skinned = true;
        }

        submesh->bone_palette = malloc(
            sizeof(u16) * submesh->bone_count);

        if (!submesh->bone_palette)
        {
            return NULL;
        }

        for (int b = 0; b < submesh->bone_count; b++)
        {
            submesh->bone_palette[b] = ReadU16(file);
        }

        if (version >= 2)
        {
            // The material table was read before the meshes: just its index.
            u16 index = ReadU16(file);
            submesh->material_id = (index < nmb->materialCount) ? index : 0;
            if (index >= nmb->materialCount)
            {
                Debug_Log("Mesh %s: material %u does not exist", name, index);
            }
        }
        else
        {
            // Version 1: every submesh has its own material ("<mesh>#<sub>").
            nMaterialSlot* slot = Nmb_AddMaterialSlot(nmb);
            if (!slot)
            {
                return NULL;
            }
            snprintf(slot->name, sizeof(slot->name), "%s#%d", name, i);
            ReadMaterialBody(file, &slot->mat, name, tex_origin_offset, cache);
#ifdef __EDITOR__
            slot->blenderMat = slot->mat;
#endif
            submesh->material_id = nmb->materialCount - 1;
        }

        uint32_t vtxCount = ReadU32(file);
        uint32_t indec = ReadU32(file);

        submesh->vertex_count = vtxCount;
        submesh->index_count = indec;

        submesh->vertices = malloc(sizeof(nVtxSkinned) * vtxCount);
        nVtxSkinned* vtx_array = (nVtxSkinned*)submesh->vertices;

        for (int v = 0; v < vtxCount; v++)
        {
            nVtxSkinned* vert = &vtx_array[v];

            vert->vtx.x = ReadFloat(file);
            vert->vtx.y = ReadFloat(file);
            vert->vtx.z = ReadFloat(file);
            vert->vtx.nx = ReadFloat(file);
            vert->vtx.ny = ReadFloat(file);
            vert->vtx.nz = ReadFloat(file);
            vert->vtx.s = ReadFloat(file);
            vert->vtx.t = ReadFloat(file);
            vert->vtx.rgba = ReadU32(file);

            // Debug_Log("x: %f", vert->vtx.x);
            // Debug_Log("y: %f", vert->vtx.y);
            // Debug_Log("z: %f", vert->vtx.z);

            ReadExact(file, vert->bones, 1, 4);
            ReadExact(file, vert->weights, 1, 4);
        }

        submesh->index_count = indec;
        submesh->indices = malloc(sizeof(u16) * indec);

        for (int idx = 0; idx < indec; idx++)
        {
            uint16_t val = ReadU16(file);
            submesh->indices[idx] = val;
        }
    }

    return mesh;
}

Nmb* loadfile(FILE* file)
{
    char sig[4];
    long nmb_start_pos = ftell(file);

    if (!ReadExact(file, sig, 1, 4) || memcmp(sig, "NMBB", 4) != 0)
    {
        Debug_Log("Invalid NMB: %s", sig);
        return NULL;
    }

    Nmb* r = calloc(1, sizeof(Nmb));
    r->skel = NULL;
    r->mesh = NULL;
    r->meshCount = 0;

    uint32_t version = ReadU32(file);
    uint32_t bone_count = ReadU32(file);

    if (bone_count > 0)
    {
        nSkeleton* skel = calloc(1, sizeof(nSkeleton));
        skel->bone_count = (u16)bone_count;
        skel->bones = calloc(bone_count, sizeof(nBone));

        for (uint32_t i = 0; i < bone_count; i++)
        {
            skel->bones[i].parent = ReadS32(file);

            for (int row = 0; row < 4; row++)
            {
                for (int col = 0; col < 4; col++)
                {
                    skel->bones[i].inverseBind.m[row][col] = ReadFloat(file);
                }
            }

            for (int row = 0; row < 4; row++)
            {
                for (int col = 0; col < 4; col++)
                {
                    skel->bones[i].bindLocal.m[row][col] = ReadFloat(file);
                }
            }
        }
        r->skel = skel;
    }

    uint32_t anim_count = ReadU32(file);
    (void)anim_count;

    NmbTexCache* cache = (NmbTexCache*)calloc(1, sizeof(NmbTexCache));
    if (!cache)
    {
        return r;
    }

    if (version >= 2)
    {
        // Material table: each material once, the submeshes refer to it by index.
        uint32_t matCount = ReadU32(file);
        for (uint32_t i = 0; i < matCount; i++)
        {
            nMaterialSlot* slot = Nmb_AddMaterialSlot(r);
            if (!slot)
            {
                break;
            }
            u16 len = ReadU16(file);
            char name[256];
            u16 keep = (len < sizeof(name) - 1) ? len : (u16)(sizeof(name) - 1);
            ReadExact(file, name, 1, keep);
            if (len > keep)
            {
                fseek(file, len - keep, SEEK_CUR);
            }
            name[keep] = '\0';
            snprintf(slot->name, sizeof(slot->name), "%.*s", (int)sizeof(slot->name) - 1, name);
            ReadMaterialBody(file, &slot->mat, slot->name, nmb_start_pos, cache);
#ifdef __EDITOR__
            slot->blenderMat = slot->mat;
#endif
        }
    }

    uint32_t mesh_count = ReadU32(file);

    r->meshCount = mesh_count;
    r->mesh = malloc(sizeof(nMesh*) * mesh_count);
    for (int m = 0; m < mesh_count; m++)
    {
        r->mesh[m] = LoadNMesh(file, r, version, nmb_start_pos, cache);
    }
    free(cache);

    if (r->materialCount == 0)
    {
        // A file whose parts have no material at all: one empty material for them.
        Nmb_AddMaterialSlot(r);
    }

    // The table is complete (version 1 grew it per submesh): point the submeshes at it.
    for (int m = 0; m < r->meshCount; m++)
    {
        nMesh* mesh = r->mesh[m];
        for (int sIdx = 0; mesh && sIdx < mesh->submesh_count; sIdx++)
        {
            nSubMesh* sub = &mesh->submeshes[sIdx];
            if (sub->material_id < 0 || sub->material_id >= r->materialCount)
            {
                sub->material_id = 0;
            }
            sub->material = &r->materials[sub->material_id].mat;
            r->materials[sub->material_id].users++;
        }
    }

    return r;
}

nObject* LoadNObject(const char* filename_relative)
{
    const char* full_path = Engine_GetAssetPath(filename_relative);
    FILE* file = fopen(full_path, "rb");

    if (!file)
    {
        Debug_Error("object %s: the file is missing", filename_relative);
        return NULL;
    }

    Debug_Log("%s", filename_relative);

    fseek(file, 0, SEEK_END);
    long fileSize = ftell(file);
    fseek(file, 0, SEEK_SET);

    char magic[4];
    uint32_t asset_count = 0;
    if (fread(magic, 1, 4, file) != 4 || memcmp(magic, "NOBJ", 4) != 0 ||
        fread(&asset_count, sizeof(uint32_t), 1, file) != 1)
    {
        Debug_Error("object %s: not an .nobj file (export it again)", filename_relative);
        fclose(file);
        return NULL;
    }
    if (BYTESWAP)
    {
        asset_count = __builtin_bswap32(asset_count);
    }

    typedef struct
    {
        char name[64];
        uint32_t offset;
        uint32_t size;
    } NOBJEntry;

    // its list of NMBs: 72 bytes each, and all of it inside the file
    if (asset_count == 0 || asset_count > 1024 || 8 + (long)asset_count * 72 > fileSize)
    {
        Debug_Error("object %s: broken (%u NMBs in a file of %ld bytes)", filename_relative, (unsigned)asset_count, fileSize);
        fclose(file);
        return NULL;
    }

    NOBJEntry* entries = (NOBJEntry*)ENGINE_ALLOC(asset_count * sizeof(NOBJEntry));
    if (entries == NULL)
    {
        fclose(file);
        return NULL;
    }
    for (u32 i = 0; i < asset_count; i++)
    {
        bool ok = fread(entries[i].name, 1, 64, file) == 64 &&
                  fread(&entries[i].offset, sizeof(uint32_t), 1, file) == 1 &&
                  fread(&entries[i].size, sizeof(uint32_t), 1, file) == 1;
        entries[i].name[63] = '\0';
        if (BYTESWAP)
        {
            entries[i].offset = __builtin_bswap32(entries[i].offset);
            entries[i].size = __builtin_bswap32(entries[i].size);
        }
        if (!ok || (long)entries[i].offset >= fileSize)
        {
            Debug_Error("object %s: cut short or broken (export it again)", filename_relative);
            ENGINE_FREE(entries);
            fclose(file);
            return NULL;
        }
    }

    nObject* objArray = (nObject*)ENGINE_ALLOC(sizeof(nObject));
    objArray[0] = (nObject){ 0 };

    objArray[0].count = asset_count;

    objArray[0].nmbCount = (int)asset_count;
    objArray[0].nmb = (Nmb**)ENGINE_ALLOC(objArray[0].nmbCount * sizeof(Nmb*));

    for (u32 i = 0; i < asset_count; i++)
    {
        fseek(file, entries[i].offset, SEEK_SET);
        objArray[0].nmb[i] = loadfile(file);
        if (objArray[0].nmb[i] == NULL)
        {
            // drawn as nothing (Object_Draw tells); the rest of the object works
            Debug_Error("object %s: its part '%s' is broken", filename_relative, entries[i].name);
            continue;
        }
        Nmb_UploadToGPU(objArray[0].nmb[i]);
    }

    ENGINE_FREE(entries);
    fclose(file);

    // Material overrides from the editor (objects/x/x.nmat), if the file exists.
    char nmatRelative[256];
    NMat_PathFor(filename_relative, nmatRelative, sizeof(nmatRelative));
    NMat_ApplyFile(Engine_GetAssetPath(nmatRelative), objArray[0].nmb, objArray[0].nmbCount);

    return objArray;
}

void Nmb_UploadToGPU(Nmb* nmb)
{
    for (int m = 0; m < nmb->meshCount; m++)
    {
        nMesh* mesh = nmb->mesh[m];
        Mesh_UploadToGPU(mesh);
    }
}

void Mesh_FreeGPU(nSubMesh* mesh)
{
    if (!mesh)
    {
        return;
    }

#ifdef __3DS__
    if (mesh->gpu_vertices)
    {
        linearFree(mesh->gpu_vertices);
    }

    if (mesh->gpu_indices)
    {
        linearFree(mesh->gpu_indices);
    }

    mesh->gpu_vertices = NULL;
    mesh->gpu_indices = NULL;
#endif

#ifdef __WII__
    GX_DrawDone(); // the GPU may still read them
    free(mesh->skinned_vertices);
    free(mesh->displayList);
    mesh->skinned_vertices = NULL;
    mesh->displayList = NULL;
    mesh->displayListSize = 0;
    mesh->is_initialized = 0;
#endif

#ifdef __PC__
    if (mesh->is_initialized)
    {
        UnloadModel(mesh->gpu_model);
    }

    mesh->gpu_model = (Model){ 0 };
    mesh->is_initialized = false;
#endif
}

u8 Material_CullFor(const nMaterial* mat)
{
    u8 cull = mat ? mat->cullMode : MAT_CULL_BACK;
    if (cull == MAT_CULL_NONE || cull > MAT_CULL_FRONT)
    {
        return MAT_CULL_NONE;
    }
    // the sign of the 3x3 part's determinant: negative = mirrored
#ifdef __3DS__
    // the 3DS keeps citro3d's layout in nMatrix (matrix.h): read it as one,
    // or the position ends up in the sum and the sides flip as things move
    C3D_Mtx c = NMatrix_ToC3D(&gCurrentModelMatrix);
    f32 det = c.r[0].x * (c.r[1].y * c.r[2].z - c.r[1].z * c.r[2].y) -
              c.r[0].y * (c.r[1].x * c.r[2].z - c.r[1].z * c.r[2].x) +
              c.r[0].z * (c.r[1].x * c.r[2].y - c.r[1].y * c.r[2].x);
#else
    const nMatrix* m = &gCurrentModelMatrix;
    f32 det = m->m0 * (m->m5 * m->m10 - m->m9 * m->m6) -
              m->m4 * (m->m1 * m->m10 - m->m9 * m->m2) +
              m->m8 * (m->m1 * m->m6 - m->m5 * m->m2);
#endif
    if (det < 0.0f)
    {
        cull = cull == MAT_CULL_BACK ? MAT_CULL_FRONT : MAT_CULL_BACK;
    }
    return cull;
}
