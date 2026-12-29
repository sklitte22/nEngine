#include "effect_quads.h"
#include <stdlib.h>
#include <string.h>
#include "matrix.h"

static nVtxSkinned* sVtx; // 4 a quad
static int sQuads;
static nSubMesh sSub;
static nMaterial sMat;

static bool EffectQuads_Alloc(void)
{
    if (sVtx == NULL)
    {
        sVtx = (nVtxSkinned*)calloc(EFFECT_QUADS_MAX * 4, sizeof(nVtxSkinned));
    }
    return sVtx != NULL;
}

static bool EffectQuads_Upload(void)
{
    static bool sTried = false;
    if (sTried)
    {
        return sSub.indices != NULL;
    }
    sTried = true;

    u16* idx = (u16*)malloc(EFFECT_QUADS_MAX * 6 * sizeof(u16));
    if (idx == NULL)
    {
        return false;
    }
    for (int q = 0; q < EFFECT_QUADS_MAX; q++)
    {
        static const u8 kCorner[6] = { 0, 1, 2, 0, 2, 3 };
        for (int i = 0; i < 6; i++)
        {
            idx[q * 6 + i] = (u16)(q * 4 + kCorner[i]);
        }
    }

    // one stage: the vertex color as it is (the sources and functions are 0:
    // PRIMARY_COLOR, REPLACE)
    sMat.tevStages = 1;
    sMat.blendMode = BLEND_MODE_TRANSPARENT;
    sMat.cullMode = MAT_CULL_NONE;
    for (int i = 0; i < 3; i++)
    {
        sMat.texCoords[i].scaleX = sMat.texCoords[i].scaleY = 1.0f;
    }

    sSub.vertices = sVtx;
    sSub.vertex_count = EFFECT_QUADS_MAX * 4;
    sSub.indices = idx;
    sSub.index_count = EFFECT_QUADS_MAX * 6;
    sSub.material = &sMat;
    sSub.stream = 1;
    Platform_SubMesh_Init(&sSub);
    return true;
}

void EffectQuad_Add(const Vec3f corners[4], const nColor colors[4])
{
    if (sQuads >= EFFECT_QUADS_MAX || !EffectQuads_Alloc())
    {
        return;
    }
    nVtxSkinned* v = &sVtx[sQuads++ * 4];
    for (int i = 0; i < 4; i++)
    {
        v[i].vtx.x = corners[i].x;
        v[i].vtx.y = corners[i].y;
        v[i].vtx.z = corners[i].z;
        v[i].vtx.nz = 1.0f; // not lit, but the 3DS makes a length of it
        v[i].vtx.rgba = ((u32)colors[i].r << 24) | ((u32)colors[i].g << 16) | ((u32)colors[i].b << 8) | colors[i].a;
    }
}

void EffectQuads_Reset(void)
{
    sQuads = 0;
}

void EffectQuads_Render(void)
{
    if (sQuads == 0 || !EffectQuads_Upload())
    {
        return;
    }
    sSub.index_count = (u16)(sQuads * 6);
    Platform_SubMesh_Stream(&sSub, sQuads * 4);
    Platform_SetMtx((Vec3f){ 0, 0, 0 }, (Vec3s){ 0, 0, 0 }, (Vec3f){ 1, 1, 1 });
    Platform_SubMesh_Draw(&sSub, &sMat, NULL);
}
