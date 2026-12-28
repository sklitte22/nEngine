#ifndef N_MATH_H
#define N_MATH_H

#include "types.h"
#include <math.h>
#include <stdlib.h>
#ifndef M_PI // Windows (MinGW, strict C++): math.h has no M_PI
#define M_PI 3.14159265358979323846
#endif

#define SQ(x) ((x) * (x))
#define SHRT_MAX 32767.0f
#define DECR(x) ((x) == 0 ? 0 : --(x))

#define CLAMP(x, min, max) ((x) < (min) ? (min) : (x) > (max) ? (max) \
                                                              : (x))
#define CLAMP_ALT(x, min, max) ((x) > (max) ? (max) : (x) < (min) ? (min) \
                                                                  : (x))
#define CLAMP_MAX(x, max) ((x) > (max) ? (max) : (x))
#define CLAMP_MIN(x, min) ((x) < (min) ? (min) : (x))

#ifndef PI
#define PI 3.14159265358979323846f
#endif

#ifndef DEG2RAD
#define DEG2RAD (PI / 180.0f)
#endif
#ifndef RAD2DEG
#define RAD2DEG (180.0f / PI)
#endif

typedef struct Placement
{
    Vec3f pos;
    Vec3s rot;
} Placement;

static inline f32 Math_SinAngle(s16 angle)
{
    return sinf(angle * (M_PI / 32768.0f));
}
static inline f32 Math_CosAngle(s16 angle)
{
    return cosf(angle * (M_PI / 32768.0f));
}
static inline s16 Math_AngleFromXY(f32 y, f32 x)
{
    return (s16)(atan2f(y, x) * (32768.0f / M_PI));
}

static inline s8 Math_ClampS8(s16 value)
{
    if (value > 127)
    {
        return 127;
    }
    if (value < -127)
    {
        return -127;
    }
    return (s8)value;
}

static inline void Math_Vec3_Normalize(Vec3f* v)
{
    f32 len = sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
    if (len > 0.00001f)
    {
        v->x /= len;
        v->y /= len;
        v->z /= len;
    }
}

static inline Vec3f Math_Vec3_Direction(Vec3f from, Vec3f to)
{
    Vec3f dir;
    dir.x = to.x - from.x;
    dir.y = to.y - from.y;
    dir.z = to.z - from.z;

    Math_Vec3_Normalize(&dir);
    return dir;
}

static inline f32 Math_Vec3_DistanceXZ(Vec3f* a, Vec3f* b)
{
    f32 dx = b->x - a->x;
    f32 dz = b->z - a->z;
    return sqrtf(SQ(dx) + SQ(dz));
}

static inline f32 Math_Vec3_Distance(Vec3f a, Vec3f b)
{
    f32 dx = b.x - a.x;
    f32 dy = b.y - a.y;
    f32 dz = b.z - a.z;

    return sqrtf(dx * dx + dy * dy + dz * dz);
}

static inline void Math_SmoothScaleU8(u8* current, u8 target, float speed)
{
    *current += ((s16)target - (s16)*current) * speed;
}

static inline s16 Math_AbsS(s16 value)
{
    return value < 0 ? -value : value;
}

static inline Vec3f Nengine_DirFromDeg(f32 rotXDeg, f32 rotYDeg)
{
    f32 pitch = DEG2RAD * rotXDeg;
    f32 yaw = DEG2RAD * rotYDeg;

    f32 cosPitch = cosf(pitch);

    Vec3f dir;
    dir.x = sinf(yaw) * cosPitch;
    dir.y = sinf(pitch);
    dir.z = -cosf(yaw) * cosPitch;

    f32 lenSq = dir.x * dir.x + dir.y * dir.y + dir.z * dir.z;
    if (lenSq > 0.000001f)
    {
        f32 invLen = 1.0f / sqrtf(lenSq);
        dir.x *= invLen;
        dir.y *= invLen;
        dir.z *= invLen;
    }

    return dir;
}

Vec3f Vec3f_Forward(Vec3f pos, s16 rotY, f32 amount);
Vec3f Vec3f_Lerp(Vec3f current, Vec3f target, f32 t);

// Vector math (C has no operators for structs): Vec3f_Add(a, b) is a + b in Unity.
static inline Vec3f Vec3f_Add(Vec3f a, Vec3f b) { return (Vec3f){ a.x + b.x, a.y + b.y, a.z + b.z }; }
static inline Vec3f Vec3f_Sub(Vec3f a, Vec3f b) { return (Vec3f){ a.x - b.x, a.y - b.y, a.z - b.z }; }
static inline Vec3f Vec3f_Scale(Vec3f v, f32 s) { return (Vec3f){ v.x * s, v.y * s, v.z * s }; }
static inline f32 Vec3f_Dot(Vec3f a, Vec3f b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline Vec3f Vec3f_Cross(Vec3f a, Vec3f b)
{
    return (Vec3f){ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
static inline f32 Vec3f_Length(Vec3f v) { return sqrtf(Vec3f_Dot(v, v)); }
static inline f32 Vec3f_Distance(Vec3f a, Vec3f b) { return Vec3f_Length(Vec3f_Sub(a, b)); }
// Length 1 in the same direction; a zero vector stays zero.
static inline Vec3f Vec3f_Normalize(Vec3f v)
{
    f32 len = Vec3f_Length(v);
    return len > 0.000001f ? Vec3f_Scale(v, 1.0f / len) : v;
}

f32 f32_Lerp(f32 current, f32 target, f32 t);

// math
s32 Math_ApproachAsym(f32* pValue, f32 target, f32 incrStep, f32 decrStep);
s32 Math_ApproachAngle(s16* value, s16 target, s16 step);
s32 Math_Approach(f32* pValue, f32 target, f32 step);

float Math_CalcT(float curFrame, u16 frameStart, u16 frameEnd);

#endif