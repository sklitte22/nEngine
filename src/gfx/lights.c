#include "gfx.h"
#include <stdio.h>
#include "play.h"
#include "matrix.h"

#ifdef __3DS__
#include "n3ds.h"
#endif

f32 matVal[5];

f32 lightYawDeg = 0.0f;   // horizontal, in degrees
f32 lightPitchDeg = 0.0f; // negativ = nedover, positiv = oppover

static u8 Nengine_ClampToU8(float v)
{
    if (v < 0.0f)
    {
        return 0;
    }
    if (v > 1.0f)
    {
        return 255;
    }
    return (u8)(v * 255.0f);
}

static u8 Nengine_FloatToU8(float v)
{
    if (v < 0.0f)
    {
        return 0;
    }
    if (v > 1.0f)
    {
        return 255;
    }

    return (u8)(v * 255.0f + 0.5f);
}

void debug_pitch(PlayState* play)
{
    return;
    if (BTN(play->input.cur.button, BTN_A))
    {
        if (BTN(play->input.cur.button, BTN_LEFT))
        {
            lightYawDeg -= play->deltaTime * 10;
        }
        else if (BTN(play->input.cur.button, BTN_RIGHT))
        {
            lightYawDeg += play->deltaTime * 10;
        }
        else if (BTN(play->input.cur.button, BTN_UP))
        {
            lightPitchDeg += play->deltaTime * 10;
        }
        else if (BTN(play->input.cur.button, BTN_DOWN))
        {
            lightPitchDeg -= play->deltaTime * 10;
        }

        Debug_Text(10, 20, 255, 255, 255, "yaw: %f", lightYawDeg);
        Debug_Text(10, 21, 255, 255, 255, "pitch: %f", lightPitchDeg);
    }
}

#ifdef __PC__
#define PC_MAX_LIGHTS 8

void Nengine_SetLights(PlayState* play)
{
    if (!play)
    {
        return;
    }

    Shader shader = shader0;
    debug_pitch(play);

    float diffStrength = 1.0f;

    float ambient[3] = {
        play->lightCtx.ambientColor.x,
        play->lightCtx.ambientColor.y,
        play->lightCtx.ambientColor.z
    };

    float lightDirs[PC_MAX_LIGHTS * 3];
    float lightColors[PC_MAX_LIGHTS * 3];
    int lightEnabled[PC_MAX_LIGHTS];

    for (int i = 0; i < PC_MAX_LIGHTS; i++)
    {
        const nLight* src = &play->lightCtx.lights[i];

        if (!src->enabled || src->intensity <= 0.0f)
        {
            lightEnabled[i] = 0;
            lightDirs[i * 3 + 0] = 0.0f;
            lightDirs[i * 3 + 1] = -1.0f;
            lightDirs[i * 3 + 2] = 0.0f;
            lightColors[i * 3 + 0] = 0.0f;
            lightColors[i * 3 + 1] = 0.0f;
            lightColors[i * 3 + 2] = 0.0f;
            continue;
        }

        Vec3f dir = Nengine_DirFromDeg(src->pitch, src->yaw);
        lightEnabled[i] = 1;
        lightDirs[i * 3 + 0] = dir.x;
        lightDirs[i * 3 + 1] = dir.y;
        lightDirs[i * 3 + 2] = dir.z;

        float scale = src->intensity * diffStrength;
        lightColors[i * 3 + 0] = ((float)src->color.r / 255.0f) * scale;
        lightColors[i * 3 + 1] = ((float)src->color.g / 255.0f) * scale;
        lightColors[i * 3 + 2] = ((float)src->color.b / 255.0f) * scale;
    }

    SetShaderValue(shader, GetShaderLocation(shader, "ambientColor"), ambient, SHADER_UNIFORM_VEC3);
    SetShaderValueV(shader, GetShaderLocation(shader, "lightDirs"), lightDirs, SHADER_UNIFORM_VEC3, PC_MAX_LIGHTS);
    SetShaderValueV(shader, GetShaderLocation(shader, "lightColors"), lightColors, SHADER_UNIFORM_VEC3, PC_MAX_LIGHTS);
    SetShaderValueV(shader, GetShaderLocation(shader, "lightEnabled"), lightEnabled, SHADER_UNIFORM_INT, PC_MAX_LIGHTS);
}
#endif

#ifdef __WII__

#include "nwii.h"

void Light_DrawLightSource(PlayState* play, u8 r, u8 g, u8 b, u8 numb, f32 pitch, f32 yaw)
{
    GXColor lightColor = {
        r,
        g,
        b,
        255
    };

    Vec3f lightDir = Nengine_DirFromDeg(pitch, yaw);
    Vec3f worldLightPos = {
        -lightDir.x * 10000.0f,
        -lightDir.y * 10000.0f,
        -lightDir.z * 10000.0f
    };

    Vec3f viewLightPos;
    nMtx_MultVec3(&viewLightPos, &play->viewMatrix, &worldLightPos);

    GXLightObj light;
    GX_InitLightPos(&light, viewLightPos.x, viewLightPos.y, viewLightPos.z);
    GX_InitLightColor(&light, lightColor);
    GX_InitLightAttn(&light, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
    GX_LoadLightObj(&light, numb);
}

void Nengine_SetLights(PlayState* play)
{
    debug_pitch(play);

    GXColor ambCol = {
        Nengine_FloatToU8(play->lightCtx.ambientColor.x),
        Nengine_FloatToU8(play->lightCtx.ambientColor.y),
        Nengine_FloatToU8(play->lightCtx.ambientColor.z),
        255
    };

    // GX_LIGHT0..7 are bit masks (1, 2, 4, ...), not 0..7: light i is GX_LIGHT0 << i.
    for (int i = 0; i < 8; i++)
    {
        nLight* light = &play->lightCtx.lights[i];
        Light_DrawLightSource(play, light->color.r, light->color.g, light->color.b, GX_LIGHT0 << i, light->pitch, light->yaw);
    }

    GX_SetChanAmbColor(GX_COLOR1A1, ambCol);
    GX_SetChanMatColor(GX_COLOR1A1, (GXColor){ 255, 255, 255, 255 });

    GX_SetChanCtrl(
        GX_COLOR1A1,
        GX_ENABLE,
        GX_SRC_REG,
        GX_SRC_REG,
        NENGINE_ALL_LIGHTS,
        GX_DF_CLAMP,
        GX_AF_NONE);
}
#endif

#ifdef __3DS__
void Platform_DrawAllLight(LightingContext* ctx);

void Nengine_SetLights(PlayState* play)
{
    if (!play)
    {
        return;
    }

    debug_pitch(play);
    Platform_DrawAllLight(&play->lightCtx);
}
#endif
