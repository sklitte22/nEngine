#include "debug_stats.h"
#include <3ds.h>
#include <citro3d.h>
#include <math.h>
#include <string.h>
#include "gfx.h"
#include <tex3ds.h>
#include <stdarg.h>
#include <malloc.h>
#include "matrix.h"
#include "n3ds.h"

static void* dynamic_vbo;
static void* dynamic_ibo;
#define MAX_VERTICES 8192
#define MAX_INDICES 16384

#define MAX_HUD_QUADS 2048 // letters of text and debug_draw.h lines, each a quad
static u16* hudGpuIndices;
static GpuVtx3ds* hudGpuVertices;
static int hudQuadCount = 0;
static int hudBatchFirst = -1; // HUD_BatchBegin: the run's first quad (-1: no run)

void Flush_ConvertedVerticesForQuad(nVtx* src_vtxs, int quad_index)
{
    // the quad's slot (4 vertices) in the GPU buffer
    GpuVtx3ds* dest = &hudGpuVertices[quad_index * 4];

    for (int i = 0; i < 4; i++)
    {
        dest[i].x = src_vtxs[i].x;
        dest[i].y = src_vtxs[i].y;
        dest[i].z = src_vtxs[i].z;
        dest[i].nx = src_vtxs[i].nx;
        dest[i].ny = src_vtxs[i].ny;
        dest[i].nz = src_vtxs[i].nz;
        dest[i].s = src_vtxs[i].s;
        dest[i].t = src_vtxs[i].t;

        // u32 rgba to 4 floats (0..1)
        u32 col = src_vtxs[i].rgba;
        dest[i].r = (f32)(col & 0xFF) / 255.0f;
        dest[i].g = (f32)((col >> 8) & 0xFF) / 255.0f;
        dest[i].b = (f32)((col >> 16) & 0xFF) / 255.0f;
        dest[i].a = (f32)((col >> 24) & 0xFF) / 255.0f;
    }

    // no flush here: one flush a quad was a system call per letter of
    // debug text. HUD_FlushQuads flushes them all once before C3D_FrameEnd
}

// call before C3D_FrameEnd: the GPU reads the HUD quads only then
void HUD_FlushQuads(void)
{
    if (hudQuadCount > 0)
    {
        GSPGPU_FlushDataCache(hudGpuVertices, hudQuadCount * 4 * sizeof(GpuVtx3ds));
    }
}

static void ConvertVertices3DS(
    GpuVtx3ds* dst,
    const nVtxSkinned* src,
    int count)
{
    for (int i = 0; i < count; i++)
    {
        dst[i].x = src[i].vtx.x;
        dst[i].y = src[i].vtx.y;
        dst[i].z = src[i].vtx.z;
        dst[i].nx = src[i].vtx.nx;
        dst[i].ny = src[i].vtx.ny;
        dst[i].nz = src[i].vtx.nz;
        dst[i].s = src[i].vtx.s;
        dst[i].t = src[i].vtx.t;
        u32 col = src[i].vtx.rgba;
        dst[i].r = (f32)(col & 0xFF) / 255.0f;
        dst[i].g = (f32)((col >> 8) & 0xFF) / 255.0f;
        dst[i].b = (f32)((col >> 16) & 0xFF) / 255.0f;
        dst[i].a = (f32)((col >> 24) & 0xFF) / 255.0f;
    }
}

void HUD_Init(void)
{
    hudGpuVertices =
        linearAlloc(MAX_HUD_QUADS * 4 * sizeof(GpuVtx3ds));

    hudGpuIndices =
        linearAlloc(MAX_HUD_QUADS * 6 * sizeof(u16));

    for (int i = 0; i < MAX_HUD_QUADS; i++)
    {
        u16 v = i * 4;

        hudGpuIndices[i * 6 + 0] = v + 0;
        hudGpuIndices[i * 6 + 1] = v + 1;
        hudGpuIndices[i * 6 + 2] = v + 2;

        hudGpuIndices[i * 6 + 3] = v + 0;
        hudGpuIndices[i * 6 + 4] = v + 2;
        hudGpuIndices[i * 6 + 5] = v + 3;
    }

    GSPGPU_FlushDataCache(
        hudGpuIndices,
        MAX_HUD_QUADS * 6 * sizeof(u16));
}

void Platform_DrawInit(void)
{
    dynamic_vbo = linearAlloc(MAX_VERTICES * sizeof(nVtx));
    dynamic_ibo = linearAlloc(MAX_INDICES * sizeof(u16));
    HUD_Init();
}

void Platform_DrawExit(void)
{
    linearFree(dynamic_vbo);
    linearFree(dynamic_ibo);
}

static int NextPow2(int v)
{
    int p = 8;
    while (p < v)
    {
        p <<= 1;
    }
    return p;
}

void Load_RawTex(nTex* nTex, bool flipS, bool flipT)
{
    u16 tex_width = NextPow2((nTex->width < 8) ? 8 : nTex->width);
    u16 tex_height = NextPow2((nTex->height < 8) ? 8 : nTex->height);

    nTex->w = tex_width;
    nTex->h = tex_height;

    static const u8 morton[64] = {
        0,
        1,
        4,
        5,
        16,
        17,
        20,
        21,
        2,
        3,
        6,
        7,
        18,
        19,
        22,
        23,
        8,
        9,
        12,
        13,
        24,
        25,
        28,
        29,
        10,
        11,
        14,
        15,
        26,
        27,
        30,
        31,
        32,
        33,
        36,
        37,
        48,
        49,
        52,
        53,
        34,
        35,
        38,
        39,
        50,
        51,
        54,
        55,
        40,
        41,
        44,
        45,
        56,
        57,
        60,
        61,
        42,
        43,
        46,
        47,
        58,
        59,
        62,
        63
    };

    if (nTex->gpu.data != NULL)
    {
        C3D_TexDelete(&nTex->gpu);
    }

    bool ok = C3D_TexInit(&nTex->gpu, tex_width, tex_height, GPU_RGBA8);
    if (!ok || nTex->gpu.data == NULL)
    {
        Debug_Text(8, 96, 255, 70, 70, "TexInit fail %dx%d", tex_width, tex_height);
        return;
    }

    u32* dest = (u32*)nTex->gpu.data;
    u32* src = (u32*)nTex->data;

    for (int y = 0; y < tex_height; y++)
    {
        for (int x = 0; x < tex_width; x++)
        {
            int tileX = x >> 3;
            int tileY = y >> 3;
            int tilesPerRow = tex_width >> 3;

            int tileStart = (tileY * tilesPerRow + tileX) * 64;
            int mortonIndex = morton[((y & 7) << 3) | (x & 7)];
            int dest_index = tileStart + mortonIndex;

            if (x < nTex->width && y < nTex->height)
            {
                int srcX = flipS ? (nTex->width - 1 - x) : x;
                int srcY = flipT ? (nTex->height - 1 - y) : y;

                int src_index = srcY * nTex->width + srcX;

                dest[dest_index] = __builtin_bswap32(src[src_index]);
            }
            else
            {
                dest[dest_index] = 0x00000000;
            }
        }
    }
    nTex->uploaded = 1; // Object_FreeTexture deletes the C3D texture
}

void Platform_Tex_Init(nTex* tex, u8 flipX, u8 flipY)
{
    Load_RawTex(tex, flipX, flipY);
}

u8 Return_RepeatMode(u8 input)
{
    static const u8 table[] = {
        [TRM_REPEAT] = GPU_REPEAT,
        [TRM_MIRROR] = GPU_MIRRORED_REPEAT,
        [TRM_CLAMP] = GPU_CLAMP_TO_EDGE,
    };

    if (input >= (sizeof(table) / sizeof(table[0])))
    {
        return GPU_REPEAT;
    }

    return table[input];
}

void Platform_SetMtx(Vec3f pos, Vec3s rot, Vec3f scale)
{
    C3D_Mtx matrix;

    Mtx_Identity(&matrix);

    Mtx_Scale(
        &matrix,
        scale.x,
        scale.y,
        scale.z);

    Mtx_RotateX(
        &matrix,
        -rot.x * (M_PI / 32768.0f),
        true);

    Mtx_RotateY(
        &matrix,
        rot.y * (M_PI / 32768.0f),
        true);

    Mtx_RotateZ(
        &matrix,
        -rot.z * (M_PI / 32768.0f),
        true);

    Mtx_Translate(
        &matrix,
        pos.x,
        pos.y,
        pos.z,
        false);

    gCurrentModelMatrix = C3D_ToNMatrix(&matrix);
}

static void SkinVertices3DS(
    GpuVtx3ds* dst,
    nVtxSkinned* src,
    int count,
    nSkeleton* skel)
{
    for (int i = 0; i < count; i++)
    {
        nVtxSkinned* in = &src[i];

        // TODO: skin position
        // TODO: skin normal

        dst[i].s = in->vtx.s;
        dst[i].t = in->vtx.t;

        u32 color = in->vtx.rgba;

        dst[i].r = ((color >> 0) & 0xFF) / 255.0f;
        dst[i].g = ((color >> 8) & 0xFF) / 255.0f;
        dst[i].b = ((color >> 16) & 0xFF) / 255.0f;
        dst[i].a = ((color >> 24) & 0xFF) / 255.0f;
    }
}

void ConvertVerticesSkinned3DS(
    GpuVtxSkinned3ds* dst,
    nVtxSkinned* src,
    int count)
{
    for (int i = 0; i < count; i++)
    {
        dst[i].vtx.x = src[i].vtx.x;
        dst[i].vtx.y = src[i].vtx.y;
        dst[i].vtx.z = src[i].vtx.z;

        dst[i].vtx.nx = src[i].vtx.nx;
        dst[i].vtx.ny = src[i].vtx.ny;
        dst[i].vtx.nz = src[i].vtx.nz;

        dst[i].vtx.s = src[i].vtx.s;
        dst[i].vtx.t = src[i].vtx.t;

        u32 c = src[i].vtx.rgba;

        dst[i].vtx.r = ((c >> 24) & 0xFF) / 255.0f;
        dst[i].vtx.g = ((c >> 16) & 0xFF) / 255.0f;
        dst[i].vtx.b = ((c >> 8) & 0xFF) / 255.0f;
        dst[i].vtx.a = ((c >> 0) & 0xFF) / 255.0f;

        dst[i].bones[0] = src[i].bones[0];
        dst[i].bones[1] = src[i].bones[1];
        dst[i].bones[2] = src[i].bones[2];
        dst[i].bones[3] = src[i].bones[3];

        dst[i].weights[0] = src[i].weights[0];
        dst[i].weights[1] = src[i].weights[1];
        dst[i].weights[2] = src[i].weights[2];
        dst[i].weights[3] = src[i].weights[3];
    }
}

void Platform_SubMesh_Init(nSubMesh* mesh)
{
    u8 skinned = mesh->skinned;
    nVtxSkinned* vtx = (nVtxSkinned*)mesh->vertices;
    nMaterial* mat = mesh->material;

    mesh->gpu_vertices =
        linearAlloc(mesh->vertex_count * sizeof(GpuVtxSkinned3ds));

    ConvertVerticesSkinned3DS(
        (GpuVtxSkinned3ds*)mesh->gpu_vertices,
        (nVtxSkinned*)mesh->vertices,
        mesh->vertex_count);

    mesh->gpu_indices =
        linearAlloc(mesh->index_count * sizeof(u16));

    memcpy(
        mesh->gpu_indices,
        mesh->indices,
        mesh->index_count * sizeof(u16));

    GSPGPU_FlushDataCache(
        mesh->gpu_vertices,
        mesh->vertex_count * sizeof(GpuVtxSkinned3ds));

    u32 indexFlushSize = (mesh->index_count * sizeof(u16) + 31) & ~31;
    GSPGPU_FlushDataCache(mesh->gpu_indices, indexFlushSize);

    for (int i = 0; i < 3; i++)
    {
        if (mat->textures[i] != NULL && mat->textures[i]->gpu.data == NULL) // shared textures: upload once
        {
            Load_RawTex(mat->textures[i], 0, 0);
        }
    }
}

void cpu_sknning_3ds(nSubMesh* mesh, nSkeleton* skel)
{
    nVtxSkinned* src = (nVtxSkinned*)mesh->vertices;
    GpuVtxSkinned3ds* dst = (GpuVtxSkinned3ds*)mesh->gpu_vertices;

    for (int i = 0; i < mesh->vertex_count; i++)
    {
        nVtxSkinned* in = &src[i];
        GpuVtxSkinned3ds* out = &dst[i];

        float px = 0.0f, py = 0.0f, pz = 0.0f;
        float nx = 0.0f, ny = 0.0f, nz = 0.0f;
        float totalWeight = 0.0f;

        for (int j = 0; j < 4; j++)
        {
            int paletteIndex = in->bones[j];
            float weight = (float)in->weights[j] / 255.0f;

            if (weight <= 0.0f)
            {
                continue;
            }

            // Lokal vertex-index -> global skeleton bone-index
            if (paletteIndex < 0 || paletteIndex >= mesh->bone_count)
            {
                continue;
            }

            int boneIndex = mesh->bone_palette[paletteIndex];

            if (boneIndex < 0 || boneIndex >= skel->bone_count)
            {
                continue;
            }

            nBone* bone = &skel->bones[boneIndex];

            nMtx skin;
            nMtx_Multiply(
                &skin,
                &bone->world,
                &bone->inverseBind);

            float x = in->vtx.x;
            float y = in->vtx.y;
            float z = in->vtx.z;

            px += (skin.m[0][0] * x +
                   skin.m[0][1] * y +
                   skin.m[0][2] * z +
                   skin.m[0][3]) *
                  weight;

            py += (skin.m[1][0] * x +
                   skin.m[1][1] * y +
                   skin.m[1][2] * z +
                   skin.m[1][3]) *
                  weight;

            pz += (skin.m[2][0] * x +
                   skin.m[2][1] * y +
                   skin.m[2][2] * z +
                   skin.m[2][3]) *
                  weight;

            float ox = in->vtx.nx;
            float oy = in->vtx.ny;
            float oz = in->vtx.nz;

            nx += (skin.m[0][0] * ox +
                   skin.m[0][1] * oy +
                   skin.m[0][2] * oz) *
                  weight;

            ny += (skin.m[1][0] * ox +
                   skin.m[1][1] * oy +
                   skin.m[1][2] * oz) *
                  weight;

            nz += (skin.m[2][0] * ox +
                   skin.m[2][1] * oy +
                   skin.m[2][2] * oz) *
                  weight;

            totalWeight += weight;
        }

        if (totalWeight > 0.0f)
        {
            float invWeight = 1.0f / totalWeight;

            px *= invWeight;
            py *= invWeight;
            pz *= invWeight;

            nx *= invWeight;
            ny *= invWeight;
            nz *= invWeight;

            float len = sqrtf(nx * nx + ny * ny + nz * nz);

            if (len > 0.00001f)
            {
                nx /= len;
                ny /= len;
                nz /= len;
            }
        }
        else
        {
            px = in->vtx.x;
            py = in->vtx.y;
            pz = in->vtx.z;

            nx = in->vtx.nx;
            ny = in->vtx.ny;
            nz = in->vtx.nz;
        }

        out->vtx.x = px;
        out->vtx.y = py;
        out->vtx.z = pz;

        out->vtx.nx = nx;
        out->vtx.ny = ny;
        out->vtx.nz = nz;

        out->vtx.s = in->vtx.s;
        out->vtx.t = in->vtx.t;

        u32 color = in->vtx.rgba;
    }

    u32 flushSize =
        (mesh->vertex_count * sizeof(GpuVtxSkinned3ds) + 31) & ~31;

    GSPGPU_FlushDataCache(
        mesh->gpu_vertices,
        flushSize);
}

/* Actor colors per stage (see n3ds.h). */
u32 g3dsTevOverrideColor[N3DS_MAX_TEV_STAGES];
u8 g3dsTevOverrideEnabled[N3DS_MAX_TEV_STAGES];

/*
 * GPU skinning: the submesh's palette as 3x4 matrices (bone world * inverse
 * bind) in the "bones" uniform; vshader.v.pica blends up to 4 of them per
 * vertex. The vertex buffer keeps the bind pose, so several actors can share
 * one model and still each have their own pose. Returns false if the palette
 * does not fit (then the CPU skins it).
 */
static bool Skin_UploadBones(nSubMesh* mesh, nSkeleton* skel)
{
    if (mesh->bone_count == 0 || mesh->bone_count > N3DS_SKIN_MAX_BONES || uLoc_bones < 0)
    {
        return false;
    }

    for (int p = 0; p < mesh->bone_count; p++)
    {
        nMtx skin;
        int boneIndex = mesh->bone_palette[p];
        if (boneIndex >= 0 && boneIndex < skel->bone_count)
        {
            nBone* bone = &skel->bones[boneIndex];
            nMtx_Multiply(&skin, &bone->world, &bone->inverseBind);
        }
        else
        {
            nMtx_Identity(&skin);
        }

        C3D_FVec* rows = C3D_FVUnifWritePtr(GPU_VERTEX_SHADER, uLoc_bones + p * 3, 3);
        for (int r = 0; r < 3; r++)
        {
            rows[r] = FVec4_New(skin.m[r][0], skin.m[r][1], skin.m[r][2], skin.m[r][3]);
        }
    }
    return true;
}

void Platform_SubMesh_Draw(nSubMesh* mesh, nMaterial* mat, nSkeleton* skel)
{
    NE_COUNT_DRAW(mesh->index_count / 3); // the L+R+START overlay
    bool gpuSkinned = false;

    if (mesh->skinned && skel)
    {
        gpuSkinned = Skin_UploadBones(mesh, skel);
        if (!gpuSkinned)
        {
            cpu_sknning_3ds(mesh, skel); // palette too big for the uniforms
        }
    }
    C3D_BoolUnifSet(GPU_VERTEX_SHADER, uLoc_isSkinned, gpuSkinned);

    for (int i = 0; i < 4; i++)
    {
        if (mat->textures[i] != NULL)
        {
            nTex* tex = mat->textures[i];
            C3D_Tex* texData = &tex->gpu;

            u8 blend = (tex->blendMode == TBM_NEAREST)
                           ? GPU_NEAREST
                           : GPU_LINEAR;

            C3D_TexBind(i, texData);

            C3D_TexSetWrap(
                texData,
                Return_RepeatMode(tex->repeatX),
                Return_RepeatMode(tex->repeatY));

            C3D_TexSetFilter(texData, blend, blend);
        }
    }

    C3D_Mtx modelMtx;
    // gCurrentModelMatrix as a C3D_Mtx
    modelMtx = NMatrix_ToC3D(&gCurrentModelMatrix);

    C3D_Mtx mvMtx;
    Mtx_Multiply(&mvMtx, &view, &modelMtx);

    // mvMtx into the vertex shader's uniform
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_modelView, &mvMtx);

    SetTetureMatrix(mat);

    // Material / combiner
    SetupCombiner(mat);

    C3D_BufInfo* bufInfo = C3D_GetBufInfo();
    BufInfo_Init(bufInfo);

    BufInfo_Add(
        bufInfo,
        mesh->gpu_vertices,
        sizeof(GpuVtxSkinned3ds),
        6,
        0x543210);

    // Alpha test: cutout drops pixels under half alpha, transparent the fully
    // invisible ones, so they write no depth and hide nothing behind them.
    if (mat->blendMode == BLEND_MODE_CUTOUT)
    {
        C3D_AlphaTest(true, GPU_GEQUAL, 128);
    }
    else if (mat->blendMode == BLEND_MODE_TRANSPARENT)
    {
        C3D_AlphaTest(true, GPU_GREATER, 0);
    }
    else
    {
        C3D_AlphaTest(false, GPU_ALWAYS, 0);
    }

    // the material's side (counter-clockwise is the front, as in Blender)
    {
        u8 cull = Material_CullFor(mat);
        C3D_CullFace(cull == MAT_CULL_NONE ? GPU_CULL_NONE : (cull == MAT_CULL_BACK ? GPU_CULL_BACK_CCW : GPU_CULL_FRONT_CCW));
    }

    C3D_DrawElements(
        GPU_TRIANGLES,
        mesh->index_count,
        C3D_UNSIGNED_SHORT,
        mesh->gpu_indices);

    C3D_AlphaTest(false, GPU_ALWAYS, 0); // the HUD and others expect it off
    C3D_CullFace(GPU_CULL_NONE);         // and no culling
    C3D_BoolUnifSet(GPU_VERTEX_SHADER, uLoc_isSkinned, false);
    for (int i = 0; i < 3; i++)
    { // the HUD uses this shader too, with its own UVs
        if (mat->texGen[i] == MAT_TEXGEN_SPHERE)
        {
            C3D_Mtx plain;
            Mtx_Identity(&plain);
            C3D_BoolUnifSet(GPU_VERTEX_SHADER, uLoc_sphere[i], false);
            C3D_FVUnifMtx2x4(GPU_VERTEX_SHADER, uLoc_texMtx[i], &plain);
        }
    }
}

void Platform_SubMesh_Stream(nSubMesh* mesh, int vertexCount)
{
    // one buffer is enough: C3D_FrameBegin has waited for the last frame's draws
    ConvertVerticesSkinned3DS((GpuVtxSkinned3ds*)mesh->gpu_vertices, (nVtxSkinned*)mesh->vertices, vertexCount);
    GSPGPU_FlushDataCache(mesh->gpu_vertices, vertexCount * sizeof(GpuVtxSkinned3ds));
}

#define HEIGHT 240

void HUD_Begin(void)
{
    hudQuadCount = 0;

    C3D_Mtx identity;
    Mtx_Identity(&identity);

    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_modelView, &identity);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_projection, &orthoProjection);
}

/* The HUD's projection, for the next quads: the bottom screen's (3ds_main.c)
 * after the top's. The quads drawn so far stay (one flush for both screens). */
void HUD_UseProjection(const C3D_Mtx* projection)
{
    C3D_Mtx identity;
    Mtx_Identity(&identity);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_modelView, &identity);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_projection, projection);
}

void HUD_DrawQuad(nTex* tex, float x, float y, float width, float height)
{
    HUD_DrawQuadUV(tex, x, y, width, height, 0, 0, 1, 1, 255, 255, 255, 255);
}

void Hud_BeginSolidColor(u8 r, u8 g, u8 b, u8 a)
{
    n3ds_Hud_TevSetColor(0, r, g, b, a);
    C3D_TexEnv* env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_CONSTANT, GPU_CONSTANT, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);

    for (int i = 1; i < 6; i++)
    {
        DisableTevStage(i);
    }
}

void Hud_BeginTexture(nTex* tex)
{
    if (!tex)
    {
        Hud_BeginSolidColor(255, 255, 255, 255);
        return;
    }

    C3D_TexBind(0, &tex->gpu);
    C3D_TexSetWrap(&tex->gpu, Return_RepeatMode(tex->repeatX), Return_RepeatMode(tex->repeatY));

    // u8 filter = (tex->blendMode == TBM_NEAREST) ? GPU_NEAREST : GPU_LINEAR;
    C3D_TexSetFilter(&tex->gpu, GPU_NEAREST, GPU_NEAREST);

    C3D_TexEnv* env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvColor(env, 0xFFFFFFFF);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_CONSTANT, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);

    for (int i = 1; i < 6; i++)
    {
        DisableTevStage(i);
    }
}

void n3ds_Hud_TevSetColor(u8 stage, u8 r, u8 g, u8 b, u8 a)
{
    u32 color = ((u32)a << 24) |
                ((u32)b << 16) |
                ((u32)g << 8) |
                ((u32)r);
    C3D_TexEnv* env = C3D_GetTexEnv(stage);
    C3D_TexEnvColor(env, color);
}

/* One draw call for the quads since HUD_BatchBegin. Each draw call also sends the
 * texture and TEV setup, so a draw per letter filled the GPU command buffer
 * (svcBreak in GPUCMD_Add) with a text box and debug text on screen. */
static void HUD_DrawQuadRange(int first, int count)
{
    if (count <= 0)
    {
        return;
    }
    C3D_BufInfo* bufInfo = C3D_GetBufInfo();
    BufInfo_Init(bufInfo);
    BufInfo_Add(bufInfo, hudGpuVertices, sizeof(GpuVtx3ds), 4, 0x3210);
    C3D_DrawElements(GPU_TRIANGLES, count * 6, C3D_UNSIGNED_SHORT, &hudGpuIndices[first * 6]);
}

void HUD_BatchBegin(void)
{
    HUD_BatchEnd();
    hudBatchFirst = hudQuadCount;
}

void HUD_BatchEnd(void)
{
    if (hudBatchFirst < 0)
    {
        return;
    }
    HUD_DrawQuadRange(hudBatchFirst, hudQuadCount - hudBatchFirst);
    hudBatchFirst = -1;
}

void HUD_DrawQuadUV(nTex* tex, f32 x, f32 y, f32 width, f32 height, f32 u1, f32 v1, f32 u2, f32 v2, u8 r, u8 g, u8 b, u8 a)
{
    if (hudQuadCount >= MAX_HUD_QUADS)
    {
        return;
    }

    int quad = hudQuadCount;

    nVtx temp_vtx[4];
    u32 color = ((u32)a << 24) |
                ((u32)b << 16) |
                ((u32)g << 8) |
                ((u32)r);

    temp_vtx[0] = (nVtx)VTX(x, HEIGHT - y, 0.5f, 0, 0, 1, u1, v1, color);
    temp_vtx[1] = (nVtx)VTX(x + width, HEIGHT - y, 0.5f, 0, 0, 1, u2, v1, color);
    temp_vtx[2] = (nVtx)VTX(x + width, HEIGHT - y - height, 0.5f, 0, 0, 1, u2, v2, color);
    temp_vtx[3] = (nVtx)VTX(x, HEIGHT - y - height, 0.5f, 0, 0, 1, u1, v2, color);

    Flush_ConvertedVerticesForQuad(temp_vtx, quad);
    hudQuadCount++;
    if (hudBatchFirst < 0)
    {
        HUD_DrawQuadRange(quad, 1); // not in a run: drawn now
    }
}

/* hud.h: a filled quad on the screen, in the HUD's pass */
void Platform_Quad2D(const f32 x[4], const f32 y[4], u8 r, u8 g, u8 b, u8 a)
{
    if (hudQuadCount >= MAX_HUD_QUADS)
    {
        return;
    }
    Hud_BeginSolidColor(r, g, b, a);
    u32 color = ((u32)a << 24) | ((u32)b << 16) | ((u32)g << 8) | ((u32)r);
    nVtx v[4];
    for (int i = 0; i < 4; i++)
    {
        v[i] = (nVtx)VTX(x[i], HEIGHT - y[i], 0.5f, 0, 0, 1, 0, 0, color);
    }
    int quad = hudQuadCount;
    Flush_ConvertedVerticesForQuad(v, quad);

    C3D_BufInfo* bufInfo = C3D_GetBufInfo();
    BufInfo_Init(bufInfo);
    BufInfo_Add(bufInfo, hudGpuVertices, sizeof(GpuVtx3ds), 4, 0x3210);
    C3D_DrawElements(GPU_TRIANGLES, 6, C3D_UNSIGNED_SHORT, &hudGpuIndices[quad * 6]);
    hudQuadCount++;
}

/* debug_draw.h: one line on the screen (a thin quad), in the HUD's pass */
void Platform_DebugLine2D(f32 x0, f32 y0, f32 x1, f32 y1, f32 thick, u8 r, u8 g, u8 b, u8 a)
{
    f32 dx = x1 - x0, dy = y1 - y0;
    f32 len = sqrtf(dx * dx + dy * dy);
    if (len < 0.01f)
    {
        return;
    }
    // half the thickness, at right angles (same turn as HUD_DrawQuadUV's corners)
    f32 nx = dy / len * thick * 0.5f, ny = -dx / len * thick * 0.5f;
    f32 xs[4] = { x0 + nx, x1 + nx, x1 - nx, x0 - nx };
    f32 ys[4] = { y0 + ny, y1 + ny, y1 - ny, y0 - ny };
    Platform_Quad2D(xs, ys, r, g, b, a);
}

static u64 sLastTime;
void Platform_InitTime(void)
{
    sLastTime = osGetTime();
}

f32 Platform_GetDeltaTime(void)
{
    u64 now = osGetTime();
    u64 elapsed = now - sLastTime;
    sLastTime = now;
    return (f32)elapsed / 1000.0f;
}

/* ---------------------------------------------------------------- screen effects (postfx.h)
 * 3DS: the world is drawn into a texture laid out like the top screen's
 * framebuffer (240 x 400 in a 256 x 512 texture, the same tilted projection),
 * then copied back to the screen pixel for pixel through the effect's TEV
 * stages: a quad in clip space with no projection, so screen pixel (x, y)
 * reads texel (x, y). */
#include "postfx.h"

#define POSTFX_FB_W 240
#define POSTFX_FB_H 400
#define POSTFX_TEX_W 256
#define POSTFX_TEX_H 512
// 1 if the picture comes out upside down (texture rows the other way round)
#define POSTFX_FLIP_T 0

typedef struct
{
    C3D_Tex tex;
    C3D_RenderTarget* rt;
    u16 fbW, fbH; // the part in use (the screen's layout, scaled)
    nTex n;
} Pfx3ds;

static Pfx3ds sPfx[POSTFX_LEVELS + 1]; // 0 = the picture (with depth), 1.. = levels
static C3D_RenderTarget* sPostScreen = NULL;
static GpuVtx3ds* sPostVtx = NULL;
static u16* sPostIdx = NULL;

static bool Pfx_Make(Pfx3ds* p, int level)
{
    if (p->rt != NULL)
    {
        return true;
    }
    if (!C3D_TexInitVRAM(&p->tex, POSTFX_TEX_W >> level, POSTFX_TEX_H >> level, GPU_RGBA8))
    {
        return false;
    }
    p->rt = C3D_RenderTargetCreateFromTex(&p->tex, GPU_TEXFACE_2D, 0, level == 0 ? GPU_RB_DEPTH24_STENCIL8 : -1);
    if (p->rt == NULL)
    {
        C3D_TexDelete(&p->tex);
        return false;
    }
    C3D_TexSetFilter(&p->tex, GPU_LINEAR, GPU_LINEAR); // halving = a 2x2 average
    C3D_TexSetWrap(&p->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    p->fbW = POSTFX_FB_W >> level;
    p->fbH = POSTFX_FB_H >> level;
    memset(&p->n, 0, sizeof(p->n));
    p->n.gpu = p->tex;
    p->n.uploaded = 1;
    return true;
}

static bool PostFx_Init3DS(void)
{
    if (!Pfx_Make(&sPfx[0], 0))
    {
        return false;
    }
    if (sPostVtx != NULL)
    {
        return true;
    }
    // one quad for all: every level uses the same share of its texture (240/256, 400/512)
    sPostVtx = (GpuVtx3ds*)linearAlloc(4 * sizeof(GpuVtx3ds));
    sPostIdx = (u16*)linearAlloc(6 * sizeof(u16));
    const f32 su = (f32)POSTFX_FB_W / POSTFX_TEX_W;
    const f32 tv = (f32)POSTFX_FB_H / POSTFX_TEX_H;
    const f32 pos[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    const f32 uv[4][2] = { { 0, 0 }, { su, 0 }, { su, tv }, { 0, tv } };
    for (int i = 0; i < 4; i++)
    {
        GpuVtx3ds* v = &sPostVtx[i];
        memset(v, 0, sizeof(*v));
        v->x = pos[i][0];
        v->y = pos[i][1];
        v->z = -0.5f;
        v->nz = 1.0f;
        v->s = uv[i][0];
        v->t = POSTFX_FLIP_T ? (tv - uv[i][1]) : uv[i][1];
        v->r = v->g = v->b = v->a = 1.0f;
    }
    const u16 idx[6] = { 0, 1, 2, 0, 2, 3 };
    memcpy(sPostIdx, idx, sizeof(idx));
    GSPGPU_FlushDataCache(sPostVtx, 4 * sizeof(GpuVtx3ds));
    GSPGPU_FlushDataCache(sPostIdx, 32);
    return true;
}

/* src through mat over the whole viewport of the target drawn on now */
static void Pfx_DrawQuad3DS(nTex* src, nMaterial* mat, bool add)
{
    mat->textures[0] = src;
    C3D_TexBind(0, &src->gpu);

    C3D_Mtx identity;
    Mtx_Identity(&identity);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_modelView, &identity);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_projection, &identity);
    C3D_BoolUnifSet(GPU_VERTEX_SHADER, uLoc_isSkinned, false);

    SetTetureMatrix(mat);
    SetupCombiner(mat);

    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    if (add)
    {
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ONE, GPU_ONE);
    }
    else
    {
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    }

    C3D_BufInfo* bufInfo = C3D_GetBufInfo();
    BufInfo_Init(bufInfo);
    BufInfo_Add(bufInfo, sPostVtx, sizeof(GpuVtx3ds), 4, 0x3210);
    C3D_DrawElements(GPU_TRIANGLES, 6, C3D_UNSIGNED_SHORT, sPostIdx);
}

nTex* Platform_Pfx_Level(int level)
{
    return &sPfx[level].n;
}

void Platform_Pfx_Pass(nTex* src, int level, nMaterial* mat)
{
    Pfx3ds* p = &sPfx[level];
    if (!Pfx_Make(p, level))
    {
        return;
    }
    C3D_FrameDrawOn(p->rt);
    C3D_SetViewport(0, 0, p->fbW, p->fbH);
    Pfx_DrawQuad3DS(src, mat, false);
}

void Platform_Pfx_AddInto(int level, nTex* src, nMaterial* mat)
{
    Pfx3ds* p = &sPfx[level];
    if (p->rt == NULL)
    {
        return;
    }
    C3D_FrameDrawOn(p->rt); // what it holds stays
    C3D_SetViewport(0, 0, p->fbW, p->fbH);
    Pfx_DrawQuad3DS(src, mat, true);
}

void Platform_Pfx_Screen(nTex* src, nMaterial* mat, bool add)
{
    C3D_FrameDrawOn(sPostScreen);
    Pfx_DrawQuad3DS(src, mat, add);
}

bool Platform_PostFx_Begin(void* screenTarget, u32 clearColor)
{
    if (!PostFx_Active() || !PostFx_Init3DS())
    {
        return false;
    }
    sPostScreen = (C3D_RenderTarget*)screenTarget;
    C3D_RenderTargetClear(sPfx[0].rt, C3D_CLEAR_ALL, clearColor, 0);
    C3D_FrameDrawOn(sPfx[0].rt);
    C3D_SetViewport(0, 0, POSTFX_FB_W, POSTFX_FB_H); // the screen's part of the texture
    return true;
}

void Platform_PostFx_End(void)
{
    if (sPostScreen == NULL)
    {
        return;
    }
    PostFx_Compose(&sPfx[0].n);

    // back to what the HUD expects: the screen, normal blending, depth
    C3D_FrameDrawOn(sPostScreen);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
    C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
}

void Platform_Tex_EnsureUploaded(nTex* tex)
{
    if (tex != NULL && tex->gpu.data == NULL) // the same test as the mesh upload
    {
        Load_RawTex(tex, 0, 0);
    }
}
