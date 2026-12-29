#include "postfx.h"
#include <string.h>

// 3DS combiner values (all platforms read them; nwii.h/n3ds.h have the enums)
#define FX_SRC_TEXTURE0 0x03
#define FX_SRC_CONSTANT 0x0E
#define FX_SRC_PREVIOUS 0x0F
#define FX_FUNC_REPLACE 0x00
#define FX_FUNC_MODULATE 0x01
#define FX_FUNC_INTERPOLATE 0x04 // A * C + B * (1 - C)
#define FX_FUNC_MULTIPLY_ADD 0x08 // A * B + C
#define FX_FUNC_ADD 0x02          // A + B
#define FX_FUNC_SUBTRACT 0x05     // A - B
#define FX_SCALE_2 0x01           // GPU_TEVSCALE_2
#define FX_SCALE_4 0x02           // GPU_TEVSCALE_4
#define FX_OP_RGB 0x00
#define FX_OP_R 0x04
#define FX_OP_G 0x08
#define FX_OP_B 0x0C

static nMaterial* sActive = NULL;

void PostFx_Set(nMaterial* mat)
{
    sActive = mat;
}

void PostFx_Off(void)
{
    sActive = NULL;
}

nMaterial* PostFx_Get(void)
{
    return sActive;
}

/* ---------------------------------------------------------------- grayscale */

static nMaterial sGray;
static nWiiMaterial sGrayWii;
static bool sGrayBuilt = false;

static void FxStage(nTevStage* s, u8 a, u8 opA, u8 b, u8 c, u8 func, u8 gray)
{
    memset(s, 0, sizeof(*s));
    s->srcA = a;
    s->modeA = opA;
    s->srcB = b;
    s->srcC = c;
    s->func = func;
    s->srcA_alpha = FX_SRC_CONSTANT; // alpha: 1
    s->func_alpha = FX_FUNC_REPLACE;
    s->constant = (nColor){ gray, gray, gray, 255 };
    // scale 0 = GPU_TEVSCALE_1 (memset)
}

static void WiiStage(nWiiTevStage* s, u8 texSwap, u8 a, u8 b, u8 c, u8 d, u8 kColor)
{
    memset(s, 0, sizeof(*s));
    s->texCoord = 0;
    s->texMap = 0;
    s->channel = NWII_CHAN_VERTEX;
    s->texSwap = texSwap;
    s->colorIn[0] = a;
    s->colorIn[1] = b;
    s->colorIn[2] = c;
    s->colorIn[3] = d;
    s->colorOp = NWII_TEV_ADD;
    s->colorBias = NWII_TB_ZERO;
    s->colorScale = NWII_CS_SCALE_1;
    s->colorClamp = 1;
    s->colorDest = NWII_TEVPREV;
    s->alphaIn[0] = NWII_CA_ZERO;
    s->alphaIn[1] = NWII_CA_ZERO;
    s->alphaIn[2] = NWII_CA_ZERO;
    s->alphaIn[3] = NWII_CA_KONST; // 1
    s->alphaOp = NWII_TEV_ADD;
    s->alphaBias = NWII_TB_ZERO;
    s->alphaScale = NWII_CS_SCALE_1;
    s->alphaClamp = 1;
    s->alphaDest = NWII_TEVPREV;
    s->kColorSel = NWII_KCSEL_K(kColor);
    s->kAlphaSel = NWII_KSEL_1;
}

static void Gray_Build(void)
{
    memset(&sGray, 0, sizeof(sGray));
    sGray.tevStages = 4;
    sGray.blendMode = BLEND_MODE_OPAQUE;
    // 0.30 R, + 0.59 G, + 0.11 B (77 + 150 + 28 = 255), then mixed with the picture
    FxStage(&sGray.stages[0], FX_SRC_TEXTURE0, FX_OP_R, FX_SRC_CONSTANT, 0, FX_FUNC_MODULATE, 77);
    FxStage(&sGray.stages[1], FX_SRC_TEXTURE0, FX_OP_G, FX_SRC_CONSTANT, FX_SRC_PREVIOUS, FX_FUNC_MULTIPLY_ADD, 150);
    FxStage(&sGray.stages[2], FX_SRC_TEXTURE0, FX_OP_B, FX_SRC_CONSTANT, FX_SRC_PREVIOUS, FX_FUNC_MULTIPLY_ADD, 28);
    FxStage(&sGray.stages[3], FX_SRC_PREVIOUS, FX_OP_RGB, FX_SRC_TEXTURE0, FX_SRC_CONSTANT, FX_FUNC_INTERPOLATE, 255);
    for (int i = 0; i < 3; i++)
    {
        sGray.texCoords[i].scaleX = sGray.texCoords[i].scaleY = 1.0f;
    }

    // the Wii: a swap table puts R, G or B in TEXA; GX's lerp is a*(1-c) + b*c
    memset(&sGrayWii, 0, sizeof(sGrayWii));
    sGrayWii.stageCount = 4;
    sGrayWii.kColors[0] = (nColor){ 77, 77, 77, 255 };
    sGrayWii.kColors[1] = (nColor){ 150, 150, 150, 255 };
    sGrayWii.kColors[2] = (nColor){ 28, 28, 28, 255 };
    sGrayWii.kColors[3] = (nColor){ 255, 255, 255, 255 };
    WiiStage(&sGrayWii.stages[0], NWII_TEXSWAP_A_RED, NWII_CC_ZERO, NWII_CC_TEXA, NWII_CC_KONST, NWII_CC_ZERO, 0);
    WiiStage(&sGrayWii.stages[1], NWII_TEXSWAP_A_GREEN, NWII_CC_ZERO, NWII_CC_TEXA, NWII_CC_KONST, NWII_CC_CPREV, 1);
    WiiStage(&sGrayWii.stages[2], NWII_TEXSWAP_A_BLUE, NWII_CC_ZERO, NWII_CC_TEXA, NWII_CC_KONST, NWII_CC_CPREV, 2);
    WiiStage(&sGrayWii.stages[3], NWII_TEXSWAP_RGBA, NWII_CC_TEXC, NWII_CC_CPREV, NWII_CC_KONST, NWII_CC_ZERO, 3);
    sGray.wii = &sGrayWii;

    sGrayBuilt = true;
}

nMaterial* PostFx_GrayscaleMaterial(void)
{
    if (!sGrayBuilt)
    {
        Gray_Build();
    }
    return &sGray;
}

void PostFx_Grayscale(f32 amount)
{
    nMaterial* m = PostFx_GrayscaleMaterial();
    amount = amount < 0.0f ? 0.0f : (amount > 1.0f ? 1.0f : amount);
    u8 k = (u8)(amount * 255.0f + 0.5f);
    m->stages[3].constant = (nColor){ k, k, k, 255 };
    sGrayWii.kColors[3] = (nColor){ k, k, k, 255 };
    PostFx_Set(amount > 0.0f ? m : NULL);
}

/* ---------------------------------------------------------------- bloom */

static bool sBloom = false;
static f32 sBloomThreshold = 0.6f;
static f32 sBloomIntensity = 1.0f;

static nMaterial sCopy;      // texture 0 as it is
static nMaterial sThreshold; // (texture 0 - threshold) * 2 or 4: only the bright part
static nWiiMaterial sThresholdWii;
static nMaterial sAdd;       // texture 0 * strength (drawn ONE + ONE)
static bool sBloomBuilt = false;

static void FxMatInit(nMaterial* m)
{
    memset(m, 0, sizeof(*m));
    m->blendMode = BLEND_MODE_OPAQUE;
    for (int i = 0; i < 3; i++)
    {
        m->texCoords[i].scaleX = m->texCoords[i].scaleY = 1.0f;
    }
}

static void Bloom_Build(void)
{
    FxMatInit(&sCopy);
    sCopy.tevStages = 1;
    FxStage(&sCopy.stages[0], FX_SRC_TEXTURE0, FX_OP_RGB, 0, 0, FX_FUNC_REPLACE, 255);

    FxMatInit(&sThreshold);
    sThreshold.tevStages = 1;
    FxStage(&sThreshold.stages[0], FX_SRC_TEXTURE0, FX_OP_RGB, FX_SRC_CONSTANT, 0, FX_FUNC_SUBTRACT, 0);

    // the Wii has no subtract in the 3DS translation: d - lerp(a, b, c) = TEXC - KONST
    memset(&sThresholdWii, 0, sizeof(sThresholdWii));
    sThresholdWii.stageCount = 1;
    WiiStage(&sThresholdWii.stages[0], NWII_TEXSWAP_RGBA, NWII_CC_KONST, NWII_CC_ZERO, NWII_CC_ZERO, NWII_CC_TEXC, 0);
    sThresholdWii.stages[0].colorOp = NWII_TEV_SUB;
    sThreshold.wii = &sThresholdWii;

    FxMatInit(&sAdd);
    sAdd.tevStages = 1;
    FxStage(&sAdd.stages[0], FX_SRC_TEXTURE0, FX_OP_RGB, FX_SRC_CONSTANT, 0, FX_FUNC_MODULATE, 255);

    sBloomBuilt = true;
}

static void Bloom_Apply(void)
{
    if (!sBloomBuilt)
    {
        Bloom_Build();
    }
    f32 t = sBloomThreshold < 0.0f ? 0.0f : (sBloomThreshold > 0.95f ? 0.95f : sBloomThreshold);
    u8 k = (u8)(t * 255.0f + 0.5f);
    // what is left over the threshold, stretched so the brightest is near full
    u8 scale = (t >= 0.5f) ? FX_SCALE_4 : FX_SCALE_2;
    sThreshold.stages[0].constant = (nColor){ k, k, k, 255 };
    sThreshold.stages[0].scale = scale;
    sThresholdWii.kColors[0] = (nColor){ k, k, k, 255 };
    sThresholdWii.stages[0].colorScale = (scale == FX_SCALE_4) ? NWII_CS_SCALE_4 : NWII_CS_SCALE_2;

    // three layers are added: each a third of the strength, x2 above 1
    f32 per = sBloomIntensity / 3.0f;
    u8 addScale = 0;
    if (per > 0.5f)
    {
        per *= 0.5f;
        addScale = FX_SCALE_2;
    }
    per = per > 1.0f ? 1.0f : per;
    u8 a = (u8)(per * 255.0f + 0.5f);
    sAdd.stages[0].constant = (nColor){ a, a, a, 255 };
    sAdd.stages[0].scale = addScale;
}

/* Two layers: the scene's env (PostFx_EnvBloom, every frame from the env) and
 * the game's code over it (PostFx_Bloom / PostFx_BloomOff until PostFx_BloomRelease). */
static bool sEnvOn = false;
static f32 sEnvThreshold = 0.6f, sEnvIntensity = 1.0f;
static bool sOverride = false;
static bool sOverrideOn = false;
static f32 sOverrideThreshold = 0.6f, sOverrideIntensity = 1.0f;

static void Bloom_Resolve(void)
{
    bool on = sOverride ? sOverrideOn : sEnvOn;
    f32 threshold = sOverride ? sOverrideThreshold : sEnvThreshold;
    f32 intensity = sOverride ? sOverrideIntensity : sEnvIntensity;
    intensity = intensity < 0.0f ? 0.0f : (intensity > 2.0f ? 2.0f : intensity);
    on = on && intensity > 0.0f;
    if (on && (!sBloom || threshold != sBloomThreshold || intensity != sBloomIntensity))
    {
        sBloomThreshold = threshold;
        sBloomIntensity = intensity;
        Bloom_Apply();
    }
    sBloom = on;
}

void PostFx_Bloom(f32 threshold, f32 intensity)
{
    sOverride = true;
    sOverrideOn = true;
    sOverrideThreshold = threshold;
    sOverrideIntensity = intensity;
    Bloom_Resolve();
}

void PostFx_BloomOff(void)
{
    sOverride = true;
    sOverrideOn = false;
    Bloom_Resolve();
}

void PostFx_BloomRelease(void)
{
    sOverride = false;
    Bloom_Resolve();
}

void PostFx_EnvBloom(bool on, f32 threshold, f32 intensity)
{
    sEnvOn = on;
    sEnvThreshold = threshold;
    sEnvIntensity = intensity;
    Bloom_Resolve();
}

bool PostFx_BloomOn(void)
{
    return sBloom;
}

/* ---------------------------------------------------------------- color grade */

/* Six stages (the most the 3DS has), every value clamped to 0..1 after each:
 *   0-2  luma * L                  (L = 1 - s, or (s - 1) / s above 1)
 *   3    s <= 1: tex * s + that    = y, the saturated picture
 *        s >  1: tex - that        = y / s (s comes back in M below)
 *   4/5  c >  1: (that - k) * M    k = 0.5 (c - 1) / c / s', M = tint * bright * c * s'
 *        c <= 1: that * M + 0.5 (1 - c)
 * so contrast turns around mid gray, and what a clamp cuts would be cut at the
 * end anyway (the steps only grow). M above 1 uses the stage's x2 / x4. */
static nMaterial sGrade;
static nWiiMaterial sGradeWii;
static bool sGradeBuilt = false;
static bool sGrade_ = false; // on now (after the env and the code are resolved)

static void GradeSet(nTevStage* s, u8 a, u8 b, u8 c, u8 func)
{
    FxStage(s, a, FX_OP_RGB, b, c, func, 255);
}

static f32 Clamp(f32 v, f32 lo, f32 hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static u8 ToU8(f32 v)
{
    return (u8)(Clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

static void Grade_Apply(nColor tint, f32 contrast, f32 saturation, f32 brightness)
{
    f32 c = Clamp(contrast, 0.0f, 2.0f);
    f32 s = Clamp(saturation, 0.0f, 2.0f);
    f32 b = Clamp(brightness, 0.0f, 2.0f);
    f32 sMul = s > 1.0f ? s : 1.0f;
    f32 L = s <= 1.0f ? 1.0f - s : (s - 1.0f) / s;
    u8 w[3] = { ToU8(L * 77.0f / 255.0f), ToU8(L * 150.0f / 255.0f), ToU8(L * 28.0f / 255.0f) };

    f32 m[3] = { tint.r / 255.0f * b * c * sMul, tint.g / 255.0f * b * c * sMul, tint.b / 255.0f * b * c * sMul };
    f32 mMax = m[0] > m[1] ? m[0] : m[1];
    mMax = mMax > m[2] ? mMax : m[2];
    if (mMax > 4.0f)
    {
        // past what x4 reaches: all three down alike, so the tint keeps its hue
        for (int i = 0; i < 3; i++)
        {
            m[i] *= 4.0f / mMax;
        }
        mMax = 4.0f;
    }
    u8 scale = 0;
    f32 div = 1.0f;
    if (mMax > 2.0f)
    {
        scale = FX_SCALE_4;
        div = 4.0f;
    }
    else if (mMax > 1.0f)
    {
        scale = FX_SCALE_2;
        div = 2.0f;
    }
    nColor mk = { ToU8(m[0] / div), ToU8(m[1] / div), ToU8(m[2] / div), 255 };
    u8 kSub = ToU8(c > 1.0f ? 0.5f * (c - 1.0f) / c / sMul : 0.0f);
    u8 kAdd = ToU8(c <= 1.0f ? 0.5f * (1.0f - c) : 0.0f);
    u8 kSat = ToU8(s);
    u8 wiiScale = scale == FX_SCALE_4 ? NWII_CS_SCALE_4 : (scale == FX_SCALE_2 ? NWII_CS_SCALE_2 : NWII_CS_SCALE_1);

    /* 3DS and PC */
    memset(&sGrade, 0, sizeof(sGrade));
    sGrade.tevStages = 6;
    sGrade.blendMode = BLEND_MODE_OPAQUE;
    for (int i = 0; i < 3; i++)
    {
        sGrade.texCoords[i].scaleX = sGrade.texCoords[i].scaleY = 1.0f;
    }
    nTevStage* st = sGrade.stages;
    FxStage(&st[0], FX_SRC_TEXTURE0, FX_OP_R, FX_SRC_CONSTANT, 0, FX_FUNC_MODULATE, w[0]);
    FxStage(&st[1], FX_SRC_TEXTURE0, FX_OP_G, FX_SRC_CONSTANT, FX_SRC_PREVIOUS, FX_FUNC_MULTIPLY_ADD, w[1]);
    FxStage(&st[2], FX_SRC_TEXTURE0, FX_OP_B, FX_SRC_CONSTANT, FX_SRC_PREVIOUS, FX_FUNC_MULTIPLY_ADD, w[2]);
    if (s <= 1.0f)
    {
        GradeSet(&st[3], FX_SRC_TEXTURE0, FX_SRC_CONSTANT, FX_SRC_PREVIOUS, FX_FUNC_MULTIPLY_ADD);
        st[3].constant = (nColor){ kSat, kSat, kSat, 255 };
    }
    else
    {
        GradeSet(&st[3], FX_SRC_TEXTURE0, FX_SRC_PREVIOUS, 0, FX_FUNC_SUBTRACT);
    }
    int mulStage = c > 1.0f ? 5 : 4;
    int kStage = c > 1.0f ? 4 : 5;
    GradeSet(&st[mulStage], FX_SRC_PREVIOUS, FX_SRC_CONSTANT, 0, FX_FUNC_MODULATE);
    st[mulStage].constant = mk;
    st[mulStage].scale = scale;
    GradeSet(&st[kStage], FX_SRC_PREVIOUS, FX_SRC_CONSTANT, 0, c > 1.0f ? FX_FUNC_SUBTRACT : FX_FUNC_ADD);
    u8 k = c > 1.0f ? kSub : kAdd;
    st[kStage].constant = (nColor){ k, k, k, 255 };

    /* the Wii: K0 = the luma weights and s, K1 = k, K2 = M. GX: d +/- lerp(a, b, c) */
    memset(&sGradeWii, 0, sizeof(sGradeWii));
    sGradeWii.stageCount = 6;
    for (int i = 0; i < NMAT_WII_KCOLORS; i++)
    {
        sGradeWii.kColors[i] = (nColor){ 255, 255, 255, 255 };
    }
    sGradeWii.kColors[0] = (nColor){ w[0], w[1], w[2], kSat };
    sGradeWii.kColors[1] = (nColor){ k, k, k, 255 };
    sGradeWii.kColors[2] = mk;
    nWiiTevStage* ws = sGradeWii.stages;
    WiiStage(&ws[0], NWII_TEXSWAP_A_RED, NWII_CC_ZERO, NWII_CC_TEXA, NWII_CC_KONST, NWII_CC_ZERO, 0);
    ws[0].kColorSel = NWII_KSEL_K_R(0);
    WiiStage(&ws[1], NWII_TEXSWAP_A_GREEN, NWII_CC_ZERO, NWII_CC_TEXA, NWII_CC_KONST, NWII_CC_CPREV, 0);
    ws[1].kColorSel = NWII_KSEL_K_G(0);
    WiiStage(&ws[2], NWII_TEXSWAP_A_BLUE, NWII_CC_ZERO, NWII_CC_TEXA, NWII_CC_KONST, NWII_CC_CPREV, 0);
    ws[2].kColorSel = NWII_KSEL_K_B(0);
    if (s <= 1.0f)
    {
        WiiStage(&ws[3], NWII_TEXSWAP_RGBA, NWII_CC_ZERO, NWII_CC_TEXC, NWII_CC_KONST, NWII_CC_CPREV, 0);
        ws[3].kColorSel = NWII_KSEL_K_A(0);
    }
    else
    {
        WiiStage(&ws[3], NWII_TEXSWAP_RGBA, NWII_CC_CPREV, NWII_CC_ZERO, NWII_CC_ZERO, NWII_CC_TEXC, 0);
        ws[3].colorOp = NWII_TEV_SUB;
    }
    WiiStage(&ws[mulStage], NWII_TEXSWAP_RGBA, NWII_CC_ZERO, NWII_CC_CPREV, NWII_CC_KONST, NWII_CC_ZERO, 2);
    ws[mulStage].colorScale = wiiScale;
    WiiStage(&ws[kStage], NWII_TEXSWAP_RGBA, NWII_CC_KONST, NWII_CC_ZERO, NWII_CC_ZERO, NWII_CC_CPREV, 1);
    ws[kStage].colorOp = c > 1.0f ? NWII_TEV_SUB : NWII_TEV_ADD;
    sGrade.wii = &sGradeWii;

    sGradeBuilt = true;
}

/* Two layers again: the env's, and the game's code over it. */
typedef struct
{
    bool on;
    nColor tint;
    f32 contrast, saturation, brightness;
} Grade;

static Grade sGradeEnv = { false, { 255, 255, 255, 255 }, 1.0f, 1.0f, 1.0f };
static Grade sGradeCode = { false, { 255, 255, 255, 255 }, 1.0f, 1.0f, 1.0f };
static bool sGradeOverride = false;
static Grade sGradeNow = { false, { 0, 0, 0, 0 }, -1.0f, -1.0f, -1.0f };

static void Grade_Resolve(void)
{
    const Grade* g = sGradeOverride ? &sGradeCode : &sGradeEnv;
    bool neutral = g->tint.r == 255 && g->tint.g == 255 && g->tint.b == 255 && g->contrast == 1.0f &&
                   g->saturation == 1.0f && g->brightness == 1.0f;
    bool on = g->on && !neutral;
    if (on && (!sGradeBuilt || g->tint.r != sGradeNow.tint.r || g->tint.g != sGradeNow.tint.g ||
               g->tint.b != sGradeNow.tint.b || g->contrast != sGradeNow.contrast ||
               g->saturation != sGradeNow.saturation || g->brightness != sGradeNow.brightness))
    {
        Grade_Apply(g->tint, g->contrast, g->saturation, g->brightness);
        sGradeNow = *g;
    }
    sGrade_ = on;
}

void PostFx_ColorGrade(nColor tint, f32 contrast, f32 saturation, f32 brightness)
{
    sGradeOverride = true;
    sGradeCode = (Grade){ true, tint, contrast, saturation, brightness };
    Grade_Resolve();
}

void PostFx_ColorGradeOff(void)
{
    sGradeOverride = true;
    sGradeCode.on = false;
    Grade_Resolve();
}

void PostFx_ColorGradeRelease(void)
{
    sGradeOverride = false;
    Grade_Resolve();
}

void PostFx_EnvColorGrade(bool on, nColor tint, f32 contrast, f32 saturation, f32 brightness)
{
    sGradeEnv = (Grade){ on, tint, contrast, saturation, brightness };
    Grade_Resolve();
}

bool PostFx_ColorGradeOn(void)
{
    return sGrade_;
}

nMaterial* PostFx_ColorGradeMaterial(void)
{
    return sGrade_ ? &sGrade : NULL;
}

bool PostFx_Active(void)
{
    return sActive != NULL || sBloom || sGrade_;
}

void PostFx_Compose(nTex* scene)
{
    if (!sBloomBuilt)
    {
        Bloom_Build();
    }

    if (sBloom)
    {
        // the bright part at half size, then smaller and softer (bilinear halving)
        Platform_Pfx_Pass(scene, 1, &sThreshold);
        for (int l = 2; l <= POSTFX_LEVELS; l++)
        {
            Platform_Pfx_Pass(Platform_Pfx_Level(l - 1), l, &sCopy);
        }
    }

    // an effect from PostFx_Set takes the grade's place (one pass over the picture)
    nMaterial* pass = sActive ? sActive : (sGrade_ ? &sGrade : &sCopy);
    Platform_Pfx_Screen(scene, pass, false);

    if (sBloom)
    {
        /* the smaller levels added into the bigger ones while they are small,
         * then one of them over the screen (not one each: on the 3DS and the
         * Wii a full-screen draw is what bloom costs) */
        for (int l = POSTFX_LEVELS; l >= 3; l--)
        {
            Platform_Pfx_AddInto(l - 1, Platform_Pfx_Level(l), &sCopy);
        }
        Platform_Pfx_Screen(Platform_Pfx_Level(2), &sAdd, true);
    }
}
