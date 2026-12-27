#include <cstring>
#include "editor_light.hpp"
#include <stdio.h>
#include <math.h>
#include <raylib.h>
#include "editor_inspector.hpp"
#include <raymath.h>

void Render_LightData(EngineLightInfo& lightInfo, Inspector* inspector)
{
}

static void UploadLightSlot(Shader shader, int slot, const EngineLight* light)
{
    if (slot < 0 || slot >= 8)
    {
        return;
    }

    float pitchRad = light->dir.x * DEG2RAD;
    float yawRad = light->dir.y * DEG2RAD;
    float cosPitch = cosf(pitchRad);

    float dir[3] = {
        sinf(yawRad) * cosPitch,
        sinf(pitchRad),
        -cosf(yawRad) * cosPitch
    };

    float lenSq = dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2];
    if (lenSq > 0.000001f)
    {
        float invLen = 1.0f / sqrtf(lenSq);
        dir[0] *= invLen;
        dir[1] *= invLen;
        dir[2] *= invLen;
    }

    float pos[3] = { light->pos.x, light->pos.y, light->pos.z };
    float col[3] = {
        light->color[0] * light->strength,
        light->color[1] * light->strength,
        light->color[2] * light->strength
    };
    int type = light->type;
    float radius = 800.0f;

    char nDir[64], nPos[64], nCol[64], nType[64], nRad[64];
    snprintf(nDir, sizeof(nDir), "lightDirs[%d]", slot);
    snprintf(nPos, sizeof(nPos), "lightPositions[%d]", slot);
    snprintf(nCol, sizeof(nCol), "lightColors[%d]", slot);
    snprintf(nType, sizeof(nType), "lightTypes[%d]", slot);
    snprintf(nRad, sizeof(nRad), "lightRadii[%d]", slot);

    SetShaderValue(shader, GetShaderLocation(shader, nDir), dir, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, nPos), pos, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, nCol), col, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, nType), &type, SHADER_UNIFORM_INT);
    SetShaderValue(shader, GetShaderLocation(shader, nRad), &radius, SHADER_UNIFORM_FLOAT);
}

void Selected_CurrentLight(Inspector* inspector)
{
    SelectableRef* currentSelection = Select_GetSelectedRef(inspector);
    if (!currentSelection)
    {
        return;
    }

    EngineLight* light = &inspector->lightInfo.lights[currentSelection->index];

    ImGui::Text("Objekt: Lys (Index: %d)", currentSelection->index);
    ImGui::Separator();
    ImGui::InputText("name", currentSelection->name, sizeof(currentSelection->name));
    ImGui::Separator();

    ImGui::DragFloat3("Posisjon", (float*)currentSelection->posPtr, 0.1f);
    ImGui::DragFloat("Intensity", &light->strength, 0.1f);
    ImGui::ColorEdit3("Color", light->color);
    ImGui::InputInt("Light Type", &light->type);

    if (light->type == 0)
    {
        ImGui::DragFloat3("Direction (Pitch/Yaw/Roll)", (float*)&light->dir, 0.5f);
    }

    ImGui::Separator();
    ImGui::Text("Synlighet i Headers (1-16):");
    ImGui::Checkbox("Show in All Headers", &light->visibleInAllHeaders);

    if (light->visibleInAllHeaders == false)
    {
        for (int h = 0; h < 16; h++)
        {
            char label[32];
            snprintf(label, sizeof(label), "H%d", h + 1);

            ImGui::Checkbox(label, &light->visibleInHeader[h]);
            if (h % 4 != 3 && h < 15)
            {
                ImGui::SameLine();
            }
        }
    }
}

EngineLightInfo Lights_GetDefaultLightSettings()
{
    EngineLightInfo lightInfo;

    lightInfo.ambient[0] = 0.35f;
    lightInfo.ambient[1] = 0.35f;
    lightInfo.ambient[2] = 0.35f;

    lightInfo.count = 0;

    return lightInfo;
}

static Vector3 Editor_DirFromDeg(float pitchDeg, float yawDeg)
{
    float pitch = pitchDeg * DEG2RAD;
    float yaw = yawDeg * DEG2RAD;
    float cosPitch = cosf(pitch);

    Vector3 dir = {
        sinf(yaw) * cosPitch,
        sinf(pitch),
        -cosf(yaw) * cosPitch
    };

    float lenSq = dir.x * dir.x + dir.y * dir.y + dir.z * dir.z;
    if (lenSq > 0.000001f)
    {
        float invLen = 1.0f / sqrtf(lenSq);
        dir.x *= invLen;
        dir.y *= invLen;
        dir.z *= invLen;
    }

    return dir;
}

static void UploadDirectionalToShader(Shader shader, const EngineLight* light)
{
    Vector3 dir = Editor_DirFromDeg(light->dir.x, light->dir.y);
    float strength = light->strength;

    float dirArr[3] = { dir.x, dir.y, dir.z };
    float colArr[3] = {
        light->color[0] * strength,
        light->color[1] * strength,
        light->color[2] * strength
    };

    int dirLoc = GetShaderLocation(shader, "lightDir");
    int colLoc = GetShaderLocation(shader, "lightColor");

    if (dirLoc != -1)
    {
        SetShaderValue(shader, dirLoc, dirArr, SHADER_UNIFORM_VEC3);
    }
    if (colLoc != -1)
    {
        SetShaderValue(shader, colLoc, colArr, SHADER_UNIFORM_VEC3);
    }
}

void Engine_DrawLight(Shader shader, EngineLight* light, int index, int typeCount, int global)
{
    (void)index;
    (void)typeCount;

    if (light->type == 0)
    {
        Vector3 dir = Editor_DirFromDeg(light->dir.x, light->dir.y);
        Ray ray = { 0 };
        ray.position = (Vector3){ light->pos.x, light->pos.y, light->pos.z };
        ray.direction = dir;
        DrawRay(ray, WHITE);
    }

    if (global)
    {
        Vector3 gizmoPos = (Vector3){ light->pos.x, light->pos.y, light->pos.z };
        Color color = WHITE;

        if (light->selectedMode == 1)
        {
            color = GREEN;
        }
        else if (light->selectedMode == 2)
        {
            color = YELLOW;
        }

        DrawSphereWires(gizmoPos, 10, 10, 10, color);
    }
}

// Uploads the same light uniforms as Engine_DrawLights, without drawing gizmos
// (used for the extra shaders, e.g. the Wii preview in the Material Editor).
void Engine_UploadLights(Shader shader, EngineLightInfo lightInfo, Inspector* inspector)
{
    int ambientLoc = GetShaderLocation(shader, "ambientColor");
    if (ambientLoc != -1)
    {
        SetShaderValue(shader, ambientLoc, lightInfo.ambient, SHADER_UNIFORM_VEC3);
    }

    int localSlot = 0;
    for (int i = 0; i < lightInfo.count && localSlot < 6; i++)
    {
        UploadLightSlot(shader, localSlot, &lightInfo.lights[i]);
        localSlot++;
    }

    EngineLight emptyLight = { 0 };
    for (int s = localSlot; s < 6; s++)
    {
        UploadLightSlot(shader, s, &emptyLight);
    }

    (void)inspector;
    UploadLightSlot(shader, 6, &lightInfo.key);
    UploadLightSlot(shader, 7, &lightInfo.fill);
}

void Engine_DrawLights(Shader shader, EngineLightInfo lightInfo, Inspector* inspector)
{
    int ambientLoc = GetShaderLocation(shader, "ambientColor");
    if (ambientLoc != -1)
    {
        SetShaderValue(shader, ambientLoc, lightInfo.ambient, SHADER_UNIFORM_VEC3);
    }

    int localSlot = 0;
    for (int i = 0; i < lightInfo.count && localSlot < 6; i++)
    {
        EngineLight* light = &lightInfo.lights[i];
        Engine_DrawLight(shader, light, i, localSlot, true);
        UploadLightSlot(shader, localSlot, light);
        localSlot++;
    }

    // clear the unused local slots (0..5)
    EngineLight emptyLight = { 0 };
    for (int s = localSlot; s < 6; s++)
    {
        UploadLightSlot(shader, s, &emptyLight);
    }

    // slot 6 = sun, slot 7 = moon (both on at once)
    inspector->lightInfo.key.type = 0;
    inspector->lightInfo.fill.type = 0;

    Engine_DrawLight(shader, &inspector->lightInfo.key, -1, 6, false);
    UploadLightSlot(shader, 6, &inspector->lightInfo.key);

    Engine_DrawLight(shader, &inspector->lightInfo.fill, -1, 7, false);
    UploadLightSlot(shader, 7, &inspector->lightInfo.fill);
}

void Engine_Light_Spawn(EngineLightInfo* lightInfo, Inspector* inspector)
{
    if (lightInfo->count < MAX_LIGHT)
    {
        int i = lightInfo->count;
        lightInfo->lights[i].color[0] = 1.0f;
        lightInfo->lights[i].color[1] = 1.0f;
        lightInfo->lights[i].color[2] = 1.0f;
        lightInfo->lights[i].pos = (Vector3){ 0, 10, 0 };
        lightInfo->lights[i].dir = (Vector3){ -45.0f, 30.0f, 0.0f };
        lightInfo->lights[i].type = 0;
        lightInfo->lights[i].strength = 1.0f;
        lightInfo->lights[i].visibleInAllHeaders = true;
        lightInfo->count++;

        Select_Register(
            inspector,
            SELECTION_LIGHT,
            i,
            (Vector3*)&inspector->lightInfo.lights[i].pos,
            (Vector3*)&inspector->lightInfo.lights[i].dir,
            NULL,
            10.0f,
            &inspector->lightInfo.lights[i].selectedMode);
    }
}


void LerpVector3(float out[3], const float a[3], const float b[3], float t)
{
    for (int i = 0; i < 3; i++)
    {
        out[i] = a[i] + (b[i] - a[i]) * t;
    }
}

/* The editor shows the env picked in the Scene Header tab: its lights (colors,
 * strengths, directions) here, its sky and fog in Scene_QueueEnvPreview. */
void Light_SetKankyoLights(Inspector* inspector)
{
    EditorSceneHeader* header = &inspector->header[inspector->curHeader];
    int e = header->curEnv;
    if (e < 0 || e >= 16)
    {
        e = 0;
    }
    const EngineLightInfo* src = &header->environment[e].lightInfo;

    for (int i = 0; i < 3; i++)
    {
        inspector->lightInfo.ambient[i] = src->ambient[i];
        inspector->lightInfo.key.color[i] = src->key.color[i];
        inspector->lightInfo.fill.color[i] = src->fill.color[i];
    }
    inspector->lightInfo.key.strength = src->key.strength;
    inspector->lightInfo.fill.strength = src->fill.strength;
    inspector->lightInfo.key.dir = src->key.dir;
    inspector->lightInfo.fill.dir = src->fill.dir;
}

#define SetColorFromHex(dst, hex)             \
    (dst)[0] = ((hex >> 24) & 0xFF) / 255.0f; \
    (dst)[1] = ((hex >> 16) & 0xFF) / 255.0f; \
    (dst)[2] = ((hex >> 8) & 0xFF) / 255.0f;

void Init_Light(Inspector* inspector)
{
    // env 0 = day, env 1 = night; the rest start as day
    unsigned int fillHex[2] = { 0x32325AFF, 0x323264FF };
    unsigned int keyHex[2] = { 0xFFFFF0FF, 0x141423FF };
    unsigned int ambientHex[2] = { 0x695A5AFF, 0x284664FF };
    unsigned int skyHex[2] = { 0x3C6EE6FF, 0x06081EFF };
    unsigned int horizonHex[2] = { 0xBED2FFFF, 0x141E46FF };

    for (int i = 0; i < 16; i++)
    {
        for (int j = 0; j < 16; j++)
        {
            int k = (j == 1) ? 1 : 0;
            Environment* env = &inspector->header[i].environment[j];

            SetColorFromHex(env->lightInfo.ambient, ambientHex[k]);
            SetColorFromHex(env->lightInfo.key.color, keyHex[k]);
            SetColorFromHex(env->lightInfo.fill.color, fillHex[k]);
            SetColorFromHex(env->sky, skyHex[k]);
            SetColorFromHex(env->horizon, horizonHex[k]);
            SetColorFromHex(env->fog.color, horizonHex[k]);
            env->fogOn = false;
            env->lightInfo.key.dir = (Vector3){ -45.0f, 30.0f, 0.0f };
            env->lightInfo.fill.dir = (Vector3){ -45.0f, 210.0f, 0.0f };
            env->lightInfo.key.strength = 1.0f;
            env->lightInfo.fill.strength = 1.0f;
            env->fog.start = 2000.0f;
            env->fog.end = 8000.0f;
            env->bloomOn = false;
            env->bloomThreshold = 0.6f;
            env->bloomIntensity = 1.0f;
            env->gradeOn = false;
            env->gradeTint[0] = env->gradeTint[1] = env->gradeTint[2] = 1.0f;
            env->gradeContrast = env->gradeSaturation = env->gradeBrightness = 1.0f;
        }
    }

    inspector->lightInfo.fill.strength = 1.0f;
    inspector->lightInfo.key.strength = 1.0f;
}
void Engine_LightDelete(Inspector* inspector, int index)
{
    EngineLightInfo* info = &inspector->lightInfo;
    if (index < 0 || index >= info->count)
        return;

    int after = info->count - index - 1;
    if (after > 0)
        memmove(&info->lights[index], &info->lights[index + 1], sizeof(info->lights[0]) * (size_t)after);
    info->count--;
    memset(&info->lights[info->count], 0, sizeof(info->lights[0]));
}
