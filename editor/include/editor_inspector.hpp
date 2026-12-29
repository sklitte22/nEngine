#pragma once

#include "editor_light.hpp"
#include "editor_selection.hpp"
#include "editor_scene.hpp"
#include "editor_cutscenes.hpp"
#include <raylib.h>

#define this _this
extern "C"
{
#include "cutscene.h"
#include "music.h"
};
#undef this

void Editor_SpawnActors(Inspector* inspector);
void Editor_RespawnActor(Inspector* inspector, int index);

typedef struct PlayState PlayState;
typedef struct ViewportSettings ViewportSettings;

#define MAX_ACTOR 512 * 2

typedef struct EngineActorSpawn
{
    int actorId;
    bool selectable;
    int selectedMode;
    Vector3 pos;
    Vector3 rot;
    Vector3 scale;
    u32 param[2];
    int camId;
    bool visibleInAllHeaders;
    bool visibleInHeader[16];
    int objectIdx;
    bool showModels[128];
    int room; // ROOM_AUTO (where it stands), ROOM_ALL, or a room number (project version 13)
} EngineActorSpawn;

/* An actor's room: the game loads a room's actors (and its objects) only
 * while that room is loaded, as in MM. ROOM_ALL: the whole scene (the player,
 * managers): always there. ROOM_AUTO: the room it stands in (rooms.cpp). */
#define ROOM_AUTO (-2)
#define ROOM_ALL (-1)
#define ROOM_MAX 64

/* A room's own objects, beside the ones its actors bring (those are added by
 * themselves): what code spawns there, e.g. a bomb's or an arrow's. */
#define ROOM_EXTRA_OBJECTS 32
typedef struct RoomObjects
{
    int count;
    s16 ids[ROOM_EXTRA_OBJECTS];
} RoomObjects;

typedef struct ActorInfo
{
    int count;
    EngineActorSpawn actorSpawn[512];
} ActorInfo;

typedef struct
{
    Vector3 pos;
    Vector3 rot;
    float fov;
    int selectedMode;
    u8 mode;
} Cam;

typedef struct
{
    u8 camCount;
    Camera3D curCameraView;
    Cam camera[128];
} CameraCtx;

typedef struct
{
    char name[128];
    char path[512];
    nMap* map;          // Lagrer kartet her
    Mesh collisionMesh;
    bool initialized;
} SceneEntry;

typedef struct
{
    char name[128];
    char path[512];
    int modelCount;
    nMesh** models;
    bool initialized;
} ObjectEntry;

typedef struct
{
    u8 material;
    bool ignoreCameraCollision;
    bool ignorePlayerCollision;
    bool ignoreProjectileCollision;
    u8 camId;
    u8 exit; // 0 = none, n = the scene's exit n (EditorExit, 1-based)
    char name[64]; // its Blender material ("" in maps exported before names)
} CollisionSurfaceData;

/* An exit of the scene: a surface with Exit n sends the player there. */
#define MAX_EXITS 64
typedef struct
{
    int scene;  // SCENE_* (scene table)
    int header;
    int spawn;  // the Spawn actor's param 0 in the target scene
    int fade;   // 0 black, 1 white, 2 instant (TransitionFade)
} EditorExit;

enum InspectorTab
{
    TAB_SELECTABLE,
    TAB_SCENE_HEADER,
    TAB_COLLISION,
    TAB_CUTSCENES,
    TAB_MATERIAL,
};

typedef struct Inspector
{
    char sceneName[64];
    EngineLightInfo lightInfo;
    Camera camera;
    SelectableRef selectables[512];
    EditorSceneHeader header[16];
    int headerCount;
    int curHeader;
    int selectableCount;
    char folders[128][64]; // hierarchy folders (paths), see hierarchy.cpp
    int folderCount;
    bool drawAllRooms;
    int numRooms;
    bool showRooms[64];
    RoomObjects roomObjects[ROOM_MAX]; // each room's extra objects (rooms.cpp)
    char headerNames[16][64];
    ActorInfo actorInfo;
    EditorSceneHeader* sceneHeaderCopy;
    int availableSceneCount;
    SceneEntry availableScenes[MAX_SCENES];
    nMap* currentMap;
    Mesh currentCollisionMesh;
    int availableObjectCount;
    nObject availableObjects[MAX_SCENES];
    char mapPath[512];
    bool isSceneSelected;
    PlayState* editorPlayState;
    Actor* runtimeActors[MAX_ACTOR];
    SceneCollision collision;
    bool dragActorMode;
    CollisionSurfaceData* surfaceData;
    u8 selectedSurface;
    bool inCollisionMode;
    CameraCtx camCtx;
    ViewportSettings* viewSettings;
    Camera3D previewCamera;
    bool previewCameraActive;
    TimeLine timeLine;
    CutsceneData* cutscenes;
    int cutsceneCount;
    int curCutscene;
    int cutsceneState;
    int tab;
    int selectedCamPoint = -1;
    int nextCamPointId = 0;
    char savePath[512];
    char exportPath[512];
    Color fadeColor;
    int surfaceDataCount; // surfaceData's length (the map's surface count)
    int exitCount;
    EditorExit exits[MAX_EXITS];
} Inspector;

/* surfaceData for the loaded map's surfaces. A surface is a Blender material:
 * when the .nmap changes (a new export), each setting follows its material's
 * name to the material's new number. */
void Inspector_EnsureSurfaceData(Inspector* inspector);

void RenderInspectorWindow(Inspector* inspector);
void DrawContextMenu(Inspector* inspector);

void Engine_ActorSpawn(Inspector* inspector);
void Engine_CameraSpawn(Inspector* inspector);

/* Left panel hierarchy with folders (hierarchy.cpp). */
void Hierarchy_Draw(Inspector* inspector);
void Hierarchy_Write(FILE* f, Inspector* inspector);
void Hierarchy_Read(FILE* f, Inspector* inspector);
void Engine_ActorDelete(Inspector* inspector, int index);
void Engine_CameraDelete(Inspector* inspector, int index);
void Selected_CurrentActor(Inspector* inspector);

void DrawTopToolbar(Inspector* inspector);

const char* GetFilenameFromPath(const char* path);
void GetDirectoryFromPath(const char* fullPath, char* outDir, size_t maxLen);
void Inspector_ExportScene(Inspector* inspector);
