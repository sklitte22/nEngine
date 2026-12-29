#version 330 core

// Wii preview in the editor: a GLSL copy of GX TEV (Flipper/Hollywood).
// The uniforms are filled from nWiiMaterial in ComputeWiiMaterial (pc_gfx.c).
//
// Per stage, color and alpha separately:
//   ADD/SUB:  out = (d +/- (a * (1 - c) + b * c) + bias) * scale
//   COMP_*:   out = d + (compare(a, b) ? c : 0)
// The result goes to the stage's dest register (PREV, C0, C1, C2).
// The final color is PREV after the last stage.

in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragNormal;
in vec3 fragPosition;
in vec2 fragSphere;

out vec4 finalColor;

uniform float alphaCutoff; // pixels with less alpha are dropped (no color, no depth); -1 = off

// Distance fog (fog.c): linear from fogRange.x to fogRange.y along the view direction.
uniform int fogOn;
uniform vec3 fogColor;
uniform vec2 fogRange;
uniform vec3 fogEye;
uniform vec3 fogDir;

vec4 ApplyFog(vec4 c)
{
    if (fogOn == 0)
        return c;
    float d = dot(fragPosition - fogEye, fogDir);
    float f = clamp((d - fogRange.x) / max(fogRange.y - fogRange.x, 0.01), 0.0, 1.0);
    return vec4(mix(c.rgb, fogColor, f), c.a);
}

uniform sampler2D texture0;
uniform sampler2D texture1;
uniform sampler2D texture2;

uniform vec2 textureScale[3];
uniform vec2 textureScroll[3];
uniform int textureGen[3]; // MAT_TEXGEN_*

#define MAX_WII_STAGES 16

uniform int wiiStageCount;
uniform ivec4 wColorIn[MAX_WII_STAGES]; // a, b, c, d (GX_CC_*)
uniform ivec4 wAlphaIn[MAX_WII_STAGES]; // a, b, c, d (GX_CA_*)
uniform ivec4 wColorOp[MAX_WII_STAGES]; // op, bias, scale, clamp
uniform ivec4 wAlphaOp[MAX_WII_STAGES]; // op, bias, scale, clamp
uniform ivec4 wOrder[MAX_WII_STAGES];   // texCoord, texMap, channel (-1 = null), texSwap (TEXA from 0 A, 1 R, 2 G, 3 B)
uniform ivec4 wDest[MAX_WII_STAGES];    // colorDest, alphaDest, kColorSel, kAlphaSel
uniform vec4 wKColor[4];
uniform vec4 wTevReg[3];

// Lighting: the same as nengine_material.fs (set by Engine_DrawLights).
#define MAX_LIGHTS 8
uniform vec3 ambientColor;
uniform vec3 lightDirs[MAX_LIGHTS];
uniform vec3 lightPositions[MAX_LIGHTS];
uniform vec3 lightColors[MAX_LIGHTS];
uniform int  lightTypes[MAX_LIGHTS];
uniform float lightRadii[MAX_LIGHTS];

vec3 ComputeLighting(vec3 worldPos, vec3 worldNormal)
{
    vec3 N = normalize(worldNormal);
    vec3 totalLight = ambientColor;

    for (int i = 0; i < MAX_LIGHTS; i++)
    {
        float intensity = dot(lightColors[i], vec3(1.0));
        if (intensity <= 0.00001)
        {
            continue;
        }

        if (lightTypes[i] == 0)
        {
            vec3 L = normalize(-lightDirs[i]);
            totalLight += lightColors[i] * max(dot(N, L), 0.0);
        }
        else if (lightTypes[i] == 1)
        {
            vec3 toLight = lightPositions[i] - worldPos;
            float dist = length(toLight);
            float radius = max(lightRadii[i], 0.0001);

            if (dist < radius)
            {
                vec3 L = toLight / max(dist, 0.0001);
                float att = clamp(1.0 - (dist / radius), 0.0, 1.0);
                totalLight += lightColors[i] * max(dot(N, L), 0.0) * att * att;
            }
        }
    }

    return clamp(totalLight, 0.0, 1.0); // GX_DF_CLAMP
}

vec2 GetTexCoord(int index)
{
    int i = clamp(index, 0, 2);
    if (textureGen[i] == 1) // sphere: scaled around the middle
    {
        return (fragSphere - 0.5) * textureScale[i] + 0.5 + textureScroll[i];
    }
    return fragTexCoord * textureScale[i] + textureScroll[i];
}

vec4 SampleTexMap(int texMap, int texCoord)
{
    vec2 uv = GetTexCoord(texCoord < 0 ? 0 : texCoord);
    if (texMap == 0) return texture(texture0, uv);
    if (texMap == 1) return texture(texture1, uv);
    if (texMap == 2) return texture(texture2, uv);
    return vec4(0.0);
}

vec4 GetRaster(int channel)
{
    if (channel == 0) return fragColor;                                         // GX_COLOR0A0
    if (channel == 1) return vec4(ComputeLighting(fragPosition, fragNormal), 1.0); // GX_COLOR1A1
    return vec4(0.0);                                                           // GX_COLORNULL
}

float KFraction(int sel)
{
    return float(8 - sel) / 8.0; // 0 = 1, 1 = 7/8, ... 7 = 1/8
}

vec3 GetKonstColor(int sel)
{
    if (sel <= 0x07) return vec3(KFraction(sel));
    if (sel >= 0x0C && sel <= 0x0F) return wKColor[sel - 0x0C].rgb;
    if (sel >= 0x10 && sel <= 0x13) return vec3(wKColor[sel - 0x10].r);
    if (sel >= 0x14 && sel <= 0x17) return vec3(wKColor[sel - 0x14].g);
    if (sel >= 0x18 && sel <= 0x1B) return vec3(wKColor[sel - 0x18].b);
    if (sel >= 0x1C && sel <= 0x1F) return vec3(wKColor[sel - 0x1C].a);
    return vec3(1.0);
}

float GetKonstAlpha(int sel)
{
    if (sel <= 0x07) return KFraction(sel);
    if (sel >= 0x10 && sel <= 0x13) return wKColor[sel - 0x10].r;
    if (sel >= 0x14 && sel <= 0x17) return wKColor[sel - 0x14].g;
    if (sel >= 0x18 && sel <= 0x1B) return wKColor[sel - 0x18].b;
    if (sel >= 0x1C && sel <= 0x1F) return wKColor[sel - 0x1C].a;
    return 1.0;
}

vec4 regs[4]; // 0 = PREV, 1 = C0/A0, 2 = C1/A1, 3 = C2/A2

vec3 GetColorIn(int sel, vec4 tex, vec4 ras, vec3 konst)
{
    if (sel == 0)  return regs[0].rgb;    // CPREV
    if (sel == 1)  return vec3(regs[0].a); // APREV
    if (sel == 2)  return regs[1].rgb;    // C0
    if (sel == 3)  return vec3(regs[1].a); // A0
    if (sel == 4)  return regs[2].rgb;    // C1
    if (sel == 5)  return vec3(regs[2].a); // A1
    if (sel == 6)  return regs[3].rgb;    // C2
    if (sel == 7)  return vec3(regs[3].a); // A2
    if (sel == 8)  return tex.rgb;        // TEXC
    if (sel == 9)  return vec3(tex.a);    // TEXA
    if (sel == 10) return ras.rgb;        // RASC
    if (sel == 11) return vec3(ras.a);    // RASA
    if (sel == 12) return vec3(1.0);      // ONE
    if (sel == 13) return vec3(0.5);      // HALF
    if (sel == 14) return konst;          // KONST
    return vec3(0.0);                     // ZERO
}

float GetAlphaIn(int sel, vec4 tex, vec4 ras, float konst)
{
    if (sel == 0) return regs[0].a; // APREV
    if (sel == 1) return regs[1].a; // A0
    if (sel == 2) return regs[2].a; // A1
    if (sel == 3) return regs[3].a; // A2
    if (sel == 4) return tex.a;     // TEXA
    if (sel == 5) return ras.a;     // RASA
    if (sel == 6) return konst;     // KONST
    return 0.0;                     // ZERO
}

float Bias(int b)
{
    if (b == 1) return 0.5;
    if (b == 2) return -0.5;
    return 0.0;
}

float Scale(int s)
{
    if (s == 1) return 2.0;
    if (s == 2) return 4.0;
    if (s == 3) return 0.5;
    return 1.0;
}

// The comparisons are done on 8-bit values, as on the hardware.
ivec3 To8(vec3 v)
{
    return ivec3(floor(clamp(v, 0.0, 1.0) * 255.0 + 0.5));
}

int ToGR16(vec3 v)
{
    ivec3 i = To8(v);
    return i.g * 256 + i.r;
}

int ToBGR24(vec3 v)
{
    ivec3 i = To8(v);
    return i.b * 65536 + i.g * 256 + i.r;
}

bool CompareScalar(int op, vec3 a, vec3 b)
{
    if (op == 8)  return To8(a).r > To8(b).r;
    if (op == 9)  return To8(a).r == To8(b).r;
    if (op == 10) return ToGR16(a) > ToGR16(b);
    if (op == 11) return ToGR16(a) == ToGR16(b);
    if (op == 12) return ToBGR24(a) > ToBGR24(b);
    if (op == 13) return ToBGR24(a) == ToBGR24(b);
    return false;
}

float Finish(float v, int clampOn)
{
    // Without clamp GX keeps 11-bit signed (-1024..1023 / 255).
    return (clampOn != 0) ? clamp(v, 0.0, 1.0) : clamp(v, -1024.0 / 255.0, 1023.0 / 255.0);
}

void main()
{
    regs[0] = vec4(0.0);
    regs[1] = wTevReg[0];
    regs[2] = wTevReg[1];
    regs[3] = wTevReg[2];

    for (int i = 0; i < wiiStageCount; i++)
    {
        vec4 tex = SampleTexMap(wOrder[i].y, wOrder[i].x);
        // GX swap table: TEXA may read a color channel.
        if (wOrder[i].w == 1) tex.a = tex.r;
        else if (wOrder[i].w == 2) tex.a = tex.g;
        else if (wOrder[i].w == 3) tex.a = tex.b;
        vec4 ras = GetRaster(wOrder[i].z);
        vec3 kc = GetKonstColor(wDest[i].z);
        float ka = GetKonstAlpha(wDest[i].w);

        // The a/b/c inputs are 8-bit unsigned on GX.
        vec3 ca = clamp(GetColorIn(wColorIn[i].x, tex, ras, kc), 0.0, 1.0);
        vec3 cb = clamp(GetColorIn(wColorIn[i].y, tex, ras, kc), 0.0, 1.0);
        vec3 cc = clamp(GetColorIn(wColorIn[i].z, tex, ras, kc), 0.0, 1.0);
        vec3 cd = GetColorIn(wColorIn[i].w, tex, ras, kc);

        float aa = clamp(GetAlphaIn(wAlphaIn[i].x, tex, ras, ka), 0.0, 1.0);
        float ab = clamp(GetAlphaIn(wAlphaIn[i].y, tex, ras, ka), 0.0, 1.0);
        float ac = clamp(GetAlphaIn(wAlphaIn[i].z, tex, ras, ka), 0.0, 1.0);
        float ad = GetAlphaIn(wAlphaIn[i].w, tex, ras, ka);

        // Color
        vec3 color;
        int cop = wColorOp[i].x;
        if (cop <= 1)
        {
            vec3 lerpv = ca * (vec3(1.0) - cc) + cb * cc;
            color = (cop == 1) ? (cd - lerpv) : (cd + lerpv);
            color = (color + vec3(Bias(wColorOp[i].y))) * Scale(wColorOp[i].z);
        }
        else if (cop == 14 || cop == 15)
        {
            ivec3 ia = To8(ca);
            ivec3 ib = To8(cb);
            bvec3 m = (cop == 14) ? greaterThan(ia, ib) : equal(ia, ib);
            color = cd + vec3(m.x ? cc.x : 0.0, m.y ? cc.y : 0.0, m.z ? cc.z : 0.0);
        }
        else
        {
            color = cd + (CompareScalar(cop, ca, cb) ? cc : vec3(0.0));
        }

        color = vec3(Finish(color.r, wColorOp[i].w), Finish(color.g, wColorOp[i].w), Finish(color.b, wColorOp[i].w));

        // Alpha
        float alpha;
        int aop = wAlphaOp[i].x;
        if (aop <= 1)
        {
            float lerpa = aa * (1.0 - ac) + ab * ac;
            alpha = (aop == 1) ? (ad - lerpa) : (ad + lerpa);
            alpha = (alpha + Bias(wAlphaOp[i].y)) * Scale(wAlphaOp[i].z);
        }
        else if (aop == 14 || aop == 15)
        {
            int ia = To8(vec3(aa)).r;
            int ib = To8(vec3(ab)).r;
            bool m = (aop == 14) ? (ia > ib) : (ia == ib);
            alpha = ad + (m ? ac : 0.0);
        }
        else
        {
            // R8/GR16/BGR24 compare the color inputs of the stage.
            alpha = ad + (CompareScalar(aop, ca, cb) ? ac : 0.0);
        }

        alpha = Finish(alpha, wAlphaOp[i].w);

        int cdst = clamp(wDest[i].x, 0, 3);
        int adst = clamp(wDest[i].y, 0, 3);
        regs[cdst].rgb = color;
        regs[adst].a = alpha;
    }

    vec4 outColor = clamp(regs[0], 0.0, 1.0);

    // Alpha test (cutout / transparent materials; -1 = off), as GX_SetAlphaCompare.
    if (outColor.a < alphaCutoff)
        discard;

    finalColor = ApplyFog(outColor);
}
