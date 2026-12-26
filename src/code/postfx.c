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

#define FX_FUNC_SUBTRACT 0x05 // A - B
#define FX_SCALE_2 0x01        // GPU_TEVSCALE_2
#define FX_SCALE_4 0x02        // GPU_TEVSCALE_4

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

bool PostFx_Active(void)
{
    return sActive != NULL || sBloom;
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

    Platform_Pfx_Screen(scene, sActive ? sActive : &sCopy, false);

    if (sBloom)
    {
        for (int l = 2; l <= POSTFX_LEVELS; l++)
        {
            Platform_Pfx_Screen(Platform_Pfx_Level(l), &sAdd, true);
        }
    }
}
