#pragma once

#include "types.h"
#include <stddef.h>
#include "memory.h"

#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <limits.h>

#include "gfx.h"

#ifdef __WII__
#include <malloc.h>
#define ENGINE_ALLOC(size) memalign(32, size)
#define ENGINE_FREE(ptr) free(ptr)
#define BYTESWAP 1
#endif

#ifdef __3DS__
#define ENGINE_ALLOC(size) linearAlloc(size)
#define ENGINE_FREE(ptr) linearFree(ptr)
#define BYTESWAP 0
#endif

#ifdef __PC__
#define ENGINE_ALLOC(size) malloc(size)
#define ENGINE_FREE(ptr) free(ptr)
#define BYTESWAP 0
#endif

static inline bool ReadExact(FILE* file, void* data, size_t size, size_t count)
{
    return fread(data, size, count, file) == count;
}

static inline uint8_t ReadU8(FILE* file)
{
    uint8_t value;
    ReadExact(file, &value, sizeof(uint8_t), 1);
    return value;
}

static inline float SwapFloat(float val)
{
    uint32_t temp;
    memcpy(&temp, &val, sizeof(uint32_t)); // the float's bits as an integer
    if (BYTESWAP)
    {
        temp = __builtin_bswap32(temp); // swap the bytes
    }
    float result;
    memcpy(&result, &temp, sizeof(float)); // back to a float
    return result;
}

static inline uint16_t ReadU16(FILE* file)
{
    uint16_t value;
    ReadExact(file, &value, sizeof(uint16_t), 1);

    if (BYTESWAP)
    {
        value = __builtin_bswap16(value);
    }
    return value;
}

static inline int16_t ReadS16(FILE* file)
{
    int16_t value;
    ReadExact(file, &value, sizeof(int16_t), 1);

    if (BYTESWAP)
    {
        value = __builtin_bswap16(value);
    }
    return value;
}

static inline uint32_t ReadU32(FILE* file)
{
    uint32_t value;
    ReadExact(file, &value, sizeof(uint32_t), 1);

    if (BYTESWAP)
    {
        value = __builtin_bswap32(value);
    }
    return value;
}

static inline int32_t ReadS32(FILE* file)
{
    int32_t value;
    ReadExact(file, &value, sizeof(int32_t), 1);
    if (BYTESWAP)
    {
        value = __builtin_bswap32(value);
    }
    return value;
}

static inline f32 ReadFloat(FILE* file)
{
    uint32_t temp;
    // 4 bytes as an integer
    ReadExact(file, &temp, sizeof(uint32_t), 1);

    // 2. Snu bytene (Endianness)
    if (BYTESWAP)
    {
        temp = __builtin_bswap32(temp);
    }

    // the bits into a float (memcpy: no type punning)
    float value;
    memcpy(&value, &temp, sizeof(float));

    return value;
}

static inline Vec3f ReadVec3f(FILE* file)
{
    Vec3f tmp;

    tmp.x = ReadFloat(file);
    tmp.y = ReadFloat(file);
    tmp.z = ReadFloat(file);

    return tmp;
}

static inline bool ReadNMeshTexture(FILE* file, nTex** out_texture)
{
    u8 present = 0;
    *out_texture = NULL;

    if (!ReadExact(file, &present, sizeof(u8), 1))
    {
        return false;
    }
    if (!present)
    {
        return true; // no texture: fine
    }

    // big endian in the file
    u16 width = ReadU16(file);
    u16 height = ReadU16(file);

    u8 repeat_x = 0;
    u8 repeat_y = 0;
    u8 blend_mode = 0;

    if (!ReadExact(file, &repeat_x, sizeof(u8), 1) ||
        !ReadExact(file, &repeat_y, sizeof(u8), 1) ||
        !ReadExact(file, &blend_mode, sizeof(u8), 1))
    {
        return false;
    }

    u32 data_size = ReadU32(file);

    if (width == 0 || height == 0 || data_size != (u32)width * (u32)height * 4u)
    {
        return false;
    }

    nTex* texture = ENGINE_ALLOC(sizeof(nTex));
    unsigned char* pixels = ENGINE_ALLOC(data_size);
    if (!texture || !pixels)
    {
        ENGINE_FREE(texture);
        ENGINE_FREE(pixels);
        return false;
    }

    // pixel data as it is
    if (!ReadExact(file, pixels, 1, data_size))
    {
        ENGINE_FREE(pixels);
        ENGINE_FREE(texture);
        return false;
    }

    memset(texture, 0, sizeof(nTex));
    texture->data = pixels;
    texture->width = width;
    texture->height = height;
    texture->repeatX = repeat_x;
    texture->repeatY = repeat_y;
    texture->blendMode = blend_mode;

    *out_texture = texture;
    return true;
}
