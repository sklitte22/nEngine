#ifndef NWII_H
#define NWII_H

#include <gccore.h>
#include <stdbool.h>
#include "gfx.h"

extern GXRModeObj* rmode;
extern Mtx view;
extern Mtx viewProjection;
extern Mtx44 projection;
extern f32 gDeltaTime;

#define WII_MAX_TEV_STAGES 16
#define NWII_KCOLOR_COUNT 4

#define NENGINE_ALL_LIGHTS (                        \
    GX_LIGHT0 | GX_LIGHT1 | GX_LIGHT2 | GX_LIGHT3 | \
    GX_LIGHT4 | GX_LIGHT5 | GX_LIGHT6 | GX_LIGHT7)

typedef enum
{
    GPU_REPLACE = 0x00,
    GPU_MODULATE = 0x01,
    GPU_ADD = 0x02,
    GPU_ADD_SIGNED = 0x03,
    GPU_INTERPOLATE = 0x04,
    GPU_SUBTRACT = 0x05,
    GPU_DOT3_RGB = 0x06,
    GPU_DOT3_RGBA = 0x07,
    GPU_MULTIPLY_ADD = 0x08,
    GPU_ADD_MULTIPLY = 0x09,
} GPU_COMBINEFUNC;

typedef enum
{
    GPU_PRIMARY_COLOR = 0x00,
    GPU_FRAGMENT_PRIMARY_COLOR = 0x01,
    GPU_FRAGMENT_SECONDARY_COLOR = 0x02,
    GPU_TEXTURE0 = 0x03,
    GPU_TEXTURE1 = 0x04,
    GPU_TEXTURE2 = 0x05,
    GPU_TEXTURE3 = 0x06,
    GPU_PREVIOUS_BUFFER = 0x0D,
    GPU_CONSTANT = 0x0E,
    GPU_PREVIOUS = 0x0F,
} GPU_TEVSRC;

typedef enum
{
    GPU_TEVOP_RGB_SRC_COLOR = 0x00,
    GPU_TEVOP_RGB_ONE_MINUS_SRC_COLOR = 0x01,
    GPU_TEVOP_RGB_SRC_ALPHA = 0x02,
    GPU_TEVOP_RGB_ONE_MINUS_SRC_ALPHA = 0x03,
    GPU_TEVOP_RGB_SRC_R = 0x04,
    GPU_TEVOP_RGB_ONE_MINUS_SRC_R = 0x05,
    GPU_TEVOP_RGB_0x06 = 0x06,
    GPU_TEVOP_RGB_0x07 = 0x07,
    GPU_TEVOP_RGB_SRC_G = 0x08,
    GPU_TEVOP_RGB_ONE_MINUS_SRC_G = 0x09,
    GPU_TEVOP_RGB_0x0A = 0x0A,
    GPU_TEVOP_RGB_0x0B = 0x0B,
    GPU_TEVOP_RGB_SRC_B = 0x0C,
    GPU_TEVOP_RGB_ONE_MINUS_SRC_B = 0x0D,
    GPU_TEVOP_RGB_0x0E = 0x0E,
    GPU_TEVOP_RGB_0x0F = 0x0F,
} GPU_TEVOP_RGB;

typedef enum
{
    GPU_TEVOP_A_SRC_ALPHA = 0x00,
    GPU_TEVOP_A_ONE_MINUS_SRC_ALPHA = 0x01,
    GPU_TEVOP_A_SRC_R = 0x02,
    GPU_TEVOP_A_ONE_MINUS_SRC_R = 0x03,
    GPU_TEVOP_A_SRC_G = 0x04,
    GPU_TEVOP_A_ONE_MINUS_SRC_G = 0x05,
    GPU_TEVOP_A_SRC_B = 0x06,
    GPU_TEVOP_A_ONE_MINUS_SRC_B = 0x07,
} GPU_TEVOP_A;

/* Actor colors (Object_ReplaceTevStageColor), one shared copy: defined in wii_gfx.c. */
/* One slot per 3DS stage, like on 3DS: which Wii register a slot reaches is
 * decided by the material (nWiiMaterial.kLink/regLink, or K<n> = stage n). */
#define NWII_OVERRIDE_COUNT NMAT_3DS_MAX_STAGES
extern GXColor gTevOverrideColors[NWII_OVERRIDE_COUNT];
extern bool gTevOverrideEnabled[NWII_OVERRIDE_COUNT];

static u8 GetKColorReg(int index)
{
    switch (index % NWII_KCOLOR_COUNT)
    {
        case 0:
            return GX_KCOLOR0;
        case 1:
            return GX_KCOLOR1;
        case 2:
            return GX_KCOLOR2;
        default:
            return GX_KCOLOR3;
    }
}

static u8 GetStageTexCoord(nTevStage* stage)
{
    if (stage->srcA == GPU_TEXTURE2 || stage->srcB == GPU_TEXTURE2 || stage->srcC == GPU_TEXTURE2)
    {
        return GX_TEXCOORD2;
    }
    if (stage->srcA == GPU_TEXTURE1 || stage->srcB == GPU_TEXTURE1 || stage->srcC == GPU_TEXTURE1)
    {
        return GX_TEXCOORD1;
    }
    return GX_TEXCOORD0;
}

static u8 GetStageTexMap(nTevStage* stage)
{
    if (stage->srcA == GPU_TEXTURE2 || stage->srcB == GPU_TEXTURE2 || stage->srcC == GPU_TEXTURE2)
    {
        return GX_TEXMAP2;
    }
    if (stage->srcA == GPU_TEXTURE1 || stage->srcB == GPU_TEXTURE1 || stage->srcC == GPU_TEXTURE1)
    {
        return GX_TEXMAP1;
    }
    return GX_TEXMAP0;
}

/* The konst color a stage reads, from the 3DS operand of the CONSTANT input
 * (GPU_TEVOP_RGB_*): 0 the whole color, 2 its alpha, 4/8/C one channel.
 * (The "1 - x" operands have no konst form: they read as x.) */
static u8 GetTevKColorSel(int index, u8 operand)
{
    static const u8 kRgb[4] = { GX_TEV_KCSEL_K0, GX_TEV_KCSEL_K1, GX_TEV_KCSEL_K2, GX_TEV_KCSEL_K3 };
    static const u8 kR[4] = { GX_TEV_KCSEL_K0_R, GX_TEV_KCSEL_K1_R, GX_TEV_KCSEL_K2_R, GX_TEV_KCSEL_K3_R };
    static const u8 kG[4] = { GX_TEV_KCSEL_K0_G, GX_TEV_KCSEL_K1_G, GX_TEV_KCSEL_K2_G, GX_TEV_KCSEL_K3_G };
    static const u8 kB[4] = { GX_TEV_KCSEL_K0_B, GX_TEV_KCSEL_K1_B, GX_TEV_KCSEL_K2_B, GX_TEV_KCSEL_K3_B };
    static const u8 kA[4] = { GX_TEV_KCSEL_K0_A, GX_TEV_KCSEL_K1_A, GX_TEV_KCSEL_K2_A, GX_TEV_KCSEL_K3_A };
    int slot = index % NWII_KCOLOR_COUNT;

    switch (operand & ~1)
    {
        case 0x02:
            return kA[slot];
        case 0x04:
            return kR[slot];
        case 0x08:
            return kG[slot];
        case 0x0C:
            return kB[slot];
        default:
            return kRgb[slot];
    }
}

/* the same for alpha (GPU_TEVOP_A_*): 0 alpha, 2/4/6 one channel */
static u8 GetTevKAlphaSel(int index, u8 operand)
{
    static const u8 kR[4] = { GX_TEV_KASEL_K0_R, GX_TEV_KASEL_K1_R, GX_TEV_KASEL_K2_R, GX_TEV_KASEL_K3_R };
    static const u8 kG[4] = { GX_TEV_KASEL_K0_G, GX_TEV_KASEL_K1_G, GX_TEV_KASEL_K2_G, GX_TEV_KASEL_K3_G };
    static const u8 kB[4] = { GX_TEV_KASEL_K0_B, GX_TEV_KASEL_K1_B, GX_TEV_KASEL_K2_B, GX_TEV_KASEL_K3_B };
    static const u8 kA[4] = { GX_TEV_KASEL_K0_A, GX_TEV_KASEL_K1_A, GX_TEV_KASEL_K2_A, GX_TEV_KASEL_K3_A };
    int slot = index % NWII_KCOLOR_COUNT;

    switch (operand & ~1)
    {
        case 0x02:
            return kR[slot];
        case 0x04:
            return kG[slot];
        case 0x06:
            return kB[slot];
        default:
            return kA[slot];
    }
}

/* the operand of the stage's CONSTANT input (A, B or C; GX has one konst a stage) */
static u8 ConstantOperand(u8 srcA, u8 srcB, u8 srcC, u8 modeA, u8 modeB, u8 modeC)
{
    if (srcA == GPU_CONSTANT)
        return modeA;
    if (srcB == GPU_CONSTANT)
        return modeB;
    if (srcC == GPU_CONSTANT)
        return modeC;
    return 0;
}

static u8 GetTevStageInput(u8 input, bool isAlpha)
{
    switch (input)
    {
        case GPU_TEXTURE0:
            return isAlpha ? GX_CC_A0 : GX_CC_C0;
        case GPU_TEXTURE1:
            return isAlpha ? GX_CC_A1 : GX_CC_C1;
        case GPU_TEXTURE2:
            return isAlpha ? GX_CC_A2 : GX_CC_C2;
        case GPU_PREVIOUS:
        case GPU_PREVIOUS_BUFFER:
            return isAlpha ? GX_CC_APREV : GX_CC_CPREV;
        case GPU_CONSTANT:
            return GX_CC_KONST;
        case GPU_PRIMARY_COLOR:
        case GPU_FRAGMENT_PRIMARY_COLOR:
        case GPU_FRAGMENT_SECONDARY_COLOR:
            return isAlpha ? GX_CC_RASA : GX_CC_RASC;
        default:
            return GX_CC_ZERO;
    }
}

static u8 GetAlphaIn(u8 input)
{
    switch (input)
    {
        case GPU_TEXTURE0:
            return GX_CA_A0;
        case GPU_TEXTURE1:
            return GX_CA_A1;
        case GPU_TEXTURE2:
            return GX_CA_A2;
        case GPU_PREVIOUS:
        case GPU_PREVIOUS_BUFFER:
            return GX_CA_APREV;
        case GPU_CONSTANT:
            return GX_CA_KONST;
        case GPU_PRIMARY_COLOR:
        case GPU_FRAGMENT_PRIMARY_COLOR:
        case GPU_FRAGMENT_SECONDARY_COLOR:
            return GX_CA_RASA;
        default:
            return GX_CA_ZERO;
    }
}

static bool MaterialUsesLighting(nMaterial* mat, int materialStages)
{
    for (int i = 0; i < materialStages; i++)
    {
        nTevStage* s = &mat->stages[i];
        if (s->srcA == GPU_FRAGMENT_PRIMARY_COLOR ||
            s->srcB == GPU_FRAGMENT_PRIMARY_COLOR ||
            s->srcC == GPU_FRAGMENT_PRIMARY_COLOR ||
            s->srcA_alpha == GPU_FRAGMENT_PRIMARY_COLOR ||
            s->srcB_alpha == GPU_FRAGMENT_PRIMARY_COLOR ||
            s->srcC_alpha == GPU_FRAGMENT_PRIMARY_COLOR)
        {
            return true;
        }
    }
    return false;
}

static u8 GetStageColorChan(nTevStage* stage, bool useLight)
{
    if (stage->srcA == GPU_FRAGMENT_PRIMARY_COLOR ||
        stage->srcB == GPU_FRAGMENT_PRIMARY_COLOR ||
        stage->srcC == GPU_FRAGMENT_PRIMARY_COLOR)
    {
        return useLight ? GX_COLOR1A1 : GX_COLOR0A0;
    }
    return GX_COLOR0A0;
}

static void TevEnvSetStageColor(u8 stage, nColor color)
{
    if (stage >= NWII_OVERRIDE_COUNT)
    {
        return;
    }

    // Stored only; the next draw puts it into whichever registers the material links.
    GXColor gxColor = { color.r, color.g, color.b, color.a };
    gTevOverrideColors[stage] = gxColor;
    gTevOverrideEnabled[stage] = true;
}

static void TevEnvClearOverrides(void)
{
    for (int i = 0; i < NWII_OVERRIDE_COUNT; i++)
    {
        gTevOverrideEnabled[i] = false;
    }
}

static void Wii_ResetDrawState(void)
{
    for (int i = 0; i < 3; i++)
    {
        u8 stage = GX_TEVSTAGE0 + i;
        u8 reg = GX_TEVREG0 + i;

        GX_SetTevOrder(stage, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLORNULL);
        GX_SetTevKColorSel(stage, GX_TEV_KCSEL_1);
        GX_SetTevKAlphaSel(stage, GX_TEV_KASEL_1);

        GX_SetTevColorIn(stage, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO);
        GX_SetTevColorOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, reg);

        GX_SetTevAlphaIn(stage, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO);
        GX_SetTevAlphaOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, reg);
    }

    GXColor white = { 255, 255, 255, 255 };
    for (int i = 0; i < NWII_KCOLOR_COUNT; i++)
    {
        GX_SetTevKColor(GetKColorReg(i), white);
    }

    GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
    GX_SetZCompLoc(GX_TRUE);
}

static u8 ConvScale(u8 s)
{
    switch (s)
    {
        case 2:
            return GX_CS_SCALE_2;
        case 4:
            return GX_CS_SCALE_4;
        default:
            return GX_CS_SCALE_1;
    }
}

/* Texture i's coordinates: the UVs, or the normal (MAT_TEXGEN_SPHERE), through
 * GX_TEXMTX<i> (SetTextureMatrix). */
static void Wii_SetTexCoordGens(const nMaterial* mat)
{
    static const u32 kTexMtx[3] = { GX_TEXMTX0, GX_TEXMTX1, GX_TEXMTX2 };
    for (int i = 0; i < 3; i++)
    {
        GX_SetTexCoordGen(GX_TEXCOORD0 + i, GX_TG_MTX2x4,
                          mat->texGen[i] == MAT_TEXGEN_SPHERE ? GX_TG_NRM : GX_TG_TEX0, kTexMtx[i]);
    }
}

static void SetupCombiner(nMaterial* mat)
{
    if (mat == NULL)
    {
        return;
    }

    int materialStages = mat->tevStages;
    if (materialStages > 6)
    {
        materialStages = 6;
    }

    int totalStages = materialStages + 3;

    GX_SetNumChans(2);
    bool useLight = MaterialUsesLighting(mat, materialStages);

    GXColor white = { 255, 255, 255, 255 };
    GX_SetChanAmbColor(GX_COLOR0A0, white);
    GX_SetChanMatColor(GX_COLOR0A0, white);
    GX_SetChanCtrl(
        GX_COLOR0A0,
        GX_DISABLE,
        GX_SRC_VTX,
        GX_SRC_VTX,
        GX_LIGHTNULL,
        GX_DF_NONE,
        GX_AF_NONE);

    GX_SetChanCtrl(
        GX_COLOR1A1,
        useLight ? GX_ENABLE : GX_DISABLE,
        GX_SRC_REG,
        GX_SRC_REG,
        useLight ? NENGINE_ALL_LIGHTS : GX_LIGHTNULL,
        useLight ? GX_DF_CLAMP : GX_DF_NONE,
        GX_AF_NONE);

    GX_SetNumTexGens(3);
    Wii_SetTexCoordGens(mat);

    // The material's own constant always; the actor's color only if this stage
    // accepts it and an actor has actually set one.
    for (int i = 0; i < NWII_KCOLOR_COUNT && i < materialStages; i++)
    {
        nColor clr = mat->stages[i].constant;
        GXColor color = { clr.r, clr.g, clr.b, clr.a };

        if (mat->stages[i].overrideConstant && gTevOverrideEnabled[i])
        {
            color = gTevOverrideColors[i];
        }

        GX_SetTevKColor(GetKColorReg(i), color);
    }

    for (int i = 0; i < 3; i++)
    {
        u8 stage = GX_TEVSTAGE0 + i;
        u8 reg = GX_TEVREG0 + i;

        if (mat->textures[i])
        {
            GX_SetTevOrder(stage, GX_TEXCOORD0 + i, GX_TEXMAP0 + i, GX_COLOR0A0);
            GX_SetTevKColorSel(stage, GX_TEV_KCSEL_1);
            GX_SetTevKAlphaSel(stage, GX_TEV_KASEL_1);

            GX_SetTevColorIn(stage, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC);
            GX_SetTevColorOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, reg);

            GX_SetTevAlphaIn(stage, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA);
            GX_SetTevAlphaOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, reg);
        }
        else
        {
            GX_SetTevOrder(stage, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLORNULL);
            GX_SetTevKColorSel(stage, GX_TEV_KCSEL_1);
            GX_SetTevKAlphaSel(stage, GX_TEV_KASEL_1);

            GX_SetTevColorIn(stage, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO);
            GX_SetTevColorOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, reg);

            GX_SetTevAlphaIn(stage, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO);
            GX_SetTevAlphaOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, reg);
        }
    }

    // a native Wii material before may have left channel swaps on these stages
    for (int i = 0; i < totalStages; i++)
    {
        GX_SetTevSwapMode(GX_TEVSTAGE0 + i, GX_TEV_SWAP0, GX_TEV_SWAP0);
    }

    for (int i = 0; i < materialStages; i++)
    {
        u8 gxStage = GX_TEVSTAGE0 + 3 + i;
        nTevStage* stage = &mat->stages[i];
        u8 scale = ConvScale(stage->scale);
        u8 scaleA = ConvScale(stage->scale_alpha);

        u8 chan = GetStageColorChan(stage, useLight);
        u8 texCoord = GetStageTexCoord(stage);
        u8 texMap = GetStageTexMap(stage);
        GX_SetTevOrder(gxStage, texCoord, texMap, chan);

        u8 kColorSel = GetTevKColorSel(i, ConstantOperand(stage->srcA, stage->srcB, stage->srcC,
                                                          stage->modeA, stage->modeB, stage->modeC));
        u8 kAlphaSel = GetTevKAlphaSel(i, ConstantOperand(stage->srcA_alpha, stage->srcB_alpha, stage->srcC_alpha,
                                                          stage->modeA_alpha, stage->modeB_alpha, stage->modeC_alpha));

        GX_SetTevKColorSel(gxStage, kColorSel);
        GX_SetTevKAlphaSel(gxStage, kAlphaSel);

        u8 inA = GetTevStageInput(stage->srcA, false);
        u8 inB = GetTevStageInput(stage->srcB, false);
        u8 inC = GetTevStageInput(stage->srcC, false);

        switch (stage->func)
        {
            case GPU_REPLACE:
                GX_SetTevColorIn(gxStage, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, inA);
                break;

            case GPU_MODULATE: // A * B
                GX_SetTevColorIn(gxStage, GX_CC_ZERO, inA, inB, GX_CC_ZERO);
                break;

            case GPU_ADD: // A + B (d + a)
                GX_SetTevColorIn(gxStage, inA, GX_CC_ZERO, GX_CC_ZERO, inB);
                break;

            case GPU_INTERPOLATE:
                /* 3DS: A * C + B * (1 - C); GX: a * (1 - c) + b * c -> a = B, b = A */
                GX_SetTevColorIn(gxStage, inB, inA, inC, GX_CC_ZERO);
                break;

            default:
                GX_SetTevColorIn(gxStage, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, inA);
                break;
        }
        GX_SetTevColorOp(gxStage, GX_TEV_ADD, GX_TB_ZERO, scale, GX_TRUE, GX_TEVPREV);

        u8 a = GetAlphaIn(stage->srcA_alpha);
        u8 b = GetAlphaIn(stage->srcB_alpha);
        u8 c = GetAlphaIn(stage->srcC_alpha);

        switch (stage->func_alpha)
        {
            case GPU_REPLACE:
                GX_SetTevAlphaIn(gxStage, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, a);
                break;
            case GPU_MODULATE:
                GX_SetTevAlphaIn(gxStage, GX_CA_ZERO, a, b, GX_CA_ZERO);
                break;
            case GPU_ADD:
                GX_SetTevAlphaIn(gxStage, a, GX_CA_ZERO, GX_CA_ZERO, b);
                break;
            case GPU_INTERPOLATE:
                GX_SetTevAlphaIn(gxStage, b, a, c, GX_CA_ZERO);
                break;
            default:
                GX_SetTevAlphaIn(gxStage, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, a);
                break;
        }
        GX_SetTevAlphaOp(gxStage, GX_TEV_ADD, GX_TB_ZERO, scaleA, GX_TRUE, GX_TEVPREV);
    }

    GX_SetNumTevStages(totalStages);
}

/* nrmMtx: the draw's normal matrix (model to view), for MAT_TEXGEN_SPHERE.
 * NULL (a quad on the screen): no slot uses it. */
static void SetTextureMatrix(nMaterial* mat, Mtx nrmMtx)
{
    NMat_StepScroll(mat);

    // GX does not make the normal's length 1 again: take the model's scale out here
    f32 unit = 0.0f;
    if (nrmMtx != NULL)
    {
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++)
                unit += nrmMtx[r][c] * nrmMtx[r][c];
        unit = unit > 0.0f ? sqrtf(3.0f / unit) : 0.0f;
    }

    for (int i = 0; i < 3; i++)
    {
        TexCoord* tc = &mat->texCoords[i];


        Mtx texMtx;
        guMtxIdentity(texMtx);

        texMtx[0][0] = tc->scaleX;
        texMtx[1][1] = tc->scaleY;

        texMtx[0][3] = tc->tileX;
        texMtx[1][3] = tc->tileY;

        if (mat->texGen[i] == MAT_TEXGEN_SPHERE && nrmMtx != NULL)
        { // the view normal's -1..1 to 0..1, scaled around the middle, up = the texture's top
            for (int c = 0; c < 3; c++)
            {
                texMtx[0][c] = nrmMtx[0][c] * unit * 0.5f * tc->scaleX;
                texMtx[1][c] = nrmMtx[1][c] * unit * -0.5f * tc->scaleY;
            }
            texMtx[0][3] = 0.5f + tc->tileX;
            texMtx[1][3] = 0.5f + tc->tileY;
        }

        // Texture i -> GX_TEXMTX<i>, the matrix GX_TEXCOORD<i> uses (see SetupCombiner*).
        static const u32 kTexMtx[3] = { GX_TEXMTX0, GX_TEXMTX1, GX_TEXMTX2 };
        GX_LoadTexMtxImm(texMtx, kTexMtx[i], GX_MTX2x4);
    }
}

/* ---------------------------------------------------------------------------
 * Native Wii material (nMaterial.wii, from the .nmat). The stages are
 * sent straight to GX: up to 16 stages, 4 K registers, C0-C2, free choice of
 * texture/texcoord/raster channel per stage.
 * ------------------------------------------------------------------------- */

_Static_assert(NWII_CC_CPREV == GX_CC_CPREV && NWII_CC_ZERO == GX_CC_ZERO && NWII_CC_KONST == GX_CC_KONST, "NWII_CC != GX_CC");
_Static_assert(NWII_CC_TEXC == GX_CC_TEXC && NWII_CC_RASC == GX_CC_RASC && NWII_CC_HALF == GX_CC_HALF, "NWII_CC != GX_CC");
_Static_assert(NWII_CA_APREV == GX_CA_APREV && NWII_CA_KONST == GX_CA_KONST && NWII_CA_ZERO == GX_CA_ZERO, "NWII_CA != GX_CA");
_Static_assert(NWII_TEV_SUB == GX_TEV_SUB && NWII_TEV_COMP_RGB8_EQ == GX_TEV_COMP_RGB8_EQ, "NWII_TEV != GX_TEV");
_Static_assert(NWII_TB_SUBHALF == GX_TB_SUBHALF && NWII_CS_DIVIDE_2 == GX_CS_DIVIDE_2, "NWII_TB/CS != GX");
_Static_assert(NWII_TEVREG2 == GX_TEVREG2 && NWII_TEVPREV == GX_TEVPREV, "NWII_TEVREG != GX");
_Static_assert(NWII_KCSEL_K(0) == GX_TEV_KCSEL_K0 && NWII_KSEL_K_A(3) == GX_TEV_KCSEL_K3_A, "NWII_KCSEL != GX");
_Static_assert(NWII_KSEL_K_R(0) == GX_TEV_KASEL_K0_R && NWII_KSEL_K_A(3) == GX_TEV_KASEL_K3_A, "NWII_KASEL != GX");
_Static_assert(NWII_TEXCOORD_NULL == GX_TEXCOORDNULL && NWII_TEXMAP_NULL == GX_TEXMAP_NULL, "NWII null != GX");

static void Wii_SetupChannels(bool useLight)
{
    GX_SetNumChans(2);

    GXColor white = { 255, 255, 255, 255 };
    GX_SetChanAmbColor(GX_COLOR0A0, white);
    GX_SetChanMatColor(GX_COLOR0A0, white);
    GX_SetChanCtrl(
        GX_COLOR0A0,
        GX_DISABLE,
        GX_SRC_VTX,
        GX_SRC_VTX,
        GX_LIGHTNULL,
        GX_DF_NONE,
        GX_AF_NONE);

    GX_SetChanCtrl(
        GX_COLOR1A1,
        useLight ? GX_ENABLE : GX_DISABLE,
        GX_SRC_REG,
        GX_SRC_REG,
        useLight ? NENGINE_ALL_LIGHTS : GX_LIGHTNULL,
        useLight ? GX_DF_CLAMP : GX_DF_NONE,
        GX_AF_NONE);
}

static u8 Wii_ChannelId(u8 channel)
{
    switch (channel)
    {
        case NWII_CHAN_VERTEX:
            return GX_COLOR0A0;
        case NWII_CHAN_LIGHT:
            return GX_COLOR1A1;
        default:
            return GX_COLORNULL;
    }
}

/* The actor's color for a linked register, if the 3DS stage accepts actor colors
 * and an actor has set one. */
static void Wii_LinkedOverride(const nMaterial* mat, u8 link, GXColor* color)
{
    if (link == NWII_LINK_NONE)
    {
        return;
    }

    int stage = link - 1;
    if (stage < mat->tevStages && stage < NWII_OVERRIDE_COUNT &&
        mat->stages[stage].overrideConstant && gTevOverrideEnabled[stage])
    {
        *color = gTevOverrideColors[stage];
    }
}

static void SetupCombinerWii(nMaterial* mat)
{
    nWiiMaterial* w = mat->wii;

    int count = w->stageCount;
    if (count > WII_MAX_TEV_STAGES)
    {
        count = WII_MAX_TEV_STAGES;
    }

    bool useLight = false;
    for (int i = 0; i < count; i++)
    {
        if (w->stages[i].channel == NWII_CHAN_LIGHT)
        {
            useLight = true;
        }
    }

    Wii_SetupChannels(useLight);

    // Swap tables for nWiiTevStage.texSwap (table 0 stays normal: the raster
    // color uses it). Only TEXA changes; TEXC keeps the texture's color.
    GX_SetTevSwapModeTable(GX_TEV_SWAP0, GX_CH_RED, GX_CH_GREEN, GX_CH_BLUE, GX_CH_ALPHA);
    GX_SetTevSwapModeTable(GX_TEV_SWAP1, GX_CH_RED, GX_CH_GREEN, GX_CH_BLUE, GX_CH_RED);
    GX_SetTevSwapModeTable(GX_TEV_SWAP2, GX_CH_RED, GX_CH_GREEN, GX_CH_BLUE, GX_CH_GREEN);
    GX_SetTevSwapModeTable(GX_TEV_SWAP3, GX_CH_RED, GX_CH_GREEN, GX_CH_BLUE, GX_CH_BLUE);

    GX_SetNumTexGens(3);
    Wii_SetTexCoordGens(mat);

    // Each K register and C0-C2 start value: the material's color, or the actor's
    // color for the 3DS stage it is linked to (Object_ReplaceTevStageColor).
    for (int k = 0; k < NWII_KCOLOR_COUNT; k++)
    {
        nColor c = w->kColors[k];
        GXColor gc = { c.r, c.g, c.b, c.a };
        Wii_LinkedOverride(mat, w->kLink[k], &gc);
        GX_SetTevKColor(GetKColorReg(k), gc);
    }

    for (int r = 0; r < NMAT_WII_TEVREGS; r++)
    {
        nColor c = w->tevRegs[r];
        GXColor gc = { c.r, c.g, c.b, c.a };
        Wii_LinkedOverride(mat, w->regLink[r], &gc);
        GX_SetTevColor(GX_TEVREG0 + r, gc);
    }

    if (count == 0)
    {
        // An empty material is not valid on GX: show the vertex color.
        GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
        GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
        GX_SetNumTevStages(1);
        return;
    }

    for (int i = 0; i < count; i++)
    {
        nWiiTevStage* s = &w->stages[i];
        u8 stage = GX_TEVSTAGE0 + i;

        GX_SetTevDirect(stage);
        u8 texSwap = (s->texSwap < NWII_TEXSWAP_COUNT) ? s->texSwap : NWII_TEXSWAP_RGBA;
        GX_SetTevSwapMode(stage, GX_TEV_SWAP0, GX_TEV_SWAP0 + texSwap);

        u8 texCoord = (s->texCoord <= 2) ? (GX_TEXCOORD0 + s->texCoord) : GX_TEXCOORDNULL;
        u8 texMap = GX_TEXMAP_NULL;
        if (s->texMap <= 2 && mat->textures[s->texMap] != NULL)
        {
            texMap = GX_TEXMAP0 + s->texMap;
        }
        GX_SetTevOrder(stage, texCoord, texMap, Wii_ChannelId(s->channel));

        GX_SetTevKColorSel(stage, s->kColorSel);
        GX_SetTevKAlphaSel(stage, s->kAlphaSel);

        GX_SetTevColorIn(stage, s->colorIn[0], s->colorIn[1], s->colorIn[2], s->colorIn[3]);
        GX_SetTevColorOp(stage, s->colorOp, s->colorBias, s->colorScale,
                         s->colorClamp ? GX_TRUE : GX_FALSE, s->colorDest);

        GX_SetTevAlphaIn(stage, s->alphaIn[0], s->alphaIn[1], s->alphaIn[2], s->alphaIn[3]);
        GX_SetTevAlphaOp(stage, s->alphaOp, s->alphaBias, s->alphaScale,
                         s->alphaClamp ? GX_TRUE : GX_FALSE, s->alphaDest);
    }

    GX_SetNumTevStages(count);
}

#endif
