#include "fog.h"
#include <math.h>

#ifdef __PC__
#include <raylib.h>
#endif
#ifdef __WII__
#include <gccore.h>
#endif
#ifdef __3DS__
#include <citro3d.h>
#endif

static u8 sOn = 0;
static nColor sColor = { 0, 0, 0, 255 };
static f32 sNear = 2000.0f;
static f32 sFar = 8000.0f;
static Vec3f sEye = { 0, 0, 0 };
static Vec3f sDir = { 0, 0, -1 };
static f32 sCamNear = 1.0f;
static f32 sCamFar = 10000.0f;

#ifdef __PC__
extern Shader shader0;
extern Shader gPcWiiShader;

static void Fog_Upload(Shader sh, u8 on)
{
    if (sh.id == 0)
        return;
    int iOn = on ? 1 : 0;
    float col[3] = { sColor.r / 255.0f, sColor.g / 255.0f, sColor.b / 255.0f };
    float range[2] = { sNear, sFar > sNear + 0.01f ? sFar : sNear + 0.01f };
    float eye[3] = { sEye.x, sEye.y, sEye.z };
    float dir[3] = { sDir.x, sDir.y, sDir.z };
    SetShaderValue(sh, GetShaderLocation(sh, "fogOn"), &iOn, SHADER_UNIFORM_INT);
    SetShaderValue(sh, GetShaderLocation(sh, "fogColor"), col, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, GetShaderLocation(sh, "fogRange"), range, SHADER_UNIFORM_VEC2);
    SetShaderValue(sh, GetShaderLocation(sh, "fogEye"), eye, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, GetShaderLocation(sh, "fogDir"), dir, SHADER_UNIFORM_VEC3);
}
#endif

#ifdef __3DS__
static C3D_FogLut sLut;
static f32 sLutNear = -1, sLutFar = -1, sLutCamNear = -1, sLutCamFar = -1;

/* the fog unit looks fog up by depth: 1 at the near plane, 0 at the far one,
 * straight with the distance (3ds_main.c sets a W-buffer). The table holds how
 * much of the fragment stays (1 = no fog). */
static void Fog_BuildLut(void)
{
    if (sLutNear == sNear && sLutFar == sFar && sLutCamNear == sCamNear && sLutCamFar == sCamFar)
        return;
    sLutNear = sNear;
    sLutFar = sFar;
    sLutCamNear = sCamNear;
    sLutCamFar = sCamFar;

    float data[256];
    f32 span = (sFar > sNear + 0.01f) ? (sFar - sNear) : 0.01f;
    for (int i = 0; i <= 128; i++)
    {
        f32 z = sCamFar - (i / 128.0f) * (sCamFar - sCamNear); // the distance at this depth
        f32 keep = (sFar - z) / span;
        keep = keep < 0.0f ? 0.0f : (keep > 1.0f ? 1.0f : keep);
        if (i < 128)
            data[i] = keep;
        if (i > 0)
            data[i + 127] = keep - data[i - 1];
    }
    FogLut_FromArray(&sLut, data);
}
#endif

void Fog_Set(u8 on, nColor color, f32 nearDist, f32 farDist)
{
    sOn = on;
    sColor = color;
    sNear = nearDist;
    sFar = farDist;
}

void Fog_SetCamera(Vec3f eye, Vec3f at, f32 camNear, f32 camFar)
{
    sEye = eye;
    Vec3f d = { at.x - eye.x, at.y - eye.y, at.z - eye.z };
    f32 len = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    if (len > 0.0001f)
    {
        sDir = (Vec3f){ d.x / len, d.y / len, d.z / len };
    }
    sCamNear = camNear > 0.0f ? camNear : 1.0f;
    sCamFar = camFar > sCamNear ? camFar : 10000.0f;
}

void Fog_Enable(u8 on)
{
    on = on && sOn;

#ifdef __PC__
    Fog_Upload(shader0, on);
    Fog_Upload(gPcWiiShader, on);
#endif

#ifdef __WII__
    GXColor c = { sColor.r, sColor.g, sColor.b, 255 };
    if (on)
    {
        f32 farDist = sFar > sNear + 0.01f ? sFar : sNear + 0.01f;
        GX_SetFog(GX_FOG_PERSP_LIN, sNear, farDist, sCamNear, sCamFar, c);
    }
    else
    {
        GX_SetFog(GX_FOG_NONE, 0.0f, 1.0f, 0.1f, 1.0f, c);
    }
#endif

#ifdef __3DS__
    if (on)
    {
        Fog_BuildLut();
        C3D_FogGasMode(GPU_FOG, GPU_PLAIN_DENSITY, false);
        // citro3d takes the color as 0xAABBGGRR
        C3D_FogColor(((u32)sColor.b << 16) | ((u32)sColor.g << 8) | sColor.r);
        C3D_FogLutBind(&sLut);
    }
    else
    {
        C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    }
#endif
}
