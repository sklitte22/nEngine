#ifndef TYPES_H
#define TYPES_H

#include <stdint.h>
#include <stddef.h>

/* Debug build (the default) or release build (make p/w/3 RELEASE=1). NE_DEBUG
 * is set in a debug build: the F1 tools, the stats overlay, debug text and the
 * debug buttons only exist there. */
#if !defined(NE_RELEASE) && !defined(NE_DEBUG)
#define NE_DEBUG 1
#endif

// Unsigned integers
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

// Signed integers
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;

// Floats
typedef float f32;
typedef double f64;

typedef struct Vec3f
{
    f32 x;
    f32 y;
    f32 z;
} Vec3f;

typedef struct Vec3s
{
    s16 x;
    s16 y;
    s16 z;
} Vec3s;

typedef struct
{
    f32 m[4][4];
} nMtx;

#ifndef __cplusplus // C++ has its own (and ImGui's overloads need them as bools)
#define false 0
#define true 1
#endif

#endif