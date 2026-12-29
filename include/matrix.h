#ifndef MATRIX_H
#define MATRIX_H

#include "gfx.h"

int nMtx_Inverse(const nMtx* in, nMtx* out);
void nMtx_Multiply(nMtx* out, const nMtx* a, const nMtx* b);
void nMtx_MultVec3(Vec3f* out, const nMtx* m, const Vec3f* v);
void nMtx_Identity(nMtx* out);
void nMtx_RotateX(nMtx* out, f32 angle);
void nMtx_RotateY(nMtx* out, f32 angle);
void nMtx_RotateZ(nMtx* out, f32 angle);
void nMtx_RotateAroundPoint(nMtx* out, const nMtx* base, const nMtx* rotation, f32 px, f32 py, f32 pz);
void nMtx_FromTRS(nMtx* out, f32 px, f32 py, f32 pz, f32 qx, f32 qy, f32 qz, f32 qw, f32 sx, f32 sy, f32 sz);
void Matrix_Print(const nMatrix* m);

// needs to be in all platforms
void Platform_SetMtx(Vec3f pos, Vec3s rot, Vec3f scale);

#ifdef __3DS__
#include <3ds.h>
#include "n3ds.h"

static inline void citra_SetMatrix(const C3D_Mtx* actorMatrix)
{
    C3D_Mtx modelView;

    Mtx_Multiply(
        &modelView,
        &view,
        actorMatrix);

    C3D_FVUnifMtx4x4(
        GPU_VERTEX_SHADER,
        uLoc_modelView,
        &modelView);
}

static inline nMatrix C3D_ToNMatrix(const C3D_Mtx* src)
{
    nMatrix dst;

    dst.m0 = src->m[0];
    dst.m4 = src->m[4];
    dst.m8 = src->m[8];
    dst.m12 = src->m[12];

    dst.m1 = src->m[1];
    dst.m5 = src->m[5];
    dst.m9 = src->m[9];
    dst.m13 = src->m[13];

    dst.m2 = src->m[2];
    dst.m6 = src->m[6];
    dst.m10 = src->m[10];
    dst.m14 = src->m[14];

    dst.m3 = src->m[3];
    dst.m7 = src->m[7];
    dst.m11 = src->m[11];
    dst.m15 = src->m[15];

    return dst;
}

static inline C3D_Mtx NMatrix_ToC3D(const nMatrix* src)
{
    C3D_Mtx dst;

    dst.m[0] = src->m0;
    dst.m[4] = src->m4;
    dst.m[8] = src->m8;
    dst.m[12] = src->m12;

    dst.m[1] = src->m1;
    dst.m[5] = src->m5;
    dst.m[9] = src->m9;
    dst.m[13] = src->m13;

    dst.m[2] = src->m2;
    dst.m[6] = src->m6;
    dst.m[10] = src->m10;
    dst.m[14] = src->m14;

    dst.m[3] = src->m3;
    dst.m[7] = src->m7;
    dst.m[11] = src->m11;
    dst.m[15] = src->m15;

    return dst;
}

static inline void Platform_SetCurrentMatrix(nMatrix* matrix)
{
    C3D_Mtx mtx;

    mtx.m[0] = matrix->m0;
    mtx.m[1] = matrix->m1;
    mtx.m[2] = matrix->m2;
    mtx.m[3] = matrix->m3;

    mtx.m[4] = matrix->m4;
    mtx.m[5] = matrix->m5;
    mtx.m[6] = matrix->m6;
    mtx.m[7] = matrix->m7;

    mtx.m[8] = matrix->m8;
    mtx.m[9] = matrix->m9;
    mtx.m[10] = matrix->m10;
    mtx.m[11] = matrix->m11;

    mtx.m[12] = matrix->m12;
    mtx.m[13] = matrix->m13;
    mtx.m[14] = matrix->m14;
    mtx.m[15] = matrix->m15;

    citra_SetMatrix(&mtx);
}

#endif

#ifdef __PC__
static inline void Platform_SetCurrentMatrix(nMatrix* matrix)
{

    Matrix mtx;

    mtx.m0 = matrix->m0;
    mtx.m1 = matrix->m1;
    mtx.m2 = matrix->m2;
    mtx.m3 = matrix->m3;
    mtx.m4 = matrix->m4;
    mtx.m5 = matrix->m5;
    mtx.m6 = matrix->m6;
    mtx.m7 = matrix->m7;
    mtx.m8 = matrix->m8;
    mtx.m9 = matrix->m9;
    mtx.m10 = matrix->m10;
    mtx.m11 = matrix->m11;
    mtx.m12 = matrix->m12;
    mtx.m13 = matrix->m13;
    mtx.m14 = matrix->m14;
    mtx.m15 = matrix->m15;
}
#endif

#ifdef __WII__
#include <gccore.h>
#include "nwii.h"

static inline void gx_SetMatrix(const Mtx* actorMatrix)
{
    Mtx modelView;
    Mtx normalMatrix;

    // View * Model
    guMtxConcat(view, *actorMatrix, modelView);

    GX_LoadPosMtxImm(modelView, GX_PNMTX0);

    // Normal matrix = inverse transpose of model-view
    guMtxInverse(modelView, normalMatrix);
    guMtxTranspose(normalMatrix, normalMatrix);

    GX_LoadNrmMtxImm(normalMatrix, GX_PNMTX0);
}

static inline nMatrix GX_ToNMatrix(const Mtx* src)
{
    nMatrix dst = { 0 };

    dst.m0 = (*src)[0][0];
    dst.m4 = (*src)[0][1];
    dst.m8 = (*src)[0][2];
    dst.m12 = (*src)[0][3];

    dst.m1 = (*src)[1][0];
    dst.m5 = (*src)[1][1];
    dst.m9 = (*src)[1][2];
    dst.m13 = (*src)[1][3];

    dst.m2 = (*src)[2][0];
    dst.m6 = (*src)[2][1];
    dst.m10 = (*src)[2][2];
    dst.m14 = (*src)[2][3];

    dst.m3 = 0.0f;
    dst.m7 = 0.0f;
    dst.m11 = 0.0f;
    dst.m15 = 1.0f;

    return dst;
}

static inline void Platform_SetCurrentMatrix(nMatrix* matrix)
{
    Mtx mtx;

    mtx[0][0] = matrix->m0;
    mtx[0][1] = matrix->m4;
    mtx[0][2] = matrix->m8;
    mtx[0][3] = matrix->m12;

    mtx[1][0] = matrix->m1;
    mtx[1][1] = matrix->m5;
    mtx[1][2] = matrix->m9;
    mtx[1][3] = matrix->m13;

    mtx[2][0] = matrix->m2;
    mtx[2][1] = matrix->m6;
    mtx[2][2] = matrix->m10;
    mtx[2][3] = matrix->m14;

    // Debug_Log("Mesh_Draw matrix X: %f\n", gCurrentModelMatrix.m12);

    gx_SetMatrix(&mtx);
}
#endif


/* The model matrix of the next draws, from any matrix: for what
 * Platform_SetMtx's position, rotation and scale can't say. */
static inline void nMtx_SetModel(const nMtx* m)
{
#ifdef __3DS__
    C3D_Mtx c;
    for (int r = 0; r < 4; r++)
    {
        c.r[r] = FVec4_New(m->m[r][0], m->m[r][1], m->m[r][2], m->m[r][3]);
    }
    gCurrentModelMatrix = C3D_ToNMatrix(&c);
#else
    gCurrentModelMatrix = (nMatrix){ .m0 = m->m[0][0], .m4 = m->m[0][1], .m8 = m->m[0][2], .m12 = m->m[0][3],
                                     .m1 = m->m[1][0], .m5 = m->m[1][1], .m9 = m->m[1][2], .m13 = m->m[1][3],
                                     .m2 = m->m[2][0], .m6 = m->m[2][1], .m10 = m->m[2][2], .m14 = m->m[2][3],
                                     .m3 = m->m[3][0], .m7 = m->m[3][1], .m11 = m->m[3][2], .m15 = m->m[3][3] };
#endif
}

/* A point through a model matrix (gCurrentModelMatrix and the like), on every
 * platform. On 3DS nMatrix holds citro3d's C3D_Mtx as it is: each row is
 * stored w, z, y, x, so m0/m12 are not what they are on PC and Wii. */
static inline Vec3f nMatrix_MulPoint(const nMatrix* m, Vec3f p)
{
#ifdef __3DS__
    C3D_Mtx c = NMatrix_ToC3D(m);
    return (Vec3f){ c.r[0].x * p.x + c.r[0].y * p.y + c.r[0].z * p.z + c.r[0].w,
                    c.r[1].x * p.x + c.r[1].y * p.y + c.r[1].z * p.z + c.r[1].w,
                    c.r[2].x * p.x + c.r[2].y * p.y + c.r[2].z * p.z + c.r[2].w };
#else
    return (Vec3f){ m->m0 * p.x + m->m4 * p.y + m->m8 * p.z + m->m12,
                    m->m1 * p.x + m->m5 * p.y + m->m9 * p.z + m->m13,
                    m->m2 * p.x + m->m6 * p.y + m->m10 * p.z + m->m14 };
#endif
}

#endif