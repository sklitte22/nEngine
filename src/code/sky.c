#include "sky.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef __PC__
#include "rlgl.h"
#endif

#include "matrix.h"

void Platform_EnableDepthWrite(u8 state);

// the 3DS combiner values the material uses (all platforms read them)
#define SKY_SRC_PRIMARY_COLOR 0x00 // the vertex color, unlit
#define SKY_SRC_CONSTANT 0x0E
#define SKY_SRC_PREVIOUS 0x0F
#define SKY_FUNC_REPLACE 0x00
#define SKY_FUNC_INTERPOLATE 0x04 // A * C + B * (1 - C)

#define SKY_SEGMENTS 16
static const f32 kRingDegrees[] = { -90, -20, 0, 8, 18, 30, 45, 62, 78, 90 };
#define SKY_RINGS ((int)(sizeof(kRingDegrees) / sizeof(kRingDegrees[0])))

static nSubMesh sSub;
static nMesh sMesh;
static nMaterial sMat;
static bool sBuilt = false;

static bool sQueued = false;
static Vec3f sEye;
static f32 sRadius;

static void Sky_Build(void)
{
    int vcount = SKY_RINGS * (SKY_SEGMENTS + 1);
    int icount = (SKY_RINGS - 1) * SKY_SEGMENTS * 6;
    nVtxSkinned* v = (nVtxSkinned*)calloc(vcount, sizeof(nVtxSkinned));
    u16* idx = (u16*)malloc(icount * sizeof(u16));

    for (int r = 0; r < SKY_RINGS; r++)
    {
        f32 elev = kRingDegrees[r] * (f32)M_PI / 180.0f;
        f32 y = sinf(elev), rad = cosf(elev);
        // the blend: 0 at and below the horizon, 1 straight up
        f32 t = y > 0.0f ? y : 0.0f;
        u32 g = (u32)(t * 255.0f + 0.5f);
        u32 rgba = g * 0x01010101u; // gray in every byte: the byte order does not matter
        for (int s = 0; s <= SKY_SEGMENTS; s++)
        {
            f32 a = (f32)s / SKY_SEGMENTS * 2.0f * (f32)M_PI;
            nVtx* p = &v[r * (SKY_SEGMENTS + 1) + s].vtx;
            p->x = cosf(a) * rad;
            p->y = y;
            p->z = sinf(a) * rad;
            p->nx = -p->x; // inwards (it is seen from inside; nothing lights it)
            p->ny = -p->y;
            p->nz = -p->z;
            p->s = (f32)s / SKY_SEGMENTS;
            p->t = t;
            p->rgba = rgba;
        }
    }
    int n = 0;
    for (int r = 0; r < SKY_RINGS - 1; r++)
    {
        for (int s = 0; s < SKY_SEGMENTS; s++)
        {
            u16 a = (u16)(r * (SKY_SEGMENTS + 1) + s), b = (u16)(a + 1);
            u16 c = (u16)(a + SKY_SEGMENTS + 1), d = (u16)(c + 1);
            idx[n++] = a, idx[n++] = c, idx[n++] = b;
            idx[n++] = b, idx[n++] = c, idx[n++] = d;
        }
    }

    // stage 0: the horizon color; stage 1: towards the top color by the vertex blend
    memset(&sMat, 0, sizeof(sMat));
    sMat.tevStages = 2;
    sMat.blendMode = BLEND_MODE_OPAQUE;
    sMat.cullMode = MAT_CULL_NONE; // seen from inside
    nTevStage* s0 = &sMat.stages[0];
    s0->srcA = SKY_SRC_CONSTANT;
    s0->srcA_alpha = SKY_SRC_CONSTANT;
    s0->func = SKY_FUNC_REPLACE;
    s0->func_alpha = SKY_FUNC_REPLACE;
    nTevStage* s1 = &sMat.stages[1];
    s1->srcA = SKY_SRC_CONSTANT;      // top
    s1->srcB = SKY_SRC_PREVIOUS;      // horizon
    s1->srcC = SKY_SRC_PRIMARY_COLOR; // blend
    s1->func = SKY_FUNC_INTERPOLATE;
    s1->srcA_alpha = SKY_SRC_PREVIOUS;
    s1->func_alpha = SKY_FUNC_REPLACE;
    for (int i = 0; i < 3; i++)
    {
        sMat.texCoords[i].scaleX = sMat.texCoords[i].scaleY = 1.0f;
        sMat.texCoords[i].tileX = sMat.texCoords[i].tileY = 1.0f;
    }

    memset(&sSub, 0, sizeof(sSub));
    sSub.vertices = v;
    sSub.vertex_count = (u16)vcount;
    sSub.indices = idx;
    sSub.index_count = (u16)icount;
    sSub.material_id = 0;
    sSub.material = &sMat;

    memset(&sMesh, 0, sizeof(sMesh));
    strcpy(sMesh.name, "sky");
    sMesh.submeshes = &sSub;
    sMesh.submesh_count = 1;

    Mesh_UploadToGPU(&sMesh);
    sBuilt = true;
}

void Sky_Queue(Vec3f eye, f32 radius, nColor top, nColor horizon)
{
    if (!sBuilt)
    {
        Sky_Build();
    }
    top.a = horizon.a = 255;
    sMat.stages[0].constant = horizon;
    sMat.stages[1].constant = top;
    sEye = eye;
    sRadius = radius;
    sQueued = true;
}

void Sky_Render(void)
{
    if (!sQueued)
    {
        return;
    }
    sQueued = false;

    // around the eye, inside the far plane: it passes the depth test only where
    // nothing nearer was drawn, and writes no depth
    // each platform builds the matrix itself: nMatrix's fields are not laid
    // out the same everywhere (the 3DS keeps citro3d's order)
    Platform_SetMtx(sEye, (Vec3s){ 0, 0, 0 }, (Vec3f){ sRadius, sRadius, sRadius });

    Platform_EnableDepthWrite(false);
    Platform_SubMesh_Draw(&sSub, &sMat, NULL); // sMat draws both sides
    Platform_EnableDepthWrite(true);
}
