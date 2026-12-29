#include "debug_stats.h"
#include <gccore.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wiiuse/wpad.h>
#include "gfx.h"
#include <ogc/tpl.h>
#include <ogc/lwp_watchdog.h>
#include <ogcsys.h>
#include "matrix.h"

static nVtx gSkinnedVertices[MAX_SKINNED_VERTICES] __attribute__((aligned(32)));

u8 Return_RepeatMode(u8 input)
{
    static const u8 table[] = {
        [TRM_REPEAT] = GX_REPEAT,
        [TRM_MIRROR] = GX_MIRROR,
        [TRM_CLAMP] = GX_CLAMP,
    };

    return table[input];
}

void Platform_Tex_Init(nTex* tex, u8 flipX, u8 flipY)
{
    if (tex->uploaded)
    {
        return;
    }

    int width = tex->width;
    int height = tex->height;

    int blocksX = (width + 3) / 4;
    int blocksY = (height + 3) / 4;
    u32 texSize = blocksX * blocksY * 64;

    tex->convertedData = memalign(32, texSize);
    memset(tex->convertedData, 0, texSize);

    u8* dest = (u8*)tex->convertedData;
    const u8* src = tex->data;

    for (int by = 0; by < blocksY; by++)
    {
        for (int bx = 0; bx < blocksX; bx++)
        {
            for (int py = 0; py < 4; py++)
            {
                for (int px = 0; px < 4; px++)
                {
                    int rawX = bx * 4 + px;
                    int rawY = by * 4 + py;

                    int pixelX = flipX ? (width - 1 - rawX) : rawX;
                    int pixelY = flipY ? (height - 1 - rawY) : rawY;

                    u8 r = 0, g = 0, b = 0, a = 255;

                    if (pixelX < width && pixelY < height)
                    {
                        int srcIndex = (pixelY * width + pixelX) * 4;
                        r = src[srcIndex + 0];
                        g = src[srcIndex + 1];
                        b = src[srcIndex + 2];
                        a = src[srcIndex + 3];
                    }

                    int pixelOffset = (py * 4 + px);

                    dest[pixelOffset * 2 + 0] = a;
                    dest[pixelOffset * 2 + 1] = r;

                    dest[32 + pixelOffset * 2 + 0] = g;
                    dest[32 + pixelOffset * 2 + 1] = b;
                }
            }
            dest += 64;
        }
    }

    u8 repX = Return_RepeatMode(tex->repeatX);
    u8 repY = Return_RepeatMode(tex->repeatY);
    // GX can only repeat/mirror power-of-two sizes; on real hardware anything else
    // samples garbage (Dolphin does not care). E.g. font3.png is 256x168.
    if ((width & (width - 1)) != 0)
        repX = GX_CLAMP;
    if ((height & (height - 1)) != 0)
        repY = GX_CLAMP;
    GX_InitTexObj(&tex->gpu, tex->convertedData, width, height, GX_TF_RGBA8, repX, repY, GX_FALSE);

    u8 blendMode = tex->blendMode == TBM_LINEAR ? GX_LINEAR : GX_NEAR;
    GX_InitTexObjFilterMode(&tex->gpu, blendMode, blendMode);

    DCFlushRange(tex->convertedData, texSize);
    // The texture cache may hold an old texture that used this memory before.
    GX_InvalidateTexAll();
    tex->uploaded = 1;
}

void Platform_SetMtx(Vec3f pos, Vec3s rot, Vec3f scale)
{
    Mtx trans;
    Mtx rotX;
    Mtx rotY;
    Mtx rotZ;
    Mtx scle;
    Mtx temp;
    Mtx model;

    // Translation
    guMtxIdentity(trans);
    guMtxTrans(trans, pos.x, pos.y, pos.z);

    // Rotation
    guMtxRotRad(rotX, 'X', rot.x * (M_PI / 32768.0f));
    guMtxRotRad(rotY, 'Y', rot.y * (M_PI / 32768.0f));
    guMtxRotRad(rotZ, 'Z', rot.z * (M_PI / 32768.0f));

    // Scale
    guMtxIdentity(scle);
    guMtxScale(scle, scale.x, scale.y, scale.z);

    // Model = T * Rz * Ry * Rx * S
    guMtxConcat(rotZ, rotY, temp);
    guMtxConcat(temp, rotX, model);
    guMtxConcat(model, scle, temp);
    guMtxConcat(trans, temp, model);

    gCurrentModelMatrix = GX_ToNMatrix(&model);
}

void Platform_SubMesh_Init(nSubMesh* mesh)
{
    if (!mesh || mesh->is_initialized)
    {
        return;
    }

    nMaterial* mat = mesh->material;

    size_t vtxSize = mesh->vertex_count * sizeof(nVtx);
    size_t allocSize = (vtxSize + 31) & ~31;

    mesh->skinned_vertices = (nVtx*)memalign(32, allocSize);

    if (!mesh->skinned_vertices)
    {
        return;
    }

    // Static meshes: copy original vertices into GX buffer
    if (!mesh->skinned)
    {
        nVtxSkinned* src = (nVtxSkinned*)mesh->vertices;

        for (int i = 0; i < mesh->vertex_count; i++)
        {
            mesh->skinned_vertices[i] = src[i].vtx;
        }
    }

    DCFlushRange(mesh->skinned_vertices, allocSize);

    // Flush original vertex and index data
    size_t sourceSize =
        (mesh->vertex_count * sizeof(nVtxSkinned) + 31) & ~31;

    size_t indexSize =
        (mesh->index_count * sizeof(u16) + 31) & ~31;

    DCFlushRange(mesh->vertices, sourceSize);
    DCFlushRange(mesh->indices, indexSize);

    for (int i = 0; i < 3; i++)
    {
        if (mat->textures[i])
        {
            Platform_Tex_Init(mat->textures[i], 0, 1);
        }
    }

    mesh->is_initialized = 1;
}

/*
 * Skinning on Wii, fed to GX the efficient way:
 *  - the skin matrix (bone world * inverse bind) is made once per palette bone,
 *    not once per vertex and weight;
 *  - every skinned draw writes into its own part of a per-frame arena, so
 *    skinning never waits for the GPU to let go of a buffer, and two actors
 *    with the same model each keep their own pose. The arena is handed out
 *    again when the frame is done (Wii_FrameDone, after the frame's
 *    GX_DrawDone in wii_main.c).
 */
#define WII_SKIN_ARENA_SIZE (4 * 1024 * 1024)
#define WII_SKIN_MAX_PALETTE 256

static u8* sSkinArena;
static u32 sSkinArenaUsed;

void Wii_FrameDone(void)
{
    sSkinArenaUsed = 0;
}

static nVtx* Wii_SkinArenaAlloc(u32 size)
{
    if (sSkinArena == NULL)
    {
        sSkinArena = (u8*)memalign(32, WII_SKIN_ARENA_SIZE);
        if (sSkinArena == NULL)
            return NULL;
    }
    size = (size + 31) & ~31;
    if (sSkinArenaUsed + size > WII_SKIN_ARENA_SIZE)
    {
        return NULL;
    }
    nVtx* p = (nVtx*)(sSkinArena + sSkinArenaUsed);
    sSkinArenaUsed += size;
    return p;
}

/* Skins the submesh into dst. */
static void Wii_SkinInto(nSubMesh* mesh, nSkeleton* skel, nVtx* dst)
{
    static nMtx skinMtx[WII_SKIN_MAX_PALETTE];
    static u8 skinValid[WII_SKIN_MAX_PALETTE];

    int paletteCount = mesh->bone_count;
    if (paletteCount > WII_SKIN_MAX_PALETTE)
        paletteCount = WII_SKIN_MAX_PALETTE;

    for (int p = 0; p < paletteCount; p++)
    {
        int boneIndex = mesh->bone_palette[p];
        skinValid[p] = (boneIndex >= 0 && boneIndex < skel->bone_count);
        if (skinValid[p])
        {
            nBone* bone = &skel->bones[boneIndex];
            nMtx_Multiply(&skinMtx[p], &bone->world, &bone->inverseBind);
        }
    }

    const nVtxSkinned* src = (const nVtxSkinned*)mesh->vertices;

    for (int i = 0; i < mesh->vertex_count; i++)
    {
        const nVtxSkinned* in = &src[i];
        nVtx* out = &dst[i];

        f32 x = in->vtx.x, y = in->vtx.y, z = in->vtx.z;
        f32 ox = in->vtx.nx, oy = in->vtx.ny, oz = in->vtx.nz;

        f32 px = 0.0f, py = 0.0f, pz = 0.0f;
        f32 nx = 0.0f, ny = 0.0f, nz = 0.0f;
        f32 totalWeight = 0.0f;

        for (int j = 0; j < 4; j++)
        {
            u8 w8 = in->weights[j];
            int p = in->bones[j];
            if (w8 == 0 || p >= paletteCount || !skinValid[p])
                continue;

            f32 w = (f32)w8;
            const nMtx* m = &skinMtx[p];

            px += (m->m[0][0] * x + m->m[0][1] * y + m->m[0][2] * z + m->m[0][3]) * w;
            py += (m->m[1][0] * x + m->m[1][1] * y + m->m[1][2] * z + m->m[1][3]) * w;
            pz += (m->m[2][0] * x + m->m[2][1] * y + m->m[2][2] * z + m->m[2][3]) * w;

            nx += (m->m[0][0] * ox + m->m[0][1] * oy + m->m[0][2] * oz) * w;
            ny += (m->m[1][0] * ox + m->m[1][1] * oy + m->m[1][2] * oz) * w;
            nz += (m->m[2][0] * ox + m->m[2][1] * oy + m->m[2][2] * oz) * w;

            totalWeight += w;
        }

        if (totalWeight > 0.0f)
        {
            f32 inv = 1.0f / totalWeight;
            out->x = px * inv;
            out->y = py * inv;
            out->z = pz * inv;
            // GX normalizes nothing: keep the normal unit length for lighting.
            f32 len2 = nx * nx + ny * ny + nz * nz;
            f32 invLen = (len2 > 1e-12f) ? 1.0f / sqrtf(len2) : 0.0f;
            out->nx = nx * invLen;
            out->ny = ny * invLen;
            out->nz = nz * invLen;
        }
        else
        {
            out->x = x;
            out->y = y;
            out->z = z;
            out->nx = ox;
            out->ny = oy;
            out->nz = oz;
        }

        out->s = in->vtx.s;
        out->t = in->vtx.t;
        out->rgba = in->vtx.rgba;
    }

    DCFlushRange(dst, (mesh->vertex_count * sizeof(nVtx) + 31) & ~31);
    // The GPU's vertex cache may still hold old vertices (real hardware only; Dolphin hides it).
    GX_InvVtxCache();
}

/* Kept for other callers: skins into the submesh's own buffer (waits for the GPU first). */
void Platform_SubMesh_Skin(nSubMesh* mesh, nSkeleton* skel)
{
    GX_DrawDone();
    Wii_SkinInto(mesh, skel, mesh->skinned_vertices);
}

/*
 * The submesh's indices as a GX display list, built once: drawing it is one
 * GX_CallDispList instead of the CPU writing 4 indices per vertex into the
 * FIFO every frame. The list holds indices only, so it works for skinned
 * meshes too (their arrays are set again before each call).
 */
static void Wii_BuildDisplayList(nSubMesh* mesh)
{
    // Written by hand, not recorded with GX_BeginDispList: recording moves the
    // CPU's FIFO to the list and back, and doing that in the middle of a frame
    // hangs a real Wii (Dolphin does not mind). The format is simple: the
    // GX_Begin command (primitive | vertex format, then the vertex count) and
    // 4 u16 indices per vertex (position, normal, tex coord, color), padded with
    // NOPs to 32 bytes.
    u32 used = 3 + (u32)mesh->index_count * 4 * sizeof(u16);
    u32 size = (used + 31) & ~31;

    u8* dl = memalign(32, size);
    if (dl == NULL)
        return;

    u8* p = dl;
    *p++ = GX_TRIANGLES | (GX_VTXFMT0 & 7);
    *p++ = (u8)(mesh->index_count >> 8);
    *p++ = (u8)mesh->index_count;
    for (int i = 0; i < mesh->index_count; i++)
    {
        u16 idx = mesh->indices[i];
        for (int k = 0; k < 4; k++)
        {
            *p++ = (u8)(idx >> 8);
            *p++ = (u8)idx;
        }
    }
    memset(p, 0, dl + size - p); // GX_NOP
    DCFlushRange(dl, size);

    mesh->displayList = dl;
    mesh->displayListSize = size;
}

static void NMatrix_ToWiiMtx(const nMatrix* src, Mtx dst)
{
    dst[0][0] = src->m0;
    dst[0][1] = src->m4;
    dst[0][2] = src->m8;
    dst[0][3] = src->m12;
    dst[1][0] = src->m1;
    dst[1][1] = src->m5;
    dst[1][2] = src->m9;
    dst[1][3] = src->m13;
    dst[2][0] = src->m2;
    dst[2][1] = src->m6;
    dst[2][2] = src->m10;
    dst[2][3] = src->m14;
}

/* Actor colors per K register (see nwii.h). They stay until the actor sets a
 * new one, the same as the K register did before. */
GXColor gTevOverrideColors[NWII_OVERRIDE_COUNT];
bool gTevOverrideEnabled[NWII_OVERRIDE_COUNT];

void Platform_SubMesh_Draw(nSubMesh* mesh, nMaterial* mat, nSkeleton* skel)
{
    if (!mesh || !mesh->is_initialized || !mat)
    {
        return;
    }
    NE_COUNT_DRAW(mesh->index_count / 3); // the F4 / L+R+START overlay

    nVtx* vtx = mesh->skinned_vertices;

    if (mesh->skinned && skel)
    {
        nVtx* frameVtx = Wii_SkinArenaAlloc(mesh->vertex_count * sizeof(nVtx));
        if (frameVtx != NULL)
        {
            Wii_SkinInto(mesh, skel, frameVtx);
            vtx = frameVtx;
        }
        else
        {
            Platform_SubMesh_Skin(mesh, skel); // arena full: the old way
        }
    }

    GX_SetArray(GX_VA_POS, &vtx[0].x, sizeof(nVtx));
    GX_SetArray(GX_VA_NRM, &vtx[0].nx, sizeof(nVtx));
    GX_SetArray(GX_VA_TEX0, &vtx[0].s, sizeof(nVtx));
    GX_SetArray(GX_VA_CLR0, &vtx[0].rgba, sizeof(nVtx));

    for (int i = 0; i < 3; i++)
    {
        nTex* tex = mat->textures[i];
        if (tex && tex->uploaded)
        {
            GX_LoadTexObj(&tex->gpu, GX_TEXMAP0 + i);
        }
    }

    Mtx modelMtx;
    NMatrix_ToWiiMtx(&gCurrentModelMatrix, modelMtx);

    Mtx mvMtx;
    guMtxConcat(view, modelMtx, mvMtx);

    GX_LoadPosMtxImm(mvMtx, GX_PNMTX0);
    GX_SetCurrentMtx(GX_PNMTX0);

    Mtx nrmMtx;
    bool hasNrm = guMtxInverse(mvMtx, nrmMtx);
    if (hasNrm)
    {
        guMtxTranspose(nrmMtx, nrmMtx);
        GX_LoadNrmMtxImm(nrmMtx, GX_PNMTX0);
    }

    SetTextureMatrix(mat, hasNrm ? nrmMtx : NULL);
    if (mat->wii)
    {
        SetupCombinerWii(mat); // native Wii material from the .nmat
    }
    else
    {
        SetupCombiner(mat); // automatic translation of the 3DS stages
    }

    // the material's side. GX calls the clockwise side the front, the opposite of
    // Blender and OpenGL: our back is GX's front.
    {
        u8 cull = Material_CullFor(mat);
        GX_SetCullMode(cull == MAT_CULL_NONE ? GX_CULL_NONE : (cull == MAT_CULL_BACK ? GX_CULL_FRONT : GX_CULL_BACK));
    }

    // Alpha blending for every mesh, the same as PC (BeginBlendMode(BLEND_ALPHA))
    // and 3DS (citro3d default). Without this, blending was only on for the first
    // mesh after init/HUD, because the end of this function turns it off.
    GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);

    // Alpha test: cutout drops pixels under half alpha, transparent drops the fully
    // invisible ones, so they write no depth and hide nothing behind them. The depth
    // test must then run after texturing (ZCompLoc false), or depth is written
    // before the alpha test has said no.
    if (mat->blendMode == BLEND_MODE_CUTOUT)
    {
        GX_SetAlphaCompare(GX_GEQUAL, 128, GX_AOP_AND, GX_ALWAYS, 0);
        GX_SetZCompLoc(GX_FALSE);
    }
    else if (mat->blendMode == BLEND_MODE_TRANSPARENT)
    {
        GX_SetAlphaCompare(GX_GREATER, 0, GX_AOP_AND, GX_ALWAYS, 0);
        GX_SetZCompLoc(GX_FALSE);
    }
    else
    {
        GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
        GX_SetZCompLoc(GX_TRUE);
    }

    if (mesh->displayList == NULL && !mesh->stream)
    {
        Wii_BuildDisplayList(mesh);
    }

    if (mesh->displayList != NULL)
    {
        GX_CallDispList(mesh->displayList, mesh->displayListSize);
    }
    else
    {
        GX_Begin(GX_TRIANGLES, GX_VTXFMT0, mesh->index_count);
        for (int i = 0; i < mesh->index_count; i++)
        {
            u16 idx = mesh->indices[i];
            GX_Position1x16(idx);
            GX_Normal1x16(idx);
            GX_TexCoord1x16(idx);
            GX_Color1x16(idx);
        }
        GX_End();
    }
    // Wait for the GPU after every submesh. Without it a real Wii hangs in the
    // first frame (Dolphin does not): drawing the next submeshes while the GPU
    // is still on this one goes wrong somewhere, cause not found yet (tested on
    // hardware 2026-12-26: not the display lists, the audio or the culling).
    // It costs the CPU's head start on the GPU; finding the cause would win it back.
    GX_DrawDone();

    GX_SetCullMode(GX_CULL_NONE); // everything else draws both sides
    GX_SetAlphaUpdate(GX_TRUE);
    GX_SetZCompLoc(GX_TRUE);

    GX_SetBlendMode(
        GX_BM_NONE,
        GX_BL_ONE,
        GX_BL_ZERO,
        0);

    GX_SetAlphaCompare(
        GX_ALWAYS,
        0,
        GX_AOP_AND,
        GX_ALWAYS,
        0);

}

void Platform_SubMesh_Stream(nSubMesh* mesh, int vertexCount)
{
    // one buffer is enough: every submesh waits for the GPU (GX_DrawDone above)
    const nVtxSkinned* v = (const nVtxSkinned*)mesh->vertices;
    for (int i = 0; i < vertexCount; i++)
    {
        mesh->skinned_vertices[i] = v[i].vtx;
    }
    DCFlushRange(mesh->skinned_vertices, vertexCount * sizeof(nVtx));
    GX_InvVtxCache();
}

static u64 sLastTime;

void Platform_InitTime(void)
{
    sLastTime = gettime();
}

f32 Platform_GetDeltaTime(void)
{
    static u64 lastTime = 0;

    u64 currentTime = gettime();

    if (lastTime == 0)
    {
        lastTime = currentTime;
        return 0.016f;
    }

    u64 elapsed = currentTime - lastTime;
    lastTime = currentTime;

    f32 deltaTime = (f32)elapsed / ((f32)TB_TIMER_CLOCK * 1000.0f); // TB_TIMER_CLOCK = ticks per millisecond

    if (deltaTime <= 0.0f || deltaTime > 0.25f)
    {
        deltaTime = 0.016f;
    }

    return deltaTime;
}
/* ---------------------------------------------------------------- screen effects (postfx.h)
 * Wii: the world is drawn as always; then the EFB is copied to a texture
 * (GX_CopyTex) and a quad over the screen draws it back with the effect's
 * material (its nWiiMaterial, or the 3DS stages translated). */
#include "postfx.h"
#include <malloc.h>

typedef struct
{
    u8* buf;
    u32 size;
    u16 w, h;
    nTex tex;
} WiiPfxTex;

static WiiPfxTex sPfx[POSTFX_LEVELS + 1]; // 0 = the picture, 1.. = levels

/* the EFB's top left w x h -> t (a linear-filtered RGBA8 texture); the EFB keeps it */
static void Pfx_CopyEfb(WiiPfxTex* t, u16 w, u16 h)
{
    u32 size = GX_GetTexBufferSize(w, h, GX_TF_RGBA8, GX_FALSE, 0);
    if (t->buf == NULL || t->size < size)
    {
        free(t->buf);
        t->buf = (u8*)memalign(32, size);
        t->size = t->buf ? size : 0;
        if (t->buf == NULL)
        {
            return;
        }
        DCInvalidateRange(t->buf, size); // no dirty CPU lines over what the GPU writes
    }
    t->w = w;
    t->h = h;

    GX_SetTexCopySrc(0, 0, w, h);
    GX_SetTexCopyDst(w, h, GX_TF_RGBA8, GX_FALSE);
    GX_CopyTex(t->buf, GX_FALSE);
    GX_PixModeSync();
    GX_InvalidateTexAll();

    memset(&t->tex, 0, sizeof(t->tex));
    GX_InitTexObj(&t->tex.gpu, t->buf, w, h, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GX_InitTexObjLOD(&t->tex.gpu, GX_LINEAR, GX_LINEAR, 0.0f, 0.0f, 0.0f, GX_FALSE, GX_FALSE, GX_ANISO_1);
    t->tex.width = w;
    t->tex.height = h;
    t->tex.uploaded = 1;
}

/* src through mat as a w x h quad at the EFB's top left */
static void Pfx_DrawQuad(nTex* src, nMaterial* mat, f32 w, f32 h, bool add)
{
    mat->textures[0] = src;

    Mtx44 ortho;
    guOrtho(ortho, 0, rmode->efbHeight, 0, rmode->fbWidth, 0, 1000);
    GX_LoadProjectionMtx(ortho, GX_ORTHOGRAPHIC);
    Mtx identity;
    guMtxIdentity(identity);
    GX_LoadPosMtxImm(identity, GX_PNMTX0);

    GX_LoadTexObj(&src->gpu, GX_TEXMAP0);
    SetTextureMatrix(mat, NULL);
    if (mat->wii)
    {
        SetupCombinerWii(mat);
    }
    else
    {
        SetupCombiner(mat);
    }

    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    if (add)
    {
        GX_SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_COPY);
    }
    else
    {
        GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_COPY);
    }
    GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
    GX_SetCullMode(GX_CULL_NONE);

    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetVtxAttrFmt(GX_VTXFMT3, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT3, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT3, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);

    GX_Begin(GX_QUADS, GX_VTXFMT3, 4);
    GX_Position3f32(0.0f, 0.0f, 0.0f);
    GX_Color4u8(255, 255, 255, 255);
    GX_TexCoord2f32(0.0f, 0.0f);
    GX_Position3f32(w, 0.0f, 0.0f);
    GX_Color4u8(255, 255, 255, 255);
    GX_TexCoord2f32(1.0f, 0.0f);
    GX_Position3f32(w, h, 0.0f);
    GX_Color4u8(255, 255, 255, 255);
    GX_TexCoord2f32(1.0f, 1.0f);
    GX_Position3f32(0.0f, h, 0.0f);
    GX_Color4u8(255, 255, 255, 255);
    GX_TexCoord2f32(0.0f, 1.0f);
    GX_End();
}

nTex* Platform_Pfx_Level(int level)
{
    return &sPfx[level].tex;
}

/* level sizes: halved and kept to whole 4x4 texture tiles */
static u16 Pfx_LevelSize(u16 full, int level)
{
    u16 v = (u16)((full >> level) & ~3);
    return v < 4 ? 4 : v;
}

void Platform_Pfx_Pass(nTex* src, int level, nMaterial* mat)
{
    u16 w = Pfx_LevelSize(rmode->fbWidth, level);
    u16 h = Pfx_LevelSize(rmode->efbHeight, level);
    Pfx_DrawQuad(src, mat, w, h, false); // drawn over the corner of the EFB (the picture is saved)
    Pfx_CopyEfb(&sPfx[level], w, h);
}

void Platform_Pfx_Screen(nTex* src, nMaterial* mat, bool add)
{
    Pfx_DrawQuad(src, mat, rmode->fbWidth, rmode->efbHeight, add);
}

/* level as it is, src added over it, copied back into level (the EFB's corner) */
void Platform_Pfx_AddInto(int level, nTex* src, nMaterial* mat)
{
    WiiPfxTex* t = &sPfx[level];
    if (t->buf == NULL)
    {
        return;
    }
    Pfx_DrawQuad(&t->tex, mat, t->w, t->h, false);
    Pfx_DrawQuad(src, mat, t->w, t->h, true);
    Pfx_CopyEfb(t, t->w, t->h);
}

bool Platform_PostFx_Begin(void)
{
    return PostFx_Active();
}

void Platform_PostFx_End(void)
{
    if (!PostFx_Active())
    {
        return;
    }

    // copies without the display copy's deflicker filter
    GX_SetCopyFilter(GX_FALSE, NULL, GX_FALSE, NULL);
    Pfx_CopyEfb(&sPfx[0], rmode->fbWidth, rmode->efbHeight);
    if (sPfx[0].buf != NULL)
    {
        PostFx_Compose(&sPfx[0].tex);
    }
    GX_SetCopyFilter(rmode->aa, rmode->sample_pattern, GX_TRUE, rmode->vfilter);

    // what comes after (the HUD) expects normal texture channels and blending
    for (int i = 0; i < GX_MAX_TEVSTAGE; i++)
    {
        GX_SetTevSwapMode(GX_TEVSTAGE0 + i, GX_TEV_SWAP0, GX_TEV_SWAP0);
    }
    GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_COPY);
    GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
}

void Platform_Tex_EnsureUploaded(nTex* tex)
{
    if (tex != NULL)
    {
        Platform_Tex_Init(tex, 0, 1); // the same as a mesh's textures; once (tex->uploaded)
    }
}

/* hud.h: a filled quad on the screen, in the HUD's pass */
void Platform_Quad2D(const f32 x[4], const f32 y[4], u8 r, u8 g, u8 b, u8 a)
{
    UI_BeginTextured(NULL); // the 2D view and the vertex format
    GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
    GX_Begin(GX_QUADS, GX_VTXFMT2, 4);
    for (int i = 0; i < 4; i++)
    {
        GX_Position3f32(x[i], y[i], 0.0f);
        GX_Color4u8(r, g, b, a);
        GX_TexCoord2f32(0.0f, 0.0f);
    }
    GX_End();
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
    // half the thickness, at right angles (same turn as the HUD's quads)
    f32 nx = dy / len * thick * 0.5f, ny = -dx / len * thick * 0.5f;
    f32 xs[4] = { x0 + nx, x1 + nx, x1 - nx, x0 - nx };
    f32 ys[4] = { y0 + ny, y1 + ny, y1 - ny, y0 - ny };
    Platform_Quad2D(xs, ys, r, g, b, a);
}
