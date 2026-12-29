#ifndef N3DS_H
#define N3DS_H

#include <3ds.h>
#include <citro3d.h>
#include "types.h"
#include "gfx.h"

extern C3D_Mtx view;
extern C3D_Mtx mvp;
extern DVLB_s* vshader_dvlb;
extern C3D_Mtx viewProjection;

extern shaderProgram_s program;

extern C3D_Mtx projection;
extern C3D_Mtx orthoProjection;
void HUD_UseProjection(const C3D_Mtx* projection); // 3ds_gfx.c: the bottom screen HUD

extern f32 gDeltaTime;

/* GPU skinning (vshader.v.pica): bones per draw, 3 rows each in the "bones"
 * uniform. A submesh whose palette has more bones is skinned on the CPU. */
#define N3DS_SKIN_MAX_BONES 24
extern int uLoc_bones;
extern int uLoc_isSkinned;

extern int uLoc_projection;
extern int uLoc_modelView;

extern int uLoc_texMtx[3];
extern int uLoc_sphere[3]; // the slot's coordinates from the normal (MAT_TEXGEN_SPHERE)
extern C3D_Mtx texMtx[3];

extern C3D_LightEnv gLightEnv;
extern C3D_Light gMainLight;

#define N3DS_MAX_TEV_STAGES 6

static inline GPU_TEVSRC GetCombinerSource(u8 mode)
{
    switch (mode)
    {
        case CC_0:
        case CC_1:
            return GPU_CONSTANT;

        case CC_TEX0:
        case CC_TEX0a:
            return GPU_TEXTURE0;

        case CC_TEX1:
        case CC_TEX1a:
            return GPU_TEXTURE1;

        case CC_TEX2:
        case CC_TEX2a:
            return GPU_TEXTURE2;

        case CC_VTXa:
            return GPU_PRIMARY_COLOR;

        case CC_CLR0:
        case CC_CLR0a:
        case CC_CLR1:
        case CC_CLR1a:
            return GPU_CONSTANT;

        case CC_LIGHT:
            return GPU_FRAGMENT_PRIMARY_COLOR;

        default:
            return GPU_CONSTANT;
    }
}

static inline bool IsAlphaMode(u8 mode)
{
    return (mode >= CC_TEX0a && mode < MAX);
}

static inline u32 GetRgbOperand(u8 mode)
{
    return IsAlphaMode(mode) ? GPU_TEVOP_RGB_SRC_ALPHA : GPU_TEVOP_RGB_SRC_COLOR;
}

static inline u32 GetAlphaOperand(u8 mode)
{
    return IsAlphaMode(mode) ? GPU_TEVOP_A_SRC_ALPHA : GPU_TEVOP_A_SRC_ALPHA;
}

static inline void InitCustomTev(C3D_TexEnv* env, u8 initColor, u32 color)
{
    env->srcRgb = GPU_TEVSOURCES(GPU_PREVIOUS, 0, 0);
    env->srcAlpha = env->srcRgb;
    env->opAll = 0;
    env->funcRgb = GPU_REPLACE;
    env->funcAlpha = env->funcRgb;
    env->scaleRgb = GPU_TEVSCALE_1;
    env->scaleAlpha = GPU_TEVSCALE_1;
    if (initColor == true)
    {
        env->color = color;
    }
}

/* Actor colors (Object_ReplaceTevStageColor), one shared copy: defined in 3ds_gfx.c. */
extern u32 g3dsTevOverrideColor[N3DS_MAX_TEV_STAGES];
extern u8 g3dsTevOverrideEnabled[N3DS_MAX_TEV_STAGES];

static inline void TevEnvSetStageColor(u8 stage, nColor color)
{
    if (stage >= N3DS_MAX_TEV_STAGES)
    {
        return;
    }

    g3dsTevOverrideColor[stage] = nColorToU32(color, true);
    g3dsTevOverrideEnabled[stage] = 1;

    C3D_TexEnv* env = C3D_GetTexEnv(stage);
    env->color = g3dsTevOverrideColor[stage];
}

static inline void SetupCombiner(nMaterial* mat)
{
    if (mat == NULL)
    {
        return;
    }

    u8 stages = mat->tevStages;

    if (stages > N3DS_MAX_TEV_STAGES)
    {
        stages = N3DS_MAX_TEV_STAGES;
    }

    for (int i = 0; i < 6; i++)
    {
        nTevStage* t = &mat->stages[i];
        C3D_TexEnv* envInit = C3D_GetTexEnv(i);
        // The material's own constant always; the actor's color only if this stage
        // accepts it and an actor has actually set one.
        u32 color = nColorToU32(t->constant, true);
        if (t->overrideConstant && g3dsTevOverrideEnabled[i])
        {
            color = g3dsTevOverrideColor[i];
        }
        InitCustomTev(envInit, true, color);
    }

    for (int i = 0; i < stages; i++)
    {
        nTevStage* t = &mat->stages[i];
        C3D_TexEnv* env = C3D_GetTexEnv(i);

        C3D_TexEnvSrc(env, C3D_RGB, t->srcA, t->srcB, t->srcC);
        C3D_TexEnvSrc(env, C3D_Alpha, t->srcA_alpha, t->srcB_alpha, t->srcC_alpha);

        C3D_TexEnvOpRgb(env, t->modeA, t->modeB, t->modeC);
        C3D_TexEnvOpAlpha(env, t->modeA_alpha, t->modeB_alpha, t->modeC_alpha);

        C3D_TexEnvFunc(env, C3D_RGB, t->func);
        C3D_TexEnvFunc(env, C3D_Alpha, t->func_alpha);

        if (t->scale != GPU_TEVSCALE_1)
        {
            C3D_TexEnvScale(env, C3D_RGB, t->scale);
        }
        if (t->scale_alpha != GPU_TEVSCALE_1)
        {
            C3D_TexEnvScale(env, C3D_Alpha, t->scale_alpha);
        }
    }

    // Combiner buffer: bit i = the output of stage i is written to the buffer
    // (stages 0-3 only), and GPU_PREVIOUS_BUFFER reads it from stage i+2.
    // Set for every material so the previous mesh's mask does not stay behind.
    int bufRgb = 0;
    int bufAlpha = 0;

    for (int i = 0; i < stages && i < 4; i++)
    {
        if (mat->stages[i].saveToBuffer & NMAT_BUF_RGB)
        {
            bufRgb |= 1 << i;
        }
        if (mat->stages[i].saveToBuffer & NMAT_BUF_ALPHA)
        {
            bufAlpha |= 1 << i;
        }
    }

    C3D_TexEnvBufUpdate(C3D_RGB, bufRgb);
    C3D_TexEnvBufUpdate(C3D_Alpha, bufAlpha);
    C3D_TexEnvBufColor(nColorToU32(mat->bufferColor, true));
}

static inline void DisableTevStage(int stage)
{
    C3D_TexEnv* env = C3D_GetTexEnv(stage);

    C3D_TexEnvInit(env);

    C3D_TexEnvSrc(
        env,
        C3D_Both,
        GPU_PREVIOUS,
        GPU_CONSTANT,
        GPU_CONSTANT);

    C3D_TexEnvOpRgb(
        env,
        GPU_TEVOP_RGB_SRC_COLOR,
        GPU_TEVOP_RGB_SRC_COLOR,
        GPU_TEVOP_RGB_SRC_COLOR);

    C3D_TexEnvOpAlpha(
        env,
        GPU_TEVOP_A_SRC_ALPHA,
        GPU_TEVOP_A_SRC_ALPHA,
        GPU_TEVOP_A_SRC_ALPHA);

    C3D_TexEnvColor(env, 0xFFFFFFFF);

    C3D_TexEnvFunc(
        env,
        C3D_Both,
        GPU_MODULATE);
}

static inline void SetTetureMatrix(nMaterial* mat)
{
    NMat_StepScroll(mat);
    for (int i = 0; i < 3; i++)
    {
        Mtx_Identity(&texMtx[i]);

        TexCoord* tc = &mat->texCoords[i];

        f32 scaleX = tc->scaleX;
        f32 scaleY = tc->scaleY;

        texMtx[i].r[0].x = scaleX;
        texMtx[i].r[0].y = 0.0f;
        texMtx[i].r[0].z = tc->tileX;

        texMtx[i].r[1].x = 0.0f;
        texMtx[i].r[1].y = scaleY;
        texMtx[i].r[1].z = tc->tileY;

        bool sphere = mat->texGen[i] == MAT_TEXGEN_SPHERE;
        if (sphere)
        { // the normal's -1..1 to 0..1, scaled around the middle, up = the texture's top
            texMtx[i].r[0].x = 0.5f * scaleX;
            texMtx[i].r[0].z = 0.5f + tc->tileX;
            texMtx[i].r[1].y = -0.5f * scaleY;
            texMtx[i].r[1].z = 0.5f + tc->tileY;
        }
        C3D_BoolUnifSet(GPU_VERTEX_SHADER, uLoc_sphere[i], sphere);

        // Only rows 0-1 are used (s, t): the shader has 2 rows, the rest of the
        // uniform space holds bones.
        C3D_FVUnifMtx2x4(
            GPU_VERTEX_SHADER,
            uLoc_texMtx[i],
            &texMtx[i]);
    }
}

#endif