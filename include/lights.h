#ifndef LIGHTS_H
#define LIGHTS_H

#include "gfx.h"

typedef enum
{
    LIGHT_DIRECTIONAL,
    LIGHT_POINT,
    LIGHT_SPOT
} nLightType;

typedef struct
{
    Vec3f position;
    f32 pitch;
    f32 yaw;
    nColor color;
    f32 intensity;
    u8 type;
    bool enabled;
    f32 range;
} nLight;

void Nengine_SetLights(PlayState* play);
void Lighting_Add(PlayState* play, nLight light);

#endif