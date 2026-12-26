#ifndef FADE_H
#define FADE_H

#include "types.h"
#include "n_math.h"
#include "gfx.h"

#ifdef __WII_
#include "nwii.h"
#endif

typedef enum FadeState
{
    FADE_STATE_NONE,
    FADE_STATE_OUT,
    FADE_STATE_FILLED,
    FADE_STATE_IN,
    FADE_STATE_HALT,
    FADE_STATE_MAX
} FadeState;

typedef struct FadeContext
{
    nColor color;
    u8 state;
} FadeContext;

void Fade_Update(PlayState* play);

#endif