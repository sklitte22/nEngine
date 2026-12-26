#pragma once

#include "scene_info.hpp"
#include "raylib.h"
#include "imgui.h"
#include "editor_selection.hpp"

#define MAX_LIGHT 16

typedef struct EngineLight
{
    bool selectable;
    float color[3];
    int type;
    float strength;
    Vector3 pos;
    Vector3 dir;
    float scale;
    int selectedMode;
    bool visibleInAllHeaders;
    bool visibleInHeader[16];
} EngineLight;

typedef struct EngineLightInfo
{
    int count;
    EngineLight lights[MAX_LIGHT];
    float ambient[3];
    EngineLight fill;
    EngineLight key;
} EngineLightInfo;

EngineLightInfo Lights_GetDefaultLightSettings();

void Engine_DrawLight(Shader shader, EngineLight* light, int typeCount);
void Engine_DrawLights(Shader shader, EngineLightInfo lightInfo, Inspector* inspector);
void Engine_UploadLights(Shader shader, EngineLightInfo lightInfo, Inspector* inspector);

void Render_LightData(EngineLightInfo& lightInfo, Inspector* inspector);
void Engine_Light_Spawn(EngineLightInfo* lightInfo, Inspector* inspector);
void Engine_LightDelete(Inspector* inspector, int index);

void Selected_CurrentLight(Inspector* inspector);
void RenderLeftPanel(Inspector* inspector);

void Light_SetKankyoLights(Inspector* inspector);
void Init_Light(Inspector* inspector);