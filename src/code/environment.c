#include "environment.h"
#include "fog.h"
#include "matrix.h"
#include "play.h"
#include "postfx.h"
#include "save.h"
#include "sky.h"
#include <string.h>

/* ---------------------------------------------------------------- mixing */

static u8 LerpU8(u8 a, u8 b, f32 t)
{
    f32 v = (f32)a + ((f32)b - (f32)a) * t + 0.5f;
    return (u8)(v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v));
}

static void LerpRgb(const u8 a[3], const u8 b[3], f32 t, u8 out[3])
{
    for (int c = 0; c < 3; c++)
    {
        out[c] = LerpU8(a[c], b[c], t);
    }
}

/* degrees, the short way round */
static s16 LerpAngle(s16 a, s16 b, f32 t)
{
    f32 d = (f32)(b - a);
    while (d > 180.0f)
        d -= 360.0f;
    while (d < -180.0f)
        d += 360.0f;
    f32 v = (f32)a + d * t;
    return (s16)(v < 0.0f ? v - 0.5f : v + 0.5f);
}

static f32 Clamp01(f32 t)
{
    return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
}

void Env_Mix(const HeaderEnv* a, const HeaderEnv* b, f32 t, HeaderEnv* out)
{
    t = Clamp01(t);
    HeaderEnv r;
    LerpRgb(a->amb, b->amb, t, r.amb);
    LerpRgb(a->key, b->key, t, r.key);
    LerpRgb(a->fill, b->fill, t, r.fill);
    LerpRgb(a->sky, b->sky, t, r.sky);
    LerpRgb(a->horizon, b->horizon, t, r.horizon);

    // fog off on one side: it thins out to (or grows from) nothing
    HeaderEnv fa = *a, fb = *b;
    if (!fa.fogOn)
    {
        memcpy(fa.fog, fb.fog, 3);
        fa.fogNear = fb.fogFar * 4.0f;
        fa.fogFar = fb.fogFar * 4.0f + 1.0f;
    }
    if (!fb.fogOn)
    {
        memcpy(fb.fog, fa.fog, 3);
        fb.fogNear = fa.fogFar * 4.0f;
        fb.fogFar = fa.fogFar * 4.0f + 1.0f;
    }
    LerpRgb(fa.fog, fb.fog, t, r.fog);
    r.fogOn = a->fogOn || b->fogOn;
    r.fogNear = fa.fogNear + (fb.fogNear - fa.fogNear) * t;
    r.fogFar = fa.fogFar + (fb.fogFar - fa.fogFar) * t;

    // bloom off on one side: it fades in from (or out to) nothing, at the other's threshold
    r.bloomOn = a->bloomOn || b->bloomOn;
    r.bloomThreshold = LerpU8(a->bloomOn ? a->bloomThreshold : b->bloomThreshold,
                              b->bloomOn ? b->bloomThreshold : a->bloomThreshold, t);
    r.bloomIntensity = LerpU8(a->bloomOn ? a->bloomIntensity : 0, b->bloomOn ? b->bloomIntensity : 0, t);

    // a grade off on one side: it fades from (or to) the neutral look
    static const u8 kNeutralTint[3] = { 255, 255, 255 };
    r.gradeOn = a->gradeOn || b->gradeOn;
    LerpRgb(a->gradeOn ? a->gradeTint : kNeutralTint, b->gradeOn ? b->gradeTint : kNeutralTint, t, r.gradeTint);
    r.gradeContrast = LerpU8(a->gradeOn ? a->gradeContrast : 100, b->gradeOn ? b->gradeContrast : 100, t);
    r.gradeSaturation = LerpU8(a->gradeOn ? a->gradeSaturation : 100, b->gradeOn ? b->gradeSaturation : 100, t);
    r.gradeBrightness = LerpU8(a->gradeOn ? a->gradeBrightness : 100, b->gradeOn ? b->gradeBrightness : 100, t);

    r.keyPitch = LerpAngle(a->keyPitch, b->keyPitch, t);
    r.keyYaw = LerpAngle(a->keyYaw, b->keyYaw, t);
    r.fillPitch = LerpAngle(a->fillPitch, b->fillPitch, t);
    r.fillYaw = LerpAngle(a->fillYaw, b->fillYaw, t);
    r.keyIntensity = a->keyIntensity + (b->keyIntensity - a->keyIntensity) * t;
    r.fillIntensity = a->fillIntensity + (b->fillIntensity - a->fillIntensity) * t;
    *out = r;
}

/* ---------------------------------------------------------------- the API */

HeaderEnv* Env_Get(PlayState* play, s32 env)
{
    static HeaderEnv sFallback = {
        { 105, 90, 90 }, { 255, 255, 240 }, { 50, 50, 90 },
        { 60, 110, 230 }, { 190, 210, 255 }, { 190, 210, 255 },
        0, 2000.0f, 8000.0f, 0, 153, 100,
        -45, 30, -45, 210, 1.0f, 1.0f,
        0, { 255, 255, 255 }, 100, 100, 100
    };
    nScene* scene = play ? play->scene.loadedScene : NULL;
    if (!scene || !scene->header || env < 0 || env >= ENV_COUNT || play->scene.curHeader >= scene->headerCount)
    {
        return &sFallback;
    }
    return &scene->header[play->scene.curHeader].env[env];
}

void Env_Set(PlayState* play, s32 env)
{
    EnvContext* ctx = &play->environment;
    ctx->target = (s8)env;
    ctx->fade = 1.0f;
    ctx->cur = *Env_Get(play, env);
}

void Env_FadeTo(PlayState* play, s32 env, f32 seconds)
{
    EnvContext* ctx = &play->environment;
    if (seconds <= 0.0f)
    {
        Env_Set(play, env);
        return;
    }
    ctx->from = ctx->cur;
    ctx->target = (s8)env;
    ctx->fade = 0.0f;
    ctx->fadeSpeed = 1.0f / seconds;
}

void Env_Lerp(PlayState* play, s32 envA, s32 envB, f32 t)
{
    EnvContext* ctx = &play->environment;
    ctx->target = -1;
    ctx->fade = 1.0f;
    ctx->lerpA = (s8)envA;
    ctx->lerpB = (s8)envB;
    ctx->lerpT = t;
    Env_Mix(Env_Get(play, envA), Env_Get(play, envB), t, &ctx->cur);
}

static f32 Smooth(f32 t)
{
    t = Clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}

static void Env_UpdateCurrent(PlayState* play)
{
    EnvContext* ctx = &play->environment;

    if (ctx->target < 0) // Env_Lerp: follow the two envs (they may be changed while playing)
    {
        Env_Mix(Env_Get(play, ctx->lerpA), Env_Get(play, ctx->lerpB), ctx->lerpT, &ctx->cur);
        return;
    }

    if (ctx->fade < 1.0f)
    {
        ctx->fade += play->deltaTime * ctx->fadeSpeed;
        if (ctx->fade > 1.0f)
        {
            ctx->fade = 1.0f;
        }
        Env_Mix(&ctx->from, Env_Get(play, ctx->target), Smooth(ctx->fade), &ctx->cur);
        return;
    }

    ctx->cur = *Env_Get(play, ctx->target);
}

/* ---------------------------------------------------------------- lights, sky, fog */

static void Environment_UpdateLights(PlayState* play)
{
    const HeaderEnv* env = &play->environment.cur;

    nLight key = { 0 };
    key.type = LIGHT_DIRECTIONAL;
    key.color = (nColor){ env->key[0], env->key[1], env->key[2], 255 };
    key.pitch = env->keyPitch;
    key.yaw = env->keyYaw;
    key.intensity = env->keyIntensity;
    key.enabled = true;

    nLight fill = { 0 };
    fill.type = LIGHT_DIRECTIONAL;
    fill.color = (nColor){ env->fill[0], env->fill[1], env->fill[2], 255 };
    fill.pitch = env->fillPitch;
    fill.yaw = env->fillYaw;
    fill.intensity = env->fillIntensity;
    fill.enabled = true;

    play->lights.lights[6] = key;
    play->lights.lights[7] = fill;

    play->lights.ambientColor.x = env->amb[0] / 255.0f;
    play->lights.ambientColor.y = env->amb[1] / 255.0f;
    play->lights.ambientColor.z = env->amb[2] / 255.0f;
}

void Skybox_Init(PlayState* play)
{
}

/* The sky dome (sky.c) in the env's two colors, drawn after the world where
 * nothing else is; and the env's fog for the world drawn this frame. */
void Skybox_Draw(PlayState* play)
{
    const HeaderEnv* env = &play->environment.cur;
    nCamera* cam = &play->mainCam;

    f32 camNear = cam->near > 0.0f ? cam->near : 1.0f;
    f32 camFar = cam->far > camNear ? cam->far : 10000.0f;

    nColor top = { env->sky[0], env->sky[1], env->sky[2], 255 };
    nColor horizon = { env->horizon[0], env->horizon[1], env->horizon[2], 255 };
    Sky_Queue(cam->eye, camFar * 0.9f, top, horizon);

    nColor fogColor = { env->fog[0], env->fog[1], env->fog[2], 255 };
    Fog_Set(env->fogOn, fogColor, env->fogNear, env->fogFar);
    Fog_SetCamera(cam->eye, cam->at, camNear, camFar);

    PostFx_EnvBloom(env->bloomOn, env->bloomThreshold / 255.0f, env->bloomIntensity / 100.0f);
    nColor tint = { env->gradeTint[0], env->gradeTint[1], env->gradeTint[2], 255 };
    PostFx_EnvColorGrade(env->gradeOn, tint, env->gradeContrast / 100.0f, env->gradeSaturation / 100.0f,
                         env->gradeBrightness / 100.0f);
}

void Environment_Init(PlayState* play)
{
    EnvContext* ctx = &play->environment;
    memset(ctx, 0, sizeof(*ctx));
    ctx->target = 0; // env 0 until the game picks another
    ctx->fade = 1.0f;
    Env_UpdateCurrent(play);

    Skybox_Init(play);
}

void Environment_Update(PlayState* play)
{
    Env_UpdateCurrent(play);
    Environment_UpdateLights(play);
}

void Environment_Draw(PlayState* play)
{
    Skybox_Draw(play);
}
