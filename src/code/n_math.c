#include "n_math.h"
#include <math.h>

/* Moves *value toward target by at most step (its size: the sign does not
 * matter). True once it is there. step 0: it stays, true only if it already is. */
s32 Math_Approach(f32* value, f32 target, f32 step)
{
    f32 left = target - *value;
    f32 size = fabsf(step);
    if (fabsf(left) <= size)
    {
        *value = target;
        return true;
    }
    *value += left > 0.0f ? size : -size;
    return false;
}

/* Math_Approach with one step going up and another going down. */
s32 Math_ApproachAsym(f32* value, f32 target, f32 upStep, f32 downStep)
{
    return Math_Approach(value, target, target >= *value ? upStep : downStep);
}

s32 Math_ApproachAngle(s16* value, s16 target, s16 step)
{
    if (*value == target)
    {
        return true;
    }

    s16 diff = target - *value;

    if (abs(diff) <= step)
    {
        *value = target;
        return true;
    }

    if (diff > 0)
    {
        *value += step;
    }
    else
    {
        *value -= step;
    }

    return false;
}

Vec3f Vec3f_Lerp(Vec3f current, Vec3f target, f32 t)
{
    Vec3f result;
    result.x = current.x + (target.x - current.x) * t;
    result.y = current.y + (target.y - current.y) * t;
    result.z = current.z + (target.z - current.z) * t;
    return result;
}

f32 f32_Lerp(f32 current, f32 target, f32 t)
{
    return current + (target - current) * t;
}

Vec3f Vec3f_Forward(Vec3f pos, s16 rotY, f32 amount)
{
    f32 x = amount * Math_SinAngle(rotY);
    f32 z = amount * Math_CosAngle(rotY);
    return (Vec3f){
        pos.x + x,
        pos.y,
        pos.z + z
    };
}

float Math_CalcT(float curFrame, u16 frameStart, u16 frameEnd)
{
    float start = (float)frameStart;
    float end = (float)frameEnd;

    if (end <= start)
    {
        return 1.0f;
    }

    float t = (curFrame - start) / (end - start);
    if (t < 0.0f)
    {
        return 0.0f;
    }
    if (t > 1.0f)
    {
        return 1.0f;
    }
    return t;
}