#version 330 core

#define GPU_PRIMARY_COLOR             0x00
#define GPU_FRAGMENT_PRIMARY_COLOR    0x01
#define GPU_FRAGMENT_SECONDARY_COLOR  0x02
#define GPU_TEXTURE0                  0x03
#define GPU_TEXTURE1                  0x04
#define GPU_TEXTURE2                  0x05
#define GPU_TEXTURE3                  0x06
#define GPU_PREVIOUS_BUFFER           0x0D
#define GPU_CONSTANT                  0x0E
#define GPU_PREVIOUS                  0x0F

#define GPU_REPLACE      0x00
#define GPU_MODULATE     0x01
#define GPU_ADD          0x02
#define GPU_ADD_SIGNED   0x03
#define GPU_INTERPOLATE  0x04
#define GPU_SUBTRACT     0x05
#define GPU_DOT3_RGB     0x06
#define GPU_DOT3_RGBA    0x07
#define GPU_MULTIPLY_ADD 0x08
#define GPU_ADD_MULTIPLY 0x09

#define GPU_TEVSCALE_1 0x0
#define GPU_TEVSCALE_2 0x1
#define GPU_TEVSCALE_4 0x2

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
uniform vec4 constants[6];
uniform ivec3 srcColor[6];
uniform ivec3 srcAlpha[6];
uniform ivec3 operandColor[6];
uniform ivec3 operandAlpha[6];
uniform ivec2 func[6];
uniform ivec2 scale[6];
uniform vec2 textureScale[3];
uniform vec2 textureScroll[3];
uniform int textureGen[3]; // MAT_TEXGEN_*

#define MAX_TEV_STAGES 6
uniform int tevStageCount;

#define MAX_LIGHTS 8

uniform vec3 ambientColor;
uniform vec3 lightDirs[MAX_LIGHTS];
uniform vec3 lightPositions[MAX_LIGHTS];
uniform vec3 lightColors[MAX_LIGHTS];
uniform int  lightTypes[MAX_LIGHTS];
uniform float lightRadii[MAX_LIGHTS];

vec2 GetTexCoord(int index)
{
    if (textureGen[index] == 1) // sphere: scaled around the middle
    {
        return (fragSphere - 0.5) * textureScale[index] + 0.5 + textureScroll[index];
    }

    vec2 uv = fragTexCoord;

    uv.x *= textureScale[index].x;
    uv.y *= textureScale[index].y;

    uv.x += textureScroll[index].x;
    uv.y += textureScroll[index].y;

    return uv;
}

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
            float diff = max(dot(N, L), 0.0);
            totalLight += lightColors[i] * diff;
        }
        else if (lightTypes[i] == 1)
        {
            vec3 toLight = lightPositions[i] - worldPos;
            float dist = length(toLight);
            float radius = max(lightRadii[i], 0.0001);

            if (dist < radius)
            {
                vec3 L = toLight / max(dist, 0.0001);
                float diff = max(dot(N, L), 0.0);
                float att = clamp(1.0 - (dist / radius), 0.0, 1.0);
                att = att * att;
                totalLight += lightColors[i] * diff * att;
            }
        }
    }

    return totalLight;
}

vec4 gBuffer; // what GPU_PREVIOUS_BUFFER reads in this stage

vec4 GetSourceValue(int src, vec4 prev, int stage)
{
    if (src == GPU_PRIMARY_COLOR)
    {
        return fragColor;
    }
    else if (src == GPU_TEXTURE0)
    {
        return texture(texture0, GetTexCoord(0));
    }
    else if (src == GPU_TEXTURE1)
    {
        return texture(texture1, GetTexCoord(1));
    }
    else if (src == GPU_TEXTURE2)
    {
        return texture(texture2, GetTexCoord(2));
    }
    else if (src == GPU_CONSTANT)
    {
        return constants[stage];
    }
    else if (src == GPU_PREVIOUS)
    {
        return prev;
    }
    else if (src == GPU_PREVIOUS_BUFFER)
    {
        return gBuffer;
    }
    else if (src == GPU_FRAGMENT_PRIMARY_COLOR)
    {
        return vec4(ComputeLighting(fragPosition, fragNormal), 1.0);
    }
    return fragColor;
}

// ---------------------------------------------------------------------------
// 3DS combiner (PICA200), the same as SetupCombiner in n3ds.h
// ---------------------------------------------------------------------------

uniform vec4 bufferColor;    // C3D_TexEnvBufColor
uniform ivec2 bufferUpdate;  // bit i: stage i writes RGB (x) / alpha (y) to the buffer

// GPU_TEVOP_RGB_*
vec3 GetOperandRgb(vec4 src, int mode)
{
    if (mode == 0x00) return src.rgb;
    if (mode == 0x01) return vec3(1.0) - src.rgb;
    if (mode == 0x02) return vec3(src.a);
    if (mode == 0x03) return vec3(1.0 - src.a);
    if (mode == 0x04) return vec3(src.r);
    if (mode == 0x05) return vec3(1.0 - src.r);
    if (mode == 0x08) return vec3(src.g);
    if (mode == 0x09) return vec3(1.0 - src.g);
    if (mode == 0x0C) return vec3(src.b);
    if (mode == 0x0D) return vec3(1.0 - src.b);
    return src.rgb;
}

// GPU_TEVOP_A_*
float GetOperandAlpha(vec4 src, int mode)
{
    if (mode == 0x00) return src.a;
    if (mode == 0x01) return 1.0 - src.a;
    if (mode == 0x02) return src.r;
    if (mode == 0x03) return 1.0 - src.r;
    if (mode == 0x04) return src.g;
    if (mode == 0x05) return 1.0 - src.g;
    if (mode == 0x06) return src.b;
    if (mode == 0x07) return 1.0 - src.b;
    return src.a;
}

vec3 GetFuncRgb(vec3 a, vec3 b, vec3 c, int f)
{
    if (f == GPU_MODULATE)     return a * b;
    if (f == GPU_ADD)          return a + b;
    if (f == GPU_ADD_SIGNED)   return a + b - vec3(0.5);
    if (f == GPU_INTERPOLATE)  return a * c + b * (vec3(1.0) - c);
    if (f == GPU_SUBTRACT)     return a - b;
    if (f == GPU_DOT3_RGB || f == GPU_DOT3_RGBA) return vec3(4.0 * dot(a - vec3(0.5), b - vec3(0.5)));
    if (f == GPU_MULTIPLY_ADD) return a * b + c;
    if (f == GPU_ADD_MULTIPLY) return min(a + b, vec3(1.0)) * c;
    return a; // GPU_REPLACE
}

float GetFuncAlpha(float a, float b, float c, int f)
{
    if (f == GPU_MODULATE)     return a * b;
    if (f == GPU_ADD)          return a + b;
    if (f == GPU_ADD_SIGNED)   return a + b - 0.5;
    if (f == GPU_INTERPOLATE)  return a * c + b * (1.0 - c);
    if (f == GPU_SUBTRACT)     return a - b;
    if (f == GPU_MULTIPLY_ADD) return a * b + c;
    if (f == GPU_ADD_MULTIPLY) return min(a + b, 1.0) * c;
    return a;
}

float GetScale(int s)
{
    if (s == GPU_TEVSCALE_2) return 2.0;
    if (s == GPU_TEVSCALE_4) return 4.0;
    return 1.0;
}

void main()
{
    vec4 prev = vec4(1.0);

    // As on the PICA: the buffer stage i reads was written by stage i-2 or earlier.
    vec4 buf = vec4(0.0);
    vec4 nextBuf = bufferColor;

    for (int i = 0; i < tevStageCount; i++)
    {
        gBuffer = buf;

        vec4 a = GetSourceValue(srcColor[i].x, prev, i);
        vec4 b = GetSourceValue(srcColor[i].y, prev, i);
        vec4 c = GetSourceValue(srcColor[i].z, prev, i);

        vec3 rgb = GetFuncRgb(
            GetOperandRgb(a, operandColor[i].x),
            GetOperandRgb(b, operandColor[i].y),
            GetOperandRgb(c, operandColor[i].z),
            func[i].x);
        rgb = clamp(rgb * GetScale(scale[i].x), 0.0, 1.0);

        vec4 aa = GetSourceValue(srcAlpha[i].x, prev, i);
        vec4 ba = GetSourceValue(srcAlpha[i].y, prev, i);
        vec4 ca = GetSourceValue(srcAlpha[i].z, prev, i);

        float alpha = GetFuncAlpha(
            GetOperandAlpha(aa, operandAlpha[i].x),
            GetOperandAlpha(ba, operandAlpha[i].y),
            GetOperandAlpha(ca, operandAlpha[i].z),
            func[i].y);
        alpha = clamp(alpha * GetScale(scale[i].y), 0.0, 1.0);

        if (func[i].x == GPU_DOT3_RGBA)
        {
            alpha = rgb.r;
        }

        prev = vec4(rgb, alpha);

        buf = nextBuf;
        if (i < 4)
        {
            if (((bufferUpdate.x >> i) & 1) != 0) nextBuf.rgb = prev.rgb;
            if (((bufferUpdate.y >> i) & 1) != 0) nextBuf.a = prev.a;
        }
    }

    // Alpha test (cutout / transparent materials; -1 = off).
    if (prev.a < alphaCutoff)
        discard;

    finalColor = ApplyFog(prev);
}
