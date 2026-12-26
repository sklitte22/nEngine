#ifndef N_RANDOM_H
#define N_RANDOM_H

#include "types.h"

extern u32 sRandomSeed;

static inline void Random_Init(u32 seed)
{
    sRandomSeed = seed ? seed : 1;
}

static inline u32 Random_Next(void)
{
    u32 x = sRandomSeed;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;

    sRandomSeed = x;

    return x;
}

static inline f32 Random_ZeroOne(void)
{
    return (Random_Next() >> 8) * (1.0f / 16777216.0f);
}

static inline s32 Random_Range(s32 min, s32 max)
{
    if (min >= max)
    {
        return min;
    }

    return min + (s32)(Random_Next() % ((u32)(max - min) + 1));
}

#endif