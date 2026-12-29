#include "nmat.h"
#include "files.h"
#include "debug.h"
#include "object.h" // Object_FreeTexture

#include <stdlib.h>
#include <string.h>
#include <math.h>

/* citro3d values (GPU_TEVSRC / GPU_TEVOP_* / GPU_COMBINEFUNC). Defined here so
 * that this file builds on every platform without citro3d. */
enum
{
    N3_SRC_PRIMARY_COLOR = 0x00,
    N3_SRC_FRAGMENT_PRIMARY_COLOR = 0x01,
    N3_SRC_FRAGMENT_SECONDARY_COLOR = 0x02,
    N3_SRC_TEXTURE0 = 0x03,
    N3_SRC_TEXTURE1 = 0x04,
    N3_SRC_TEXTURE2 = 0x05,
    N3_SRC_TEXTURE3 = 0x06,
    N3_SRC_PREVIOUS_BUFFER = 0x0D,
    N3_SRC_CONSTANT = 0x0E,
    N3_SRC_PREVIOUS = 0x0F,
};

enum
{
    N3_FUNC_REPLACE = 0x00,
    N3_FUNC_MODULATE = 0x01,
    N3_FUNC_ADD = 0x02,
    N3_FUNC_ADD_SIGNED = 0x03,
    N3_FUNC_INTERPOLATE = 0x04,
    N3_FUNC_SUBTRACT = 0x05,
    N3_FUNC_DOT3_RGB = 0x06,
    N3_FUNC_DOT3_RGBA = 0x07,
    N3_FUNC_MULTIPLY_ADD = 0x08,
    N3_FUNC_ADD_MULTIPLY = 0x09,
};

/* ------------------------------------------------------------------------- */

void NMat_PathFor(const char* assetPath, char* out, size_t outSize)
{
    snprintf(out, outSize, "%s", assetPath);

    char* slash = strrchr(out, '/');
    char* dot = strrchr(out, '.');

    if (dot && (!slash || dot > slash))
    {
        *dot = '\0';
    }

    size_t len = strlen(out);
    if (len + 6 <= outSize)
    {
        memcpy(out + len, ".nmat", 6);
    }
}

nWiiMaterial* NMat_AllocWii(void)
{
    nWiiMaterial* w = (nWiiMaterial*)calloc(1, sizeof(nWiiMaterial));
    if (w)
    {
        NMat_InitWiiDefault(w);
    }
    return w;
}

void NMat_FreeWii(nMaterial* mat)
{
    if (mat && mat->wii)
    {
        free(mat->wii);
        mat->wii = NULL;
    }
}

void NMat_WiiStageDefault(nWiiTevStage* st)
{
    memset(st, 0, sizeof(*st));

    st->texCoord = NWII_TEXCOORD_NULL;
    st->texMap = NWII_TEXMAP_NULL;
    st->channel = NWII_CHAN_NULL;

    // Pass the previous stage through.
    st->colorIn[0] = NWII_CC_ZERO;
    st->colorIn[1] = NWII_CC_ZERO;
    st->colorIn[2] = NWII_CC_ZERO;
    st->colorIn[3] = NWII_CC_CPREV;
    st->colorOp = NWII_TEV_ADD;
    st->colorBias = NWII_TB_ZERO;
    st->colorScale = NWII_CS_SCALE_1;
    st->colorClamp = 1;
    st->colorDest = NWII_TEVPREV;

    st->alphaIn[0] = NWII_CA_ZERO;
    st->alphaIn[1] = NWII_CA_ZERO;
    st->alphaIn[2] = NWII_CA_ZERO;
    st->alphaIn[3] = NWII_CA_APREV;
    st->alphaOp = NWII_TEV_ADD;
    st->alphaBias = NWII_TB_ZERO;
    st->alphaScale = NWII_CS_SCALE_1;
    st->alphaClamp = 1;
    st->alphaDest = NWII_TEVPREV;

    st->kColorSel = NWII_KSEL_1;
    st->kAlphaSel = NWII_KSEL_1;
}

void NMat_InitWiiDefault(nWiiMaterial* w)
{
    memset(w, 0, sizeof(*w));

    for (int i = 0; i < NMAT_WII_KCOLORS; i++)
    {
        w->kColors[i] = (nColor){ 255, 255, 255, 255 };
        w->kLink[i] = NWII_LINK_STAGE(i); // K<n> follows 3DS stage n, as before
    }

    // One stage: texture 0 * vertex color.
    w->stageCount = 1;
    nWiiTevStage* st = &w->stages[0];
    NMat_WiiStageDefault(st);
    st->texCoord = 0;
    st->texMap = 0;
    st->channel = NWII_CHAN_VERTEX;
    st->colorIn[0] = NWII_CC_ZERO;
    st->colorIn[1] = NWII_CC_TEXC;
    st->colorIn[2] = NWII_CC_RASC;
    st->colorIn[3] = NWII_CC_ZERO;
    st->alphaIn[0] = NWII_CA_ZERO;
    st->alphaIn[1] = NWII_CA_TEXA;
    st->alphaIn[2] = NWII_CA_RASA;
    st->alphaIn[3] = NWII_CA_ZERO;
}

/* ------------------------------------------------------------------------- */
/* 3DS -> Wii conversion                                                     */
/* ------------------------------------------------------------------------- */

typedef struct
{
    char* warn;
    size_t warnSize;
    int warnCount;

    int directTex; // >= 0: only one texture is used, read it straight from TEXC
    u8 kIndex;     // K register for this stage's constant
    int constReg;  // >= 0: the constant is in C<n>/A<n> instead of a K register

    int lastStage; // the same warning is only given once per stage
    const char* lastWhat;
} ConvCtx;

static void Conv_Warn(ConvCtx* cx, int stage, const char* fmt, const char* what)
{
    if (cx->lastStage == stage && cx->lastWhat == what)
    {
        return;
    }
    cx->lastStage = stage;
    cx->lastWhat = what;
    cx->warnCount++;

    if (!cx->warn || cx->warnSize == 0)
    {
        return;
    }

    size_t len = strlen(cx->warn);
    if (len >= cx->warnSize - 1)
    {
        return;
    }

    char line[160];
    snprintf(line, sizeof(line), fmt, what);
    snprintf(cx->warn + len, cx->warnSize - len, "3DS stage %d: %s\n", stage, line);
}

static void Conv_WantChannel(ConvCtx* cx, nWiiTevStage* st, int stage, u8 chan)
{
    if (st->channel == NWII_CHAN_NULL || st->channel == chan)
    {
        st->channel = chan;
        return;
    }

    Conv_Warn(cx, stage, "%s", "uses both vertex color and lighting; GX has one raster channel per stage (lighting is used)");
    st->channel = NWII_CHAN_LIGHT;
}

static void Conv_WantKSel(ConvCtx* cx, u8* sel, int stage, u8 want)
{
    if (*sel == NWII_KSEL_1 || *sel == want)
    {
        *sel = want;
        return;
    }

    Conv_Warn(cx, stage, "%s", "uses the constant with different channels; GX has one K selection per stage");
}

/* RGB input: 3DS source + operand -> NWII_CC_* */
static u8 Conv_ColorIn(ConvCtx* cx, nWiiTevStage* st, int stage, u8 src, u8 op)
{
    // 3DS RGB operand: 0 color, 1 1-color, 2 alpha, 3 1-alpha,
    //                  4 R, 5 1-R, 8 G, 9 1-G, 12 B, 13 1-B
    bool invert = (op & 1) != 0;
    int kind = 0; // 0 color, 1 alpha, 2 R, 3 G, 4 B

    switch (op & ~1)
    {
        case 0x02:
            kind = 1;
            break;
        case 0x04:
            kind = 2;
            break;
        case 0x08:
            kind = 3;
            break;
        case 0x0C:
            kind = 4;
            break;
        default:
            kind = 0;
            break;
    }

    if (invert)
    {
        Conv_Warn(cx, stage, "%s", "the 1-x operand does not exist as a GX input (x is used, fix by hand with SUB or ONE)");
    }

    if (kind >= 2 && src != N3_SRC_CONSTANT)
    {
        Conv_Warn(cx, stage, "%s", "R/G/B operand on a non-constant needs a swap table on GX (full color is used)");
        kind = 0;
    }

    bool alpha = (kind == 1);

    switch (src)
    {
        case N3_SRC_PRIMARY_COLOR:
            Conv_WantChannel(cx, st, stage, NWII_CHAN_VERTEX);
            return alpha ? NWII_CC_RASA : NWII_CC_RASC;

        case N3_SRC_FRAGMENT_PRIMARY_COLOR:
        case N3_SRC_FRAGMENT_SECONDARY_COLOR:
            Conv_WantChannel(cx, st, stage, NWII_CHAN_LIGHT);
            return alpha ? NWII_CC_RASA : NWII_CC_RASC;

        case N3_SRC_TEXTURE0:
        case N3_SRC_TEXTURE1:
        case N3_SRC_TEXTURE2:
        {
            int t = src - N3_SRC_TEXTURE0;
            if (cx->directTex == t)
            {
                st->texCoord = (u8)t;
                st->texMap = (u8)t;
                return alpha ? NWII_CC_TEXA : NWII_CC_TEXC;
            }
            return (u8)((alpha ? NWII_CC_A0 : NWII_CC_C0) + 2 * t);
        }

        case N3_SRC_CONSTANT:
        {
            if (cx->constReg >= 0)
            {
                if (kind >= 2)
                {
                    Conv_Warn(cx, stage, "%s", "R/G/B operand on a constant in C0-C2 does not exist on GX (full color is used)");
                }
                return (u8)((alpha ? NWII_CC_A0 : NWII_CC_C0) + 2 * cx->constReg);
            }

            u8 k = cx->kIndex;
            u8 want = NWII_KCSEL_K(k);
            if (kind == 1)
                want = NWII_KSEL_K_A(k);
            else if (kind == 2)
                want = NWII_KSEL_K_R(k);
            else if (kind == 3)
                want = NWII_KSEL_K_G(k);
            else if (kind == 4)
                want = NWII_KSEL_K_B(k);
            Conv_WantKSel(cx, &st->kColorSel, stage, want);
            return NWII_CC_KONST;
        }

        case N3_SRC_PREVIOUS_BUFFER:
            Conv_Warn(cx, stage, "%s", "the combiner buffer does not exist on GX (previous is used; use C0-C2 by hand)");
            return alpha ? NWII_CC_APREV : NWII_CC_CPREV;

        case N3_SRC_PREVIOUS:
            return alpha ? NWII_CC_APREV : NWII_CC_CPREV;

        default:
            Conv_Warn(cx, stage, "%s", "unknown source / TEXTURE3 (zero is used)");
            return NWII_CC_ZERO;
    }
}

/* Alpha input: 3DS source + alpha operand -> NWII_CA_* */
static u8 Conv_AlphaIn(ConvCtx* cx, nWiiTevStage* st, int stage, u8 src, u8 op)
{
    // 3DS alpha operand: 0 A, 1 1-A, 2 R, 3 1-R, 4 G, 5 1-G, 6 B, 7 1-B
    bool invert = (op & 1) != 0;
    int kind = (op >> 1) & 3; // 0 A, 1 R, 2 G, 3 B

    if (invert)
    {
        Conv_Warn(cx, stage, "%s", "alpha: the 1-x operand does not exist as a GX input (x is used)");
    }

    // R/G/B of the texture sampled in this stage: a GX swap table makes TEXA read it.
    bool texSwap = false;
    if (kind != 0 && src >= N3_SRC_TEXTURE0 && src <= N3_SRC_TEXTURE2 &&
        cx->directTex == src - N3_SRC_TEXTURE0)
    {
        u8 want = (u8)kind; // 1 R, 2 G, 3 B = NWII_TEXSWAP_A_RED/GREEN/BLUE
        if (st->texSwap == NWII_TEXSWAP_RGBA || st->texSwap == want)
        {
            st->texSwap = want;
            texSwap = true;
        }
        else
        {
            Conv_Warn(cx, stage, "%s", "alpha: two different R/G/B operands of the texture; GX has one swap per stage");
        }
    }

    if (kind != 0 && src != N3_SRC_CONSTANT && !texSwap)
    {
        Conv_Warn(cx, stage, "%s", "alpha: R/G/B operand on a non-constant needs a swap table on GX (alpha is used)");
        kind = 0;
    }

    switch (src)
    {
        case N3_SRC_PRIMARY_COLOR:
            Conv_WantChannel(cx, st, stage, NWII_CHAN_VERTEX);
            return NWII_CA_RASA;

        case N3_SRC_FRAGMENT_PRIMARY_COLOR:
        case N3_SRC_FRAGMENT_SECONDARY_COLOR:
            Conv_WantChannel(cx, st, stage, NWII_CHAN_LIGHT);
            return NWII_CA_RASA;

        case N3_SRC_TEXTURE0:
        case N3_SRC_TEXTURE1:
        case N3_SRC_TEXTURE2:
        {
            int t = src - N3_SRC_TEXTURE0;
            if (cx->directTex == t)
            {
                st->texCoord = (u8)t;
                st->texMap = (u8)t;
                return NWII_CA_TEXA;
            }
            return (u8)(NWII_CA_A0 + t);
        }

        case N3_SRC_CONSTANT:
        {
            if (cx->constReg >= 0)
            {
                if (kind != 0)
                {
                    Conv_Warn(cx, stage, "%s", "alpha: R/G/B operand on a constant in C0-C2 does not exist on GX (alpha is used)");
                }
                return (u8)(NWII_CA_A0 + cx->constReg);
            }

            u8 k = cx->kIndex;
            u8 want = NWII_KSEL_K_A(k);
            if (kind == 1)
                want = NWII_KSEL_K_R(k);
            else if (kind == 2)
                want = NWII_KSEL_K_G(k);
            else if (kind == 3)
                want = NWII_KSEL_K_B(k);
            Conv_WantKSel(cx, &st->kAlphaSel, stage, want);
            return NWII_CA_KONST;
        }

        case N3_SRC_PREVIOUS_BUFFER:
            Conv_Warn(cx, stage, "%s", "alpha: the combiner buffer does not exist on GX (previous is used)");
            return NWII_CA_APREV;

        case N3_SRC_PREVIOUS:
            return NWII_CA_APREV;

        default:
            return NWII_CA_ZERO;
    }
}

/* Sets a, b, c, d, op and bias so that GX computes the same as the 3DS function.
 * GX: out = d (+/-) (a * (1 - c) + b * c) + bias */
static void Conv_Formula(ConvCtx* cx, int stage, u8 func, u8 A, u8 B, u8 C, u8 zero,
                         u8* in, u8* op, u8* bias, bool alpha)
{
    *op = NWII_TEV_ADD;
    *bias = NWII_TB_ZERO;

    switch (func)
    {
        case N3_FUNC_REPLACE: // A
            in[0] = zero, in[1] = zero, in[2] = zero, in[3] = A;
            break;

        case N3_FUNC_MODULATE: // A * B
            in[0] = zero, in[1] = A, in[2] = B, in[3] = zero;
            break;

        case N3_FUNC_ADD: // A + B
            in[0] = A, in[1] = zero, in[2] = zero, in[3] = B;
            break;

        case N3_FUNC_ADD_SIGNED: // A + B - 0.5
            in[0] = A, in[1] = zero, in[2] = zero, in[3] = B;
            *bias = NWII_TB_SUBHALF;
            break;

        case N3_FUNC_INTERPOLATE: // A * C + B * (1 - C)
            in[0] = B, in[1] = A, in[2] = C, in[3] = zero;
            break;

        case N3_FUNC_SUBTRACT: // A - B
            in[0] = B, in[1] = zero, in[2] = zero, in[3] = A;
            *op = NWII_TEV_SUB;
            break;

        case N3_FUNC_MULTIPLY_ADD: // A * B + C
            in[0] = zero, in[1] = A, in[2] = B, in[3] = C;
            break;

        case N3_FUNC_ADD_MULTIPLY: // (A + B) * C
            Conv_Warn(cx, stage, "%s", alpha ? "alpha: ADD_MULTIPLY needs 2 GX stages (A * C is used)"
                                             : "ADD_MULTIPLY needs 2 GX stages (A * C is used)");
            in[0] = zero, in[1] = A, in[2] = C, in[3] = zero;
            break;

        default: // DOT3_RGB / DOT3_RGBA
            Conv_Warn(cx, stage, "%s", "DOT3 does not exist on GX (REPLACE A is used)");
            in[0] = zero, in[1] = zero, in[2] = zero, in[3] = A;
            break;
    }
}

/* How many inputs (A, B, C) the 3DS function reads. Unused inputs are ignored,
 * so that e.g. B/C under REPLACE do not take a texture, constant or raster channel. */
static int Conv_FuncInputs(u8 func)
{
    switch (func)
    {
        case N3_FUNC_REPLACE:
            return 1;
        case N3_FUNC_INTERPOLATE:
        case N3_FUNC_MULTIPLY_ADD:
        case N3_FUNC_ADD_MULTIPLY:
            return 3;
        default:
            return 2;
    }
}

static bool Conv_StageUsesSrc(const nTevStage* t, u8 src)
{
    const u8 rgb[3] = { t->srcA, t->srcB, t->srcC };
    const u8 alpha[3] = { t->srcA_alpha, t->srcB_alpha, t->srcC_alpha };
    int nRgb = Conv_FuncInputs(t->func);
    int nAlpha = Conv_FuncInputs(t->func_alpha);

    for (int i = 0; i < nRgb; i++)
        if (rgb[i] == src)
            return true;
    for (int i = 0; i < nAlpha; i++)
        if (alpha[i] == src)
            return true;
    return false;
}

bool NMat_SeeThrough(const nMaterial* mat, const nColor stageColors[], u8 stageColorMask)
{
    int stages = mat->tevStages > NMAT_3DS_MAX_STAGES ? NMAT_3DS_MAX_STAGES : mat->tevStages;
    for (int i = 0; i < stages; i++)
    {
        const nTevStage* t = &mat->stages[i];
        // the stage's constant: the one an actor set this draw, if it may (as the platforms do)
        nColor c = t->constant;
        if (stageColors != NULL && t->overrideConstant && (stageColorMask & (1 << i)))
            c = stageColors[i];
        if (c.a == 255)
            continue;
        const u8 alpha[3] = { t->srcA_alpha, t->srcB_alpha, t->srcC_alpha };
        int nAlpha = Conv_FuncInputs(t->func_alpha);
        for (int k = 0; k < nAlpha; k++)
            if (alpha[k] == N3_SRC_CONSTANT)
                return true;
    }
    return false;
}

static bool ColorEq(nColor a, nColor b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

int NMat_ConvertToWii(const nMaterial* mat, nWiiMaterial* out, char* warnings, size_t warningsSize)
{
    ConvCtx cx = { 0 };
    cx.warn = warnings;
    cx.warnSize = warningsSize;
    cx.directTex = -1;
    cx.constReg = -1;
    cx.lastStage = -1;

    if (warnings && warningsSize > 0)
    {
        warnings[0] = '\0';
    }

    memset(out, 0, sizeof(*out));
    for (int i = 0; i < NMAT_WII_KCOLORS; i++)
    {
        out->kColors[i] = (nColor){ 255, 255, 255, 255 };
    }

    int stages = mat->tevStages;
    if (stages > NMAT_3DS_MAX_STAGES)
    {
        stages = NMAT_3DS_MAX_STAGES;
    }

    if (stages == 0)
    {
        // No 3DS stages: show the vertex color.
        out->stageCount = 1;
        nWiiTevStage* st = &out->stages[0];
        NMat_WiiStageDefault(st);
        st->channel = NWII_CHAN_VERTEX;
        st->colorIn[3] = NWII_CC_RASC;
        st->alphaIn[3] = NWII_CA_RASA;
        return 0;
    }

    // Which textures are used?
    bool usedTex[3] = { false, false, false };
    int usedCount = 0;
    for (int i = 0; i < stages; i++)
    {
        for (int t = 0; t < 3; t++)
        {
            if (!usedTex[t] && Conv_StageUsesSrc(&mat->stages[i], (u8)(N3_SRC_TEXTURE0 + t)))
            {
                usedTex[t] = true;
                usedCount++;
            }
        }
    }

    int n = 0;

    if (usedCount == 1)
    {
        // One texture: every stage that needs it samples it directly (no extra stage).
        for (int t = 0; t < 3; t++)
        {
            if (usedTex[t])
            {
                cx.directTex = t;
            }
        }
    }
    else
    {
        // Several textures: a GX stage can only sample one, so each one
        // is first loaded into its own register (C0/C1/C2), as the old Wii path did.
        for (int t = 0; t < 3; t++)
        {
            if (!usedTex[t])
            {
                continue;
            }

            nWiiTevStage* st = &out->stages[n++];
            NMat_WiiStageDefault(st);
            st->texCoord = (u8)t;
            st->texMap = (u8)t;
            st->colorIn[3] = NWII_CC_TEXC;
            st->alphaIn[3] = NWII_CA_TEXA;
            st->colorDest = (u8)(NWII_TEVREG0 + t);
            st->alphaDest = (u8)(NWII_TEVREG0 + t);
        }
    }

    // Constants: stage 0-3 get K0-K3 (the same number as Object_ReplaceTevStageColor).
    // Stage 4-5 use a K register with the same color, a free K register, or
    // else a free C0-C2 (one not used for textures) with the color as its start value.
    u8 kForStage[NMAT_3DS_MAX_STAGES];
    int regForStage[NMAT_3DS_MAX_STAGES];
    bool kUsed[NMAT_WII_KCOLORS] = { false, false, false, false };
    bool regUsed[NMAT_WII_TEVREGS] = { false, false, false };

    for (int t = 0; t < 3; t++)
    {
        regUsed[t] = (usedCount > 1) && usedTex[t];
    }

    for (int i = 0; i < stages; i++)
    {
        kForStage[i] = (u8)(i % NMAT_WII_KCOLORS);
        regForStage[i] = -1;
    }

    for (int i = 0; i < stages && i < NMAT_WII_KCOLORS; i++)
    {
        if (Conv_StageUsesSrc(&mat->stages[i], N3_SRC_CONSTANT))
        {
            kUsed[i] = true;
            out->kColors[i] = mat->stages[i].constant;
            out->kLink[i] = NWII_LINK_STAGE(i);
        }
    }

    for (int i = NMAT_WII_KCOLORS; i < stages; i++)
    {
        if (!Conv_StageUsesSrc(&mat->stages[i], N3_SRC_CONSTANT))
        {
            continue;
        }

        nColor c = mat->stages[i].constant;
        int k = -1;
        int r = -1;

        for (int j = 0; j < NMAT_WII_KCOLORS && k < 0; j++)
            if (kUsed[j] && ColorEq(out->kColors[j], c))
                k = j;

        for (int j = 0; j < NMAT_WII_TEVREGS && k < 0 && r < 0; j++)
            if (regUsed[j] && !((usedCount > 1) && usedTex[j]) && ColorEq(out->tevRegs[j], c))
                r = j;

        for (int j = 0; j < NMAT_WII_KCOLORS && k < 0 && r < 0; j++)
            if (!kUsed[j])
                k = j;

        for (int j = 0; j < NMAT_WII_TEVREGS && k < 0 && r < 0; j++)
            if (!regUsed[j])
                r = j;

        if (k >= 0)
        {
            kUsed[k] = true;
            out->kColors[k] = c;
            kForStage[i] = (u8)k;
            if (out->kLink[k] == NWII_LINK_NONE)
                out->kLink[k] = NWII_LINK_STAGE(i); // shared: the first stage wins
        }
        else if (r >= 0)
        {
            regUsed[r] = true;
            out->tevRegs[r] = c;
            regForStage[i] = r;
            out->regLink[r] = NWII_LINK_STAGE(i);
        }
        else
        {
            Conv_Warn(&cx, i, "%s", "no free K register or C0-C2; shares the color with another stage");
        }
    }

    for (int i = 0; i < stages && n < NMAT_WII_MAX_STAGES; i++)
    {
        const nTevStage* t = &mat->stages[i];
        nWiiTevStage* st = &out->stages[n++];
        NMat_WiiStageDefault(st);
        cx.kIndex = kForStage[i];
        cx.constReg = regForStage[i];

        int nRgb = Conv_FuncInputs(t->func);
        int nAlpha = Conv_FuncInputs(t->func_alpha);

        u8 A = Conv_ColorIn(&cx, st, i, t->srcA, t->modeA);
        u8 B = (nRgb >= 2) ? Conv_ColorIn(&cx, st, i, t->srcB, t->modeB) : NWII_CC_ZERO;
        u8 C = (nRgb >= 3) ? Conv_ColorIn(&cx, st, i, t->srcC, t->modeC) : NWII_CC_ZERO;
        Conv_Formula(&cx, i, t->func, A, B, C, NWII_CC_ZERO, st->colorIn, &st->colorOp, &st->colorBias, false);
        st->colorScale = (t->scale <= NWII_CS_SCALE_4) ? t->scale : NWII_CS_SCALE_1;

        u8 a = Conv_AlphaIn(&cx, st, i, t->srcA_alpha, t->modeA_alpha);
        u8 b = (nAlpha >= 2) ? Conv_AlphaIn(&cx, st, i, t->srcB_alpha, t->modeB_alpha) : NWII_CA_ZERO;
        u8 c = (nAlpha >= 3) ? Conv_AlphaIn(&cx, st, i, t->srcC_alpha, t->modeC_alpha) : NWII_CA_ZERO;
        Conv_Formula(&cx, i, t->func_alpha, a, b, c, NWII_CA_ZERO, st->alphaIn, &st->alphaOp, &st->alphaBias, true);
        st->alphaScale = (t->scale_alpha <= NWII_CS_SCALE_4) ? t->scale_alpha : NWII_CS_SCALE_1;

        if (t->saveToBuffer && i + 2 < stages)
        {
            bool read = false;
            for (int j = i + 1; j < stages; j++)
            {
                read |= Conv_StageUsesSrc(&mat->stages[j], N3_SRC_PREVIOUS_BUFFER);
            }
            if (read)
            {
                Conv_Warn(&cx, i, "%s", "writes to the combiner buffer; on Wii write to C0-C2 by hand and read it later");
            }
        }
    }

    out->stageCount = (u8)n;
    return cx.warnCount;
}

/* ------------------------------------------------------------------------- */
/* Reading                                                                   */
/* ------------------------------------------------------------------------- */

typedef struct
{
    u8 flags;
    nColor prim, env;
    u8 blendMode;
    TexCoord tc[3];
    u8 cullMode; // MAT_CULL_* (version 6+)
    u8 texSegment[3]; // version 7+
    u8 texGen[3];     // version 10+
    u8 stageCount;
    nTevStage stages[NMAT_3DS_MAX_STAGES];
    nColor bufferColor;
    nWiiMaterial wii;
    NMatTexRef tex[NMAT_TEX_SLOTS];
    u8 extraCount;                 // EXTRA (version 8+)
    nTex* extra[NMAT_MAX_EXTRA];   // read: owned by the entry until a slot takes them; write: the slot's
    u8 broken;                     // a texture could not be read: the rest of the file is not trusted
    char codeName[NMAT_CODE_NAME_LEN]; // NAME (version 9+)
} NMatEntry;

/* Frees the extra textures an entry read and no slot took. */
static void FreeEntryExtras(NMatEntry* e)
{
    for (int i = 0; i < e->extraCount; i++)
    {
        Object_FreeTexture(e->extra[i]);
    }
    e->extraCount = 0;
}

/* A texture slot to set once the whole file is read (sources are looked up
 * before any slot is changed, so it does not matter which entry comes first). */
typedef struct
{
    nMaterial* mat;
    u8 slot;
    NMatTexRef ref;
    nTex* resolved;
} PendingTex;

nMaterialSlot* NMat_FindSlot(Nmb* nmb, const char* name)
{
    if (!nmb || !name)
    {
        return NULL;
    }

    for (int i = 0; i < nmb->materialCount; i++)
    {
        if (strcmp(nmb->materials[i].name, name) == 0)
        {
            return &nmb->materials[i];
        }
    }

    // "mesh#N": the material of submesh N of that mesh (old .nmb / old .nmat).
    const char* hash = strrchr(name, '#');
    if (!hash || hash[1] < '0' || hash[1] > '9')
    {
        return NULL;
    }
    int sub = atoi(hash + 1);
    size_t meshLen = (size_t)(hash - name);
    for (int m = 0; m < nmb->meshCount; m++)
    {
        nMesh* mesh = nmb->mesh[m];
        if (mesh && strlen(mesh->name) == meshLen && strncmp(mesh->name, name, meshLen) == 0 &&
            sub < mesh->submesh_count)
        {
            return Nmb_SlotOf(nmb, &mesh->submeshes[sub]);
        }
    }
    return NULL;
}

static nTex* ResolveTexRef(Nmb** nmbs, int nmbCount, const NMatTexRef* r)
{
    if (r->kind == NMAT_TEX_NONE)
    {
        return NULL;
    }

    if (r->nmb >= nmbCount || !nmbs[r->nmb] || r->slot >= NMAT_TEX_SLOTS)
    {
        return NULL;
    }

    nMaterialSlot* slot = NMat_FindSlot(nmbs[r->nmb], r->name);
    return slot ? slot->mat.textures[r->slot] : NULL;
}

#ifndef __EDITOR__
static bool TextureInUse(Nmb** nmbs, int nmbCount, const nTex* tex)
{
    for (int n = 0; n < nmbCount; n++)
    {
        for (int i = 0; nmbs[n] && i < nmbs[n]->materialCount; i++)
            for (int t = 0; t < 4; t++)
                if (nmbs[n]->materials[i].mat.textures[t] == tex)
                    return true;
    }
    return false;
}
#endif

static void ApplyPendingTextures(Nmb** nmbs, int nmbCount, PendingTex* p, int count)
{
    // 1) Look everything up while all slots still hold the Blender textures.
    for (int i = 0; i < count; i++)
    {
        p[i].resolved = ResolveTexRef(nmbs, nmbCount, &p[i].ref);
        if (p[i].ref.kind == NMAT_TEX_REF && !p[i].resolved)
        {
            Debug_Log("NMAT: texture '%s' slot %u not found, Blender texture kept",
                      p[i].ref.name, p[i].ref.slot);
        }
    }

    // 2) Set them, and remember what was replaced.
    nTex** old = (nTex**)calloc((size_t)(count > 0 ? count : 1), sizeof(nTex*));
    for (int i = 0; i < count; i++)
    {
        if (p[i].ref.kind == NMAT_TEX_REF && !p[i].resolved)
            continue;
        if (old)
            old[i] = p[i].mat->textures[p[i].slot];
        p[i].mat->textures[p[i].slot] = p[i].resolved;
    }

#ifndef __EDITOR__
    // 3) Blender textures nothing uses any more: free them now (saves memory on
    //    Wii/3DS, and the object's unload only frees textures a material uses).
    //    The editor keeps them: the material's blenderMat still points to them.
    if (old)
    {
        for (int i = 0; i < count; i++)
        {
            nTex* t = old[i];
            if (!t || t == p[i].resolved)
                continue;
            bool seen = false;
            for (int j = 0; j < i; j++)
                if (old[j] == t)
                    seen = true;
            if (!seen && !TextureInUse(nmbs, nmbCount, t))
                Object_FreeTexture(t);
        }
    }
#endif

    free(old);
}

static nColor ReadColor(FILE* f)
{
    nColor c;
    c.r = ReadU8(f);
    c.g = ReadU8(f);
    c.b = ReadU8(f);
    c.a = ReadU8(f);
    return c;
}

static void Read3dsStage(FILE* f, nTevStage* s)
{
    s->srcA = ReadU8(f);
    s->srcB = ReadU8(f);
    s->srcC = ReadU8(f);
    s->srcA_alpha = ReadU8(f);
    s->srcB_alpha = ReadU8(f);
    s->srcC_alpha = ReadU8(f);
    s->modeA = ReadU8(f);
    s->modeB = ReadU8(f);
    s->modeC = ReadU8(f);
    s->modeA_alpha = ReadU8(f);
    s->modeB_alpha = ReadU8(f);
    s->modeC_alpha = ReadU8(f);
    s->func = ReadU8(f);
    s->func_alpha = ReadU8(f);
    s->scale = ReadU8(f);
    s->scale_alpha = ReadU8(f);
    s->saveToBuffer = ReadU8(f);
    s->overrideConstant = ReadU8(f);
    s->constant = ReadColor(f);
}

static void ReadWiiStage(FILE* f, nWiiTevStage* s, u32 version)
{
    s->texCoord = ReadU8(f);
    s->texMap = ReadU8(f);
    s->channel = ReadU8(f);
    for (int i = 0; i < 4; i++)
        s->colorIn[i] = ReadU8(f);
    s->colorOp = ReadU8(f);
    s->colorBias = ReadU8(f);
    s->colorScale = ReadU8(f);
    s->colorClamp = ReadU8(f);
    s->colorDest = ReadU8(f);
    for (int i = 0; i < 4; i++)
        s->alphaIn[i] = ReadU8(f);
    s->alphaOp = ReadU8(f);
    s->alphaBias = ReadU8(f);
    s->alphaScale = ReadU8(f);
    s->alphaClamp = ReadU8(f);
    s->alphaDest = ReadU8(f);
    s->kColorSel = ReadU8(f);
    s->kAlphaSel = ReadU8(f);
    s->texSwap = (version >= 5) ? ReadU8(f) : NWII_TEXSWAP_RGBA;
    if (s->texSwap >= NWII_TEXSWAP_COUNT)
        s->texSwap = NWII_TEXSWAP_RGBA;
}

static void ReadEntryBody(FILE* f, NMatEntry* e, u32 version)
{
    if (e->flags & NMAT_FLAG_COMMON)
    {
        e->prim = ReadColor(f);
        e->env = ReadColor(f);
        e->blendMode = ReadU8(f);
        for (int t = 0; t < 3; t++)
        {
            e->tc[t].scaleX = ReadFloat(f);
            e->tc[t].scaleY = ReadFloat(f);
            e->tc[t].tileX = ReadFloat(f);
            e->tc[t].tileY = ReadFloat(f);
            e->tc[t].scrollX = ReadFloat(f);
            e->tc[t].scrollY = ReadFloat(f);
        }
        e->cullMode = version >= 6 ? ReadU8(f) : MAT_CULL_BACK;
        for (int t = 0; t < 3; t++)
        {
            e->texSegment[t] = version >= 7 ? ReadU8(f) : 0;
        }
        for (int t = 0; t < 3; t++)
        {
            e->texGen[t] = version >= 10 ? ReadU8(f) : MAT_TEXGEN_UV;
        }
    }

    if (e->flags & NMAT_FLAG_3DS)
    {
        u8 count = ReadU8(f);
        e->stageCount = (count > NMAT_3DS_MAX_STAGES) ? NMAT_3DS_MAX_STAGES : count;
        for (int i = 0; i < count; i++)
        {
            nTevStage discard;
            Read3dsStage(f, (i < NMAT_3DS_MAX_STAGES) ? &e->stages[i] : &discard);
        }
        e->bufferColor = ReadColor(f);
    }

    if (e->flags & NMAT_FLAG_WII)
    {
        u8 count = ReadU8(f);
        e->wii.stageCount = (count > NMAT_WII_MAX_STAGES) ? NMAT_WII_MAX_STAGES : count;
        for (int k = 0; k < NMAT_WII_KCOLORS; k++)
            e->wii.kColors[k] = ReadColor(f);
        for (int r = 0; r < NMAT_WII_TEVREGS; r++)
            e->wii.tevRegs[r] = ReadColor(f);
        if (version >= 2)
        {
            for (int k = 0; k < NMAT_WII_KCOLORS; k++)
                e->wii.kLink[k] = ReadU8(f);
            for (int r = 0; r < NMAT_WII_TEVREGS; r++)
                e->wii.regLink[r] = ReadU8(f);
        }
        else
        {
            // Version 1 had no links: K<n> followed 3DS stage n.
            for (int k = 0; k < NMAT_WII_KCOLORS; k++)
                e->wii.kLink[k] = NWII_LINK_STAGE(k);
            for (int r = 0; r < NMAT_WII_TEVREGS; r++)
                e->wii.regLink[r] = NWII_LINK_NONE;
        }
        for (int i = 0; i < count; i++)
        {
            nWiiTevStage discard;
            ReadWiiStage(f, (i < NMAT_WII_MAX_STAGES) ? &e->wii.stages[i] : &discard, version);
        }
    }

    if (e->flags & NMAT_FLAG_TEX)
    {
        for (int t = 0; t < NMAT_TEX_SLOTS; t++)
        {
            NMatTexRef* r = &e->tex[t];
            r->kind = ReadU8(f);
            if (r->kind == NMAT_TEX_REF)
            {
                r->nmb = ReadU16(f);
                u8 len = ReadU8(f);
                char name[256];
                if (len > 0)
                    ReadExact(f, name, 1, len);
                name[len] = '\0';
                if (version >= 4)
                {
                    snprintf(r->name, sizeof(r->name), "%.*s", (int)sizeof(r->name) - 1, name);
                }
                else
                {
                    u16 sub = ReadU16(f);
                    snprintf(r->name, sizeof(r->name), "%.50s#%u", name, (unsigned)sub);
                }
                r->slot = ReadU8(f);
            }
        }
    }

    if (e->flags & NMAT_FLAG_EXTRA)
    {
        u8 count = ReadU8(f);
        for (int i = 0; i < count; i++)
        {
            nTex* tex = NULL;
            if (!ReadNMeshTexture(f, &tex))
            {
                e->broken = 1;
                break;
            }
            if (tex != NULL && e->extraCount < NMAT_MAX_EXTRA)
            {
                e->extra[e->extraCount++] = tex;
            }
            else
            {
                Object_FreeTexture(tex);
            }
        }
    }

    if (!e->broken && (e->flags & NMAT_FLAG_NAME))
    {
        u8 len = ReadU8(f);
        char name[256];
        if (len > 0 && !ReadExact(f, name, 1, len))
        {
            e->broken = 1;
            len = 0;
        }
        name[len] = '\0';
        snprintf(e->codeName, sizeof(e->codeName), "%.*s", (int)sizeof(e->codeName) - 1, name);
    }
}

static void ApplyEntry(nMaterial* mat, const NMatEntry* e)
{
    if (e->flags & NMAT_FLAG_COMMON)
    {
        mat->colPrim = e->prim;
        mat->colEnv = e->env;
        mat->blendMode = e->blendMode;
        mat->cullMode = e->cullMode;
        memcpy(mat->texSegment, e->texSegment, sizeof(mat->texSegment));
        memcpy(mat->texGen, e->texGen, sizeof(mat->texGen));
        for (int t = 0; t < 3; t++)
        {
            mat->texCoords[t] = e->tc[t];
        }
    }

    if (e->flags & NMAT_FLAG_3DS)
    {
        mat->tevStages = e->stageCount;
        memcpy(mat->stages, e->stages, sizeof(mat->stages));
        mat->bufferColor = e->bufferColor;
    }

#if defined(__WII__) || defined(__EDITOR__)
    if (e->flags & NMAT_FLAG_WII)
    {
        if (!mat->wii)
        {
            mat->wii = (nWiiMaterial*)calloc(1, sizeof(nWiiMaterial));
        }
        if (mat->wii)
        {
            *mat->wii = e->wii;
        }
    }
#endif

    mat->nmatFlags |= e->flags & (u8)~(NMAT_FLAG_EXTRA | NMAT_FLAG_NAME); // these live in the slot
}

/* The key of an entry: the nmb and the material name (version 1-3 entries
 * were per submesh and are read as "mesh#submesh"). */
static bool ReadEntryKey(FILE* f, u32 version, u16* nmbIndex, char name[256])
{
    *nmbIndex = ReadU16(f);
    u16 subIndex = 0;
    if (version < 4)
    {
        ReadU16(f); // mesh index: the name decides
        subIndex = ReadU16(f);
    }

    u8 nameLen = ReadU8(f);
    if (nameLen > 0 && !ReadExact(f, name, 1, nameLen))
    {
        return false;
    }
    name[nameLen] = '\0';

    if (version < 4)
    {
        char mesh[256];
        memcpy(mesh, name, (size_t)nameLen + 1);
        snprintf(name, 256, "%.240s#%u", mesh, (unsigned)subIndex);
    }
    return true;
}

static nMaterialSlot* FindEntrySlot(Nmb** nmbs, int nmbCount, u16 nmbIndex, const char* name)
{
    if (nmbIndex >= nmbCount || !nmbs[nmbIndex])
    {
        return NULL;
    }
    return NMat_FindSlot(nmbs[nmbIndex], name);
}

/* the path from the assets folder on, for messages on screen */
static const char* NMat_ShortPath(const char* fullPath)
{
    const char* a = strstr(fullPath, "assets/");
    return a ? a + 7 : fullPath;
}

int NMat_ApplyFile(const char* fullPath, Nmb** nmbs, int nmbCount)
{
    FILE* f = fopen(fullPath, "rb");
    if (!f)
    {
        return -1; // no overrides for this asset
    }

    char magic[4];
    if (!ReadExact(f, magic, 1, 4) || memcmp(magic, "NMAT", 4) != 0)
    {
        Debug_Error("material file %s: not an .nmat file", NMat_ShortPath(fullPath));
        fclose(f);
        return -1;
    }

    u32 version = ReadU32(f);
    if (version < 1 || version > NMAT_VERSION)
    {
        Debug_Error("material file %s: version %u is not supported", NMat_ShortPath(fullPath), version);
        fclose(f);
        return -1;
    }

    u32 count = ReadU32(f);
    int applied = 0;

    // Large struct (Wii stages): keep it off the stack on 3DS.
    NMatEntry* e = (NMatEntry*)malloc(sizeof(NMatEntry));
    if (!e)
    {
        fclose(f);
        return -1;
    }

    PendingTex* pending = NULL;
    int pendingCount = 0;

    for (u32 i = 0; i < count; i++)
    {
        memset(e, 0, sizeof(*e));

        u16 nmbIndex = 0;
        char name[256];
        if (!ReadEntryKey(f, version, &nmbIndex, name))
        {
            break;
        }

        e->flags = ReadU8(f);
        ReadEntryBody(f, e, version);

        if (feof(f) || ferror(f) || e->broken)
        {
            Debug_Error("material file %s: cut short", NMat_ShortPath(fullPath));
            FreeEntryExtras(e);
            break;
        }

        nMaterialSlot* slot = FindEntrySlot(nmbs, nmbCount, nmbIndex, name);
        if (!slot)
        {
            Debug_Log("NMAT: material '%s' not found (renamed or removed in Blender?), entry kept in the file", name);
            FreeEntryExtras(e);
            continue;
        }

        nMaterial* mat = &slot->mat;
        ApplyEntry(mat, e);
        applied++;

        if (e->flags & NMAT_FLAG_EXTRA)
        {
            // uploaded now, so the first swap in the game does not stall
            for (int x = 0; x < e->extraCount; x++)
            {
                Platform_Tex_EnsureUploaded(e->extra[x]);
            }
            Nmb_SetMaterialExtras(slot, e->extra, e->extraCount); // the slot owns them now
            e->extraCount = 0;
        }
        if (e->flags & NMAT_FLAG_NAME)
        {
            snprintf(slot->codeName, sizeof(slot->codeName), "%s", e->codeName);
        }

        if (e->flags & NMAT_FLAG_TEX)
        {
            for (int t = 0; t < NMAT_TEX_SLOTS; t++)
            {
                if (e->tex[t].kind == NMAT_TEX_KEEP)
                    continue;
                PendingTex* grown = (PendingTex*)realloc(pending, sizeof(PendingTex) * (size_t)(pendingCount + 1));
                if (!grown)
                    break;
                pending = grown;
                pending[pendingCount].mat = mat;
                pending[pendingCount].slot = (u8)t;
                pending[pendingCount].ref = e->tex[t];
                pending[pendingCount].resolved = NULL;
                pendingCount++;
            }
        }
    }

    ApplyPendingTextures(nmbs, nmbCount, pending, pendingCount);
    free(pending);

    free(e);
    fclose(f);

    Debug_Log("NMAT: %d materials from %s", applied, fullPath);
    return applied;
}

/* ------------------------------------------------------------------------- */
/* Writing (editor only)                                                     */
/* ------------------------------------------------------------------------- */

#ifdef __EDITOR__

static void W8(FILE* f, u8 v)
{
    fputc(v, f);
}

static void W16(FILE* f, u16 v)
{
    W8(f, (u8)(v & 0xFF));
    W8(f, (u8)(v >> 8));
}

static void W32(FILE* f, u32 v)
{
    for (int i = 0; i < 4; i++)
    {
        W8(f, (u8)((v >> (8 * i)) & 0xFF));
    }
}

static void WF(FILE* f, f32 v)
{
    u32 bits;
    memcpy(&bits, &v, sizeof(bits));
    W32(f, bits);
}

static void WColor(FILE* f, nColor c)
{
    W8(f, c.r);
    W8(f, c.g);
    W8(f, c.b);
    W8(f, c.a);
}

static void Write3dsStage(FILE* f, const nTevStage* s)
{
    W8(f, s->srcA);
    W8(f, s->srcB);
    W8(f, s->srcC);
    W8(f, s->srcA_alpha);
    W8(f, s->srcB_alpha);
    W8(f, s->srcC_alpha);
    W8(f, s->modeA);
    W8(f, s->modeB);
    W8(f, s->modeC);
    W8(f, s->modeA_alpha);
    W8(f, s->modeB_alpha);
    W8(f, s->modeC_alpha);
    W8(f, s->func);
    W8(f, s->func_alpha);
    W8(f, s->scale);
    W8(f, s->scale_alpha);
    W8(f, s->saveToBuffer);
    W8(f, s->overrideConstant);
    WColor(f, s->constant);
}

static void WriteWiiStage(FILE* f, const nWiiTevStage* s)
{
    W8(f, s->texCoord);
    W8(f, s->texMap);
    W8(f, s->channel);
    for (int i = 0; i < 4; i++)
        W8(f, s->colorIn[i]);
    W8(f, s->colorOp);
    W8(f, s->colorBias);
    W8(f, s->colorScale);
    W8(f, s->colorClamp);
    W8(f, s->colorDest);
    for (int i = 0; i < 4; i++)
        W8(f, s->alphaIn[i]);
    W8(f, s->alphaOp);
    W8(f, s->alphaBias);
    W8(f, s->alphaScale);
    W8(f, s->alphaClamp);
    W8(f, s->alphaDest);
    W8(f, s->kColorSel);
    W8(f, s->kAlphaSel);
    W8(f, s->texSwap);
}

/* Where a texture came from: the first Blender material slot in the file that holds it. */
static bool FindTextureSource(Nmb** nmbs, int nmbCount, const nTex* tex, NMatTexRef* out)
{
    for (int n = 0; n < nmbCount; n++)
    {
        for (int i = 0; nmbs[n] && i < nmbs[n]->materialCount; i++)
        {
            const nMaterialSlot* slot = &nmbs[n]->materials[i];
            for (int t = 0; t < NMAT_TEX_SLOTS; t++)
                if (slot->blenderMat.textures[t] == tex)
                {
                    out->kind = NMAT_TEX_REF;
                    out->nmb = (u16)n;
                    snprintf(out->name, sizeof(out->name), "%s", slot->name);
                    out->slot = (u8)t;
                    return true;
                }
        }
    }
    return false;
}

/* The texture slots of a material as they would be saved. */
static bool GetTexRefs(Nmb** nmbs, int nmbCount, const nMaterialSlot* slot, NMatTexRef refs[NMAT_TEX_SLOTS])
{
    bool any = false;
    for (int t = 0; t < NMAT_TEX_SLOTS; t++)
    {
        memset(&refs[t], 0, sizeof(refs[t]));
        nTex* cur = slot->mat.textures[t];
        if (cur == slot->blenderMat.textures[t])
        {
            refs[t].kind = NMAT_TEX_KEEP;
        }
        else if (!cur)
        {
            refs[t].kind = NMAT_TEX_NONE;
            any = true;
        }
        else if (FindTextureSource(nmbs, nmbCount, cur, &refs[t]))
        {
            any = true;
        }
        else
        {
            refs[t].kind = NMAT_TEX_KEEP; // not from this file: cannot be saved
        }
    }
    return any;
}

/* The entry that a material would be saved as. */
static void EntryFromMaterial(Nmb** nmbs, int nmbCount, const nMaterialSlot* slot, NMatEntry* e)
{
    const nMaterial* mat = &slot->mat;
    memset(e, 0, sizeof(*e));

    e->flags = mat->nmatFlags & (u8)~(NMAT_FLAG_TEX | NMAT_FLAG_EXTRA | NMAT_FLAG_NAME);
    if (slot->codeName[0])
    {
        e->flags |= NMAT_FLAG_NAME;
        snprintf(e->codeName, sizeof(e->codeName), "%s", slot->codeName);
    }
    if (!mat->wii)
    {
        e->flags &= (u8)~NMAT_FLAG_WII;
    }
    if (GetTexRefs(nmbs, nmbCount, slot, e->tex))
    {
        e->flags |= NMAT_FLAG_TEX;
    }
    for (int x = 0; x < slot->extraCount && e->extraCount < NMAT_MAX_EXTRA; x++)
    {
        const nTex* tex = slot->extraTex[x];
        if (tex && tex->data && tex->width && tex->height)
        {
            e->extra[e->extraCount++] = slot->extraTex[x]; // borrowed: the slot keeps them
        }
    }
    if (e->extraCount > 0)
    {
        e->flags |= NMAT_FLAG_EXTRA;
    }

    e->prim = mat->colPrim;
    e->env = mat->colEnv;
    e->blendMode = mat->blendMode;
    e->cullMode = mat->cullMode;
    memcpy(e->texSegment, mat->texSegment, sizeof(e->texSegment));
    memcpy(e->texGen, mat->texGen, sizeof(e->texGen));
    for (int t = 0; t < 3; t++)
    {
        e->tc[t] = mat->texCoords[t];
        // tileX/Y are moved every frame by scroll; save only the offset within one tile.
        if (e->tc[t].scrollX != 0.0f)
            e->tc[t].tileX = fmodf(e->tc[t].tileX, 1.0f);
        if (e->tc[t].scrollY != 0.0f)
            e->tc[t].tileY = fmodf(e->tc[t].tileY, 1.0f);
    }

    e->stageCount = (mat->tevStages > NMAT_3DS_MAX_STAGES) ? NMAT_3DS_MAX_STAGES : mat->tevStages;
    memcpy(e->stages, mat->stages, sizeof(e->stages));
    e->bufferColor = mat->bufferColor;

    if (mat->wii)
    {
        e->wii = *mat->wii;
    }
}

static void WriteEntry(FILE* f, u16 n, const char* matName, const NMatEntry* e)
{
    u8 flags = e->flags;

    W16(f, n);

    size_t nameLen = strlen(matName);
    if (nameLen > 255)
    {
        nameLen = 255;
    }
    W8(f, (u8)nameLen);
    fwrite(matName, 1, nameLen, f);

    W8(f, flags);

    if (flags & NMAT_FLAG_COMMON)
    {
        WColor(f, e->prim);
        WColor(f, e->env);
        W8(f, e->blendMode);
        for (int t = 0; t < 3; t++)
        {
            const TexCoord* tc = &e->tc[t];
            WF(f, tc->scaleX);
            WF(f, tc->scaleY);
            WF(f, tc->tileX);
            WF(f, tc->tileY);
            WF(f, tc->scrollX);
            WF(f, tc->scrollY);
        }
        W8(f, e->cullMode);
        for (int t = 0; t < 3; t++)
        {
            W8(f, e->texSegment[t]);
        }
        for (int t = 0; t < 3; t++)
        {
            W8(f, e->texGen[t]);
        }
    }

    if (flags & NMAT_FLAG_3DS)
    {
        W8(f, e->stageCount);
        for (int i = 0; i < e->stageCount; i++)
        {
            Write3dsStage(f, &e->stages[i]);
        }
        WColor(f, e->bufferColor);
    }

    if (flags & NMAT_FLAG_WII)
    {
        const nWiiMaterial* w = &e->wii;
        u8 count = (w->stageCount > NMAT_WII_MAX_STAGES) ? NMAT_WII_MAX_STAGES : w->stageCount;
        W8(f, count);
        for (int k = 0; k < NMAT_WII_KCOLORS; k++)
            WColor(f, w->kColors[k]);
        for (int r = 0; r < NMAT_WII_TEVREGS; r++)
            WColor(f, w->tevRegs[r]);
        for (int k = 0; k < NMAT_WII_KCOLORS; k++)
            W8(f, w->kLink[k]);
        for (int r = 0; r < NMAT_WII_TEVREGS; r++)
            W8(f, w->regLink[r]);
        for (int i = 0; i < count; i++)
        {
            WriteWiiStage(f, &w->stages[i]);
        }
    }

    if (flags & NMAT_FLAG_TEX)
    {
        for (int t = 0; t < NMAT_TEX_SLOTS; t++)
        {
            const NMatTexRef* r = &e->tex[t];
            W8(f, r->kind);
            if (r->kind == NMAT_TEX_REF)
            {
                W16(f, r->nmb);
                size_t len = strlen(r->name);
                W8(f, (u8)len);
                fwrite(r->name, 1, len, f);
                W8(f, r->slot);
            }
        }
    }

    if (flags & NMAT_FLAG_EXTRA)
    {
        W8(f, e->extraCount);
        for (int i = 0; i < e->extraCount; i++)
        {
            const nTex* tex = e->extra[i];
            u32 size = (u32)tex->width * (u32)tex->height * 4u;
            W8(f, 1);
            W16(f, tex->width);
            W16(f, tex->height);
            W8(f, tex->repeatX);
            W8(f, tex->repeatY);
            W8(f, tex->blendMode);
            W32(f, size);
            fwrite(tex->data, 1, size, f);
        }
    }

    if (flags & NMAT_FLAG_NAME)
    {
        size_t len = strlen(e->codeName);
        W8(f, (u8)len);
        fwrite(e->codeName, 1, len, f);
    }
}

static bool EntryHasData(Nmb** nmbs, int nmbCount, const nMaterialSlot* slot)
{
    const nMaterial* mat = &slot->mat;
    u8 flags = mat->nmatFlags & (u8)~(NMAT_FLAG_TEX | NMAT_FLAG_EXTRA | NMAT_FLAG_NAME);
    if (!mat->wii)
    {
        flags &= (u8)~NMAT_FLAG_WII;
    }
    NMatTexRef refs[NMAT_TEX_SLOTS];
    return flags != 0 || slot->extraCount > 0 || slot->codeName[0] != '\0' || GetTexRefs(nmbs, nmbCount, slot, refs);
}

/* An entry of the old file that matches no material of the asset any more
 * (renamed or removed in Blender). It is written back as it was, so a new export
 * from Blender never throws an edit away: rename the material back and it applies again. */
typedef struct
{
    u16 n;
    char name[256];
    NMatEntry* e;
} KeptEntry;

static int ReadUnmatchedEntries(const char* fullPath, Nmb** nmbs, int nmbCount, KeptEntry** out)
{
    *out = NULL;
    FILE* f = fopen(fullPath, "rb");
    if (!f)
    {
        return 0;
    }

    char magic[4];
    u32 version = 0;
    u32 count = 0;
    if (!ReadExact(f, magic, 1, 4) || memcmp(magic, "NMAT", 4) != 0)
    {
        fclose(f);
        return 0;
    }
    version = ReadU32(f);
    count = ReadU32(f);
    if (version < 1 || version > NMAT_VERSION)
    {
        fclose(f);
        return 0;
    }

    int kept = 0;
    for (u32 i = 0; i < count; i++)
    {
        KeptEntry k;
        memset(&k, 0, sizeof(k));
        if (!ReadEntryKey(f, version, &k.n, k.name))
            break;

        k.e = (NMatEntry*)calloc(1, sizeof(NMatEntry));
        if (!k.e)
            break;
        k.e->flags = ReadU8(f);
        ReadEntryBody(f, k.e, version);
        if (feof(f) || ferror(f) || k.e->broken)
        {
            FreeEntryExtras(k.e);
            free(k.e);
            break;
        }

        if (FindEntrySlot(nmbs, nmbCount, k.n, k.name))
        {
            FreeEntryExtras(k.e);
            free(k.e); // still matches: the material in memory is what gets saved
            continue;
        }

        bool dup = false; // old files had one entry per submesh: keep one per name
        for (int j = 0; j < kept && !dup; j++)
            dup = ((*out)[j].n == k.n && strcmp((*out)[j].name, k.name) == 0);
        if (dup)
        {
            FreeEntryExtras(k.e);
            free(k.e);
            continue;
        }

        KeptEntry* grown = (KeptEntry*)realloc(*out, sizeof(KeptEntry) * (size_t)(kept + 1));
        if (!grown)
        {
            FreeEntryExtras(k.e);
            free(k.e);
            break;
        }
        *out = grown;
        (*out)[kept++] = k;
    }

    fclose(f);
    return kept;
}

int NMat_SaveFile(const char* fullPath, Nmb** nmbs, int nmbCount)
{
    u32 count = 0;

    for (int n = 0; n < nmbCount; n++)
    {
        for (int i = 0; nmbs[n] && i < nmbs[n]->materialCount; i++)
        {
            if (EntryHasData(nmbs, nmbCount, &nmbs[n]->materials[i]))
                count++;
        }
    }

    KeptEntry* kept = NULL;
    int keptCount = ReadUnmatchedEntries(fullPath, nmbs, nmbCount, &kept);
    count += (u32)keptCount;

    if (count == 0)
    {
        remove(fullPath); // no overrides left: the game uses the Blender material again
        return 0;
    }

    NMatEntry* e = (NMatEntry*)malloc(sizeof(NMatEntry));

    // Write to a temp file first so that a failure does not destroy the old file.
    char tmpPath[600];
    snprintf(tmpPath, sizeof(tmpPath), "%s.tmp", fullPath);

    FILE* f = e ? fopen(tmpPath, "wb") : NULL;
    if (!f)
    {
        for (int i = 0; i < keptCount; i++)
        {
            FreeEntryExtras(kept[i].e);
            free(kept[i].e);
        }
        free(kept);
        free(e);
        return -1;
    }

    fwrite("NMAT", 1, 4, f);
    W32(f, NMAT_VERSION);
    W32(f, count);

    for (int n = 0; n < nmbCount; n++)
    {
        for (int i = 0; nmbs[n] && i < nmbs[n]->materialCount; i++)
        {
            const nMaterialSlot* slot = &nmbs[n]->materials[i];
            if (EntryHasData(nmbs, nmbCount, slot))
            {
                EntryFromMaterial(nmbs, nmbCount, slot, e);
                WriteEntry(f, (u16)n, slot->name, e);
            }
        }
    }

    for (int i = 0; i < keptCount; i++)
    {
        WriteEntry(f, kept[i].n, kept[i].name, kept[i].e);
        FreeEntryExtras(kept[i].e);
        free(kept[i].e);
    }
    free(kept);
    free(e);

    bool ok = !ferror(f);
    ok &= (fclose(f) == 0);

    if (!ok || rename(tmpPath, fullPath) != 0)
    {
        remove(tmpPath);
        return -1;
    }

    if (keptCount > 0)
    {
        Debug_Log("NMAT: kept %d entries whose material is not in the asset now (%s)", keptCount, fullPath);
    }
    return (int)count;
}

#endif
