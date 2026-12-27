#pragma once
#include <raylib.h>
#include "editor_light.hpp"

struct Inspector;

typedef struct Fog
{
    float start;
    float end;
    float color[3];
} Fog;

/* One env of a scene header (0 = day, 1 = night, the rest free): lights in
 * lightInfo, the sky dome's two colors and the fog. Exported to the .nscene
 * (HeaderEnv in scene.h), saved in the project (version 6). */
typedef struct Environment
{
    float ambient[3];
    float key[3];
    float fill[3];
    Fog fog;
    EngineLightInfo lightInfo;
    float sky[3];     // top of the sky dome
    float horizon[3]; // horizon and below
    bool fogOn;
    bool bloomOn;
    float bloomThreshold; // 0..1: how bright glows
    float bloomIntensity; // 0..2
    bool gradeOn;         // color grading (postfx.h PostFx_ColorGrade)
    float gradeTint[3];   // 1 = as it is
    float gradeContrast;  // 0..2
    float gradeSaturation;
    float gradeBrightness;
} Environment;

/* A start cutscene of a header (scene.h StartCutscene): by spawn -> cutscene. */
#define EDITOR_MAX_START_CS 16
typedef struct EditorStartCs
{
    int spawn;    // -1: any spawn (also the game's start)
    int cutscene; // index in the scene's cutscenes
    int onceFlag; // -1: every time; else the event flag that makes it play once
} EditorStartCs;

typedef struct EditorSceneHeader
{
    Environment environment[16];
    char envNames[16][64];
    int curEnv;
    EditorStartCs startCs[EDITOR_MAX_START_CS];
    int startCsCount;
    int musicMode;  // MusicMode (music.h)
    char music[32]; // MUSIC_SET: the song's file (tables/music_table.h)
} EditorSceneHeader;

void Scene_DrawUI(Inspector* inspector);
/* the current env's sky dome and fog for the next Mesh_Rendering (a 3D view),
 * and Scene_EndEnvPreview after it so other views draw without fog */
void Scene_QueueEnvPreview(Inspector* inspector, Vector3 eye, Vector3 target, float nearPlane, float farPlane, bool sky, bool fog);
void Scene_EndEnvPreview(void);
void ScanObjectFolder(Inspector* inspector);
void Actor_DrawEditor(Inspector* inspector);

/* Actors in the editor: drawn from their model (or their draw code / not at
 * all), set per actor type in the inspector. See actor_preview.cpp. */
void ActorPreview_DrawAll(Inspector* inspector);
void ActorPreview_DrawInspector(int actorId);
int ActorPreview_ObjectId(int actorId);

/* Tools > New Actor: a new actor from the MyActor template (actor_create.cpp). */
void ActorCreate_Open(void);
void ActorCreate_Draw(void);

#define MAX_SCENES 128 * 2