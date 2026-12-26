#include "fade.h"
#include "play.h"

void Fade_Update(PlayState* play)
{
    switch (play->fadeCtx.state)
    {
        case FADE_STATE_OUT:
            Math_SmoothScaleU8(&play->fadeCtx.color.a, 255, play->deltaTime * 0.1f);
            break;
        case FADE_STATE_FILLED:
            break;
        case FADE_STATE_IN:
            Math_SmoothScaleU8(&play->fadeCtx.color.a, 0, play->deltaTime * 0.1f);
            break;
    }
}