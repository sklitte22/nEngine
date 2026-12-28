#pragma once
#include "raylib.h"

// the C library first, outside the 'this' rename: in C++ (libstdc++) <math.h> and
// the like bring templates that use 'this'
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <climits>
#include <utility>
#define this _this
extern "C"
{
#include "types.h"
};
#undef this

static Vector3 Vec3f_To_Vector3(Vec3f vec)
{
    return (Vector3){
        vec.x,
        vec.y,
        vec.z
    };
}

static Vec3f Vector3_To_Vec3f(Vector3 vec)
{
    return (Vec3f){
        vec.x,
        vec.y,
        vec.z
    };
}