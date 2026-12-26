#include "matrix.h"

void nMtx_FromTRS(nMtx* out, f32 px, f32 py, f32 pz, f32 qx, f32 qy, f32 qz, f32 qw, f32 sx, f32 sy, f32 sz)
{
    f32 xx = qx * qx;
    f32 yy = qy * qy;
    f32 zz = qz * qz;
    f32 xy = qx * qy;
    f32 xz = qx * qz;
    f32 yz = qy * qz;
    f32 wx = qw * qx;
    f32 wy = qw * qy;
    f32 wz = qw * qz;

    // rotation times scale (sx, sy, sz) in the columns
    out->m[0][0] = (1.0f - 2.0f * (yy + zz)) * sx;
    out->m[0][1] = (2.0f * (xy - wz)) * sy;
    out->m[0][2] = (2.0f * (xz + wy)) * sz;
    out->m[0][3] = px; // Posisjon X

    out->m[1][0] = (2.0f * (xy + wz)) * sx;
    out->m[1][1] = (1.0f - 2.0f * (xx + zz)) * sy;
    out->m[1][2] = (2.0f * (yz - wx)) * sz;
    out->m[1][3] = py; // Posisjon Y

    out->m[2][0] = (2.0f * (xz - wy)) * sx;
    out->m[2][1] = (2.0f * (yz + wx)) * sy;
    out->m[2][2] = (1.0f - 2.0f * (xx + yy)) * sz;
    out->m[2][3] = pz; // Posisjon Z

    // the bottom row of a homogeneous matrix
    out->m[3][0] = 0.0f;
    out->m[3][1] = 0.0f;
    out->m[3][2] = 0.0f;
    out->m[3][3] = 1.0f;
}

void nMtx_Identity(nMtx* out)
{
    for (int row = 0; row < 4; row++)
    {
        for (int col = 0; col < 4; col++)
        {
            out->m[row][col] = (row == col) ? 1.0f : 0.0f;
        }
    }
}

void nMtx_RotateZ(nMtx* out, f32 angle)
{
    f32 c = cosf(angle);
    f32 s = sinf(angle);
    out->m[0][0] = c;
    out->m[0][1] = -s;
    out->m[0][2] = 0.0f;
    out->m[0][3] = 0.0f;
    out->m[1][0] = s;
    out->m[1][1] = c;
    out->m[1][2] = 0.0f;
    out->m[1][3] = 0.0f;
    out->m[2][0] = 0.0f;
    out->m[2][1] = 0.0f;
    out->m[2][2] = 1.0f;
    out->m[2][3] = 0.0f;
    out->m[3][0] = 0.0f;
    out->m[3][1] = 0.0f;
    out->m[3][2] = 0.0f;
    out->m[3][3] = 1.0f;
}

void nMtx_RotateY(nMtx* out, f32 angle)
{
    f32 c = cosf(angle);
    f32 s = sinf(angle);

    out->m[0][0] = c;
    out->m[0][1] = 0.0f;
    out->m[0][2] = s;
    out->m[0][3] = 0.0f;
    out->m[1][0] = 0.0f;
    out->m[1][1] = 1.0f;
    out->m[1][2] = 0.0f;
    out->m[1][3] = 0.0f;
    out->m[2][0] = -s;
    out->m[2][1] = 0.0f;
    out->m[2][2] = c;
    out->m[2][3] = 0.0f;
    out->m[3][0] = 0.0f;
    out->m[3][1] = 0.0f;
    out->m[3][2] = 0.0f;
    out->m[3][3] = 1.0f;
}

void nMtx_RotateX(nMtx* out, f32 angle)
{
    f32 c = cosf(angle);
    f32 s = sinf(angle);

    out->m[0][0] = 1.0f;
    out->m[0][1] = 0.0f;
    out->m[0][2] = 0.0f;
    out->m[0][3] = 0.0f;
    out->m[1][0] = 0.0f;
    out->m[1][1] = c;
    out->m[1][2] = -s;
    out->m[1][3] = 0.0f;
    out->m[2][0] = 0.0f;
    out->m[2][1] = s;
    out->m[2][2] = c;
    out->m[2][3] = 0.0f;
    out->m[3][0] = 0.0f;
    out->m[3][1] = 0.0f;
    out->m[3][2] = 0.0f;
    out->m[3][3] = 1.0f;
}

void nMtx_Multiply(nMtx* out, const nMtx* a, const nMtx* b)
{
    nMtx temp;
    for (int r = 0; r < 4; r++)
    {
        for (int c = 0; c < 4; c++)
        {
            temp.m[r][c] =
                a->m[r][0] * b->m[0][c] +
                a->m[r][1] * b->m[1][c] +
                a->m[r][2] * b->m[2][c] +
                a->m[r][3] * b->m[3][c];
        }
    }
    *out = temp;
}

void nMtx_MultVec3(Vec3f* out, const nMtx* m, const Vec3f* v)
{
    float x = v->x;
    float y = v->y;
    float z = v->z;

    out->x = m->m[0][0] * x + m->m[0][1] * y + m->m[0][2] * z + m->m[0][3];
    out->y = m->m[1][0] * x + m->m[1][1] * y + m->m[1][2] * z + m->m[1][3];
    out->z = m->m[2][0] * x + m->m[2][1] * y + m->m[2][2] * z + m->m[2][3];
}

int nMtx_Inverse(const nMtx* in, nMtx* out)
{
    f32 A2323 = in->m[2][2] * in->m[3][3] - in->m[2][3] * in->m[3][2];
    f32 A1323 = in->m[2][1] * in->m[3][3] - in->m[2][3] * in->m[3][1];
    f32 A1223 = in->m[2][1] * in->m[3][2] - in->m[2][2] * in->m[3][1];
    f32 A0323 = in->m[2][0] * in->m[3][3] - in->m[2][3] * in->m[3][0];
    f32 A0223 = in->m[2][0] * in->m[3][2] - in->m[2][2] * in->m[3][0];
    f32 A0123 = in->m[2][0] * in->m[3][1] - in->m[2][1] * in->m[3][0];

    f32 inv[16];

    inv[0] = in->m[1][1] * A2323 - in->m[1][2] * A1323 + in->m[1][3] * A1223;
    inv[4] = -in->m[1][0] * A2323 + in->m[1][2] * A0323 - in->m[1][3] * A0223;
    inv[8] = in->m[1][0] * A1323 - in->m[1][1] * A0323 + in->m[1][3] * A0123;
    inv[12] = -in->m[1][0] * A1223 + in->m[1][1] * A0223 - in->m[1][2] * A0123;

    inv[1] = -in->m[0][1] * A2323 + in->m[0][2] * A1323 - in->m[0][3] * A1223;
    inv[5] = in->m[0][0] * A2323 - in->m[0][2] * A0323 + in->m[0][3] * A0223;
    inv[9] = -in->m[0][0] * A1323 + in->m[0][1] * A0323 - in->m[0][3] * A0123;
    inv[13] = in->m[0][0] * A1223 - in->m[0][1] * A0223 + in->m[0][2] * A0123;

    f32 A2313 = in->m[1][2] * in->m[3][3] - in->m[1][3] * in->m[3][2];
    f32 A1313 = in->m[1][1] * in->m[3][3] - in->m[1][3] * in->m[3][1];
    f32 A1213 = in->m[1][1] * in->m[3][2] - in->m[1][2] * in->m[3][1];
    f32 A0313 = in->m[1][0] * in->m[3][3] - in->m[1][3] * in->m[3][0];
    f32 A0213 = in->m[1][0] * in->m[3][2] - in->m[1][2] * in->m[3][0];
    f32 A0113 = in->m[1][0] * in->m[3][1] - in->m[1][1] * in->m[3][0];

    inv[2] = in->m[0][1] * A2313 - in->m[0][2] * A1313 + in->m[0][3] * A1213;
    inv[6] = -in->m[0][0] * A2313 + in->m[0][2] * A0313 - in->m[0][3] * A0213;
    inv[10] = in->m[0][0] * A1313 - in->m[0][1] * A0313 + in->m[0][3] * A0113;
    inv[14] = -in->m[0][0] * A1213 + in->m[0][1] * A0213 - in->m[0][2] * A0113;

    f32 A2312 = in->m[1][2] * in->m[2][3] - in->m[1][3] * in->m[2][2];
    f32 A1312 = in->m[1][1] * in->m[2][3] - in->m[1][3] * in->m[2][1];
    f32 A1212 = in->m[1][1] * in->m[2][2] - in->m[1][2] * in->m[2][1];
    f32 A0312 = in->m[1][0] * in->m[2][3] - in->m[1][3] * in->m[2][0];
    f32 A0212 = in->m[1][0] * in->m[2][2] - in->m[1][2] * in->m[2][0];
    f32 A0112 = in->m[1][0] * in->m[2][1] - in->m[1][1] * in->m[2][0];

    inv[3] = -in->m[0][1] * A2312 + in->m[0][2] * A1312 - in->m[0][3] * A1212;
    inv[7] = in->m[0][0] * A2312 - in->m[0][2] * A0312 + in->m[0][3] * A0212;
    inv[11] = -in->m[0][0] * A1312 + in->m[0][1] * A0312 - in->m[0][3] * A0112;
    inv[15] = in->m[0][0] * A1212 - in->m[0][1] * A0212 + in->m[0][2] * A0112;

    f32 det = in->m[0][0] * inv[0] + in->m[0][1] * inv[4] + in->m[0][2] * inv[8] + in->m[0][3] * inv[12];

    if (det == 0.0f)
    {
        return 0;
    }

    f32 invDet = 1.0f / det;

    int idx = 0;
    for (int r = 0; r < 4; r++)
    {
        for (int c = 0; c < 4; c++)
        {
            out->m[r][c] = inv[idx++] * invDet;
        }
    }
    return 1;
}

void nMtx_RotateAroundPoint(nMtx* out, const nMtx* base, const nMtx* rotation, f32 px, f32 py, f32 pz)
{
    nMtx t1;
    nMtx t2;
    nMtx temp;

    nMtx_Identity(&t1);
    t1.m[0][3] = px;
    t1.m[1][3] = py;
    t1.m[2][3] = pz;

    nMtx_Identity(&t2);
    t2.m[0][3] = -px;
    t2.m[1][3] = -py;
    t2.m[2][3] = -pz;

    nMtx_Multiply(&temp, &t1, rotation);
    nMtx_Multiply(&temp, &temp, &t2);
    nMtx_Multiply(out, base, &temp);
}


void Matrix_Print(const nMatrix* m)
{
    Debug_Log(
        "[ %8.3f %8.3f %8.3f %8.3f ]",
        m->m0,  m->m4,  m->m8,  m->m12);

    Debug_Log(
        "[ %8.3f %8.3f %8.3f %8.3f ]",
        m->m1,  m->m5,  m->m9,  m->m13);

    Debug_Log(
        "[ %8.3f %8.3f %8.3f %8.3f ]",
        m->m2,  m->m6,  m->m10, m->m14);

    Debug_Log(
        "[ %8.3f %8.3f %8.3f %8.3f ]",
        m->m3,  m->m7,  m->m11, m->m15);
}