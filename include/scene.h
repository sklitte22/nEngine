#ifndef SCENE_H
#define SCENE_H

#include "types.h"
#include "gfx.h"
#include "collision.h"
#include "camera.h"
#include "cutscene.h"

typedef struct
{
    u16 actorCount;
} RoomHeader;

typedef struct Room
{
    RoomHeader* roomHeaders;
    u16 headerCount;
    u16 meshCount;
    nMesh** meshes;
} Room;

typedef struct Scene
{
    u16 headerCounts;
    const Room** roomTable;
    u16 roomCount;
    CollisionHeader* collisionHeader;
} Scene;

typedef struct
{
    uint32_t magic;
    uint32_t roomCount;
    uint32_t triangleCount;
    uint32_t surfaceCount;
    uint32_t collisionOffset;
    uint32_t surfaceOffset;
    uint32_t meshTableOffset;
    int32_t minBounds[3];
    int32_t maxBounds[3];
} NMapHeader;

typedef struct
{
    NMapHeader header;
    CollisionTriangle* triangles;
    uint32_t* surfaces;
    u8 roomCount;
    CollisionHeader collisionHeader;
    Nmb** roomNmb;
} nMap;

typedef struct
{
    s16 id;
    Vec3f pos;
    Vec3s rot;
    u32 param[2];
    s8 room; // ROOM_ALL (-1): always there; else spawned while its room is loaded (scene file version 10)
} ActorSpawns;

#define ROOM_ALL (-1)

/* A room's objects in a header (scene file version 10): loaded with the room,
 * as in MM. Its actors' objects and the ones added in the editor; never a
 * KEEP object (always loaded). */
typedef struct RoomObjectList
{
    u8 count;
    s16* ids;
} RoomObjectList;

typedef enum EnvColorType
{
    ENV_COLOR_AMB,
    ENV_COLOR_FOG,
    ENV_COLOR_SUN,
    ENV_COLOR_MOON,
    ENV_COLOR_MAX,
} EnvColorType;

typedef struct
{
    nColor color[ENV_COLOR_MAX];
} SceneHeaderEnv;

/* One environment of a scene header: env 0 is day, env 1 night, the rest free.
 * Set in the editor (Scene Header tab); the game picks one with Env_Set /
 * Env_FadeTo (environment.h). */
#define ENV_COUNT 16

typedef struct
{
    u8 amb[3];
    u8 key[3];  // the key light's color: the main light
    u8 fill[3]; // the fill light's color: a softer second light for the dark side
    u8 sky[3];     // top of the sky dome
    u8 horizon[3]; // horizon and below
    u8 fog[3];
    u8 fogOn;
    f32 fogNear; // fog starts (world units from the camera)
    f32 fogFar;  // all fog
    u8 bloomOn;
    u8 bloomThreshold; // 0..255 = 0..1: how bright glows
    u8 bloomIntensity; // 0..200 = 0..2
    // the two directional lights, key and fill: where they shine from, in
    // degrees (pitch: up/down, yaw: around), and how strong (1 = normal)
    s16 keyPitch, keyYaw;
    s16 fillPitch, fillYaw;
    f32 keyIntensity, fillIntensity;
    // color grading (postfx.h PostFx_ColorGrade), scene file version 9
    u8 gradeOn;
    u8 gradeTint[3];    // 255 = as it is
    u8 gradeContrast;   // 0..200 = 0..2
    u8 gradeSaturation; // 0..200 = 0..2
    u8 gradeBrightness; // 0..200 = 0..2
} HeaderEnv;

/* A start cutscene: when the player comes into the header by this spawn (an
 * exit's spawn number; START_CS_ANY_SPAWN: any, also the game's start), the
 * cutscene plays from the start. With a flag, only while the flag is not set;
 * it is set when the cutscene starts, so it plays once. (scene file version 5) */
#define START_CS_ANY_SPAWN 0xFF

typedef struct StartCutscene
{
    u8 spawn;
    u8 cutscene;
    u16 onceFlag; // EVENT_FLAG_NONE: every time
} StartCutscene;

typedef struct
{
    s16 actorCount;
    ActorSpawns* actors;
    u16 lightCount;
    u16 cameraCount;
    nCamera* cameras;
    HeaderEnv env[ENV_COUNT];
    u8 startCsCount;
    StartCutscene* startCs;
    u8 musicMode;   // MusicMode (music.h): keep what plays, this song, or silence
    char music[32]; // MUSIC_SET: the song's file (tables/music_table.h)
    u8 roomCount;            // version 10: 0 in older scenes (no room lists)
    RoomObjectList* rooms;   // roomCount of them
} SceneHeader;

/* An exit: where a collision surface sends an actor that stands on it and
 * calls Play_CheckExit (scene file version 3). Set in the editor: the
 * Collision tab's exit list, and each surface's Exit.
 * spawn is only a number for the game: the engine passes it on in
 * play->transition.nextEntrance and does nothing else with it. The game's
 * actors decide what it means (e.g. which Player actor stays). */
typedef struct SceneExit
{
    s16 scene; // SCENE_*
    u8 header;
    u8 spawn;
    u8 fade;   // TransitionFade (play.h)
} SceneExit;

#define SPAWN_NONE 0xFF // no spawn number (the game starts, or a scene change without one)

typedef struct
{
    uint32_t magic;
    u32 mapNameCount;
    char mapName[64];
    nMap* map;
    u8 headerCount;
    SceneHeader* header;
    u8 cutsceneCount;
    CutsceneData* cutscenes;
    u8 exitCount;
    SceneExit* exits;
    u16 surfaceExitCount; // one per collision surface (CollisionTriangle.mat_idx)
    u8* surfaceExits;     // 0 = none, n = exits[n - 1]
} nScene;

/* the exit a collision triangle leads to, or NULL */
const SceneExit* Scene_GetTriangleExit(const nScene* scene, const CollisionHeader* colHeader, int triIndex);

typedef struct
{
    s16 id;
    const char* name;
    const char* filepath;
} SceneInfo;

#define DEFINE_SCENE(enumValue, name) enumValue,
#define DEFINE_SCENE_UNSET(enumValue) enumValue,
#define DEFINE_SCENE_EMPTY(enumValue) enumValue,

typedef enum
{
#include "tables/scene_table.h"
    SCENE_ID_MAX
} SceneID;

// free it
#undef DEFINE_SCENE
#undef DEFINE_SCENE_UNSET
#undef DEFINE_SCENE_EMPTY

extern SceneInfo gSceneTable[];
extern nScene* loadedScene;

void Scene_Init(PlayState* play);
void Scene_Draw(PlayState* play);
void Scene_Update(PlayState* play);
nMap* LoadNMap(const char* filepath);
extern const char* gNMapLoadError; // why the last LoadNMap gave NULL ("" when it worked)
void UnloadNMap(nMap* map);
void FreeNMap(nMap* map);

void Scene_Load(PlayState* play, s16 SceneId);
void Scene_Free(nScene* scene);

/* Changing the scene while it runs (an actor in the scene, or a cutscene
 * function, calls these; they hold until changed or the scene changes):
 *
 *   water = Scene_FindMaterial("water");                          // once (Init)
 *   Scene_SetSegment(8, Material_GetExtra(water, frame));         // extra texture `frame`
 *   Scene_SetColor(2, (nColor){ 255, 80, 0, 255 });              // stage 2's constant (K2)
 *
 * Scene_SetColor works like an actor's Object_ReplaceTevStageColor: every scene
 * material whose stage uses the constant color gets it. */
void Scene_SetSegment(u8 segment, nTex* tex); // NULL: the material's own texture
void Scene_SetColor(u8 stage, nColor color);
void Scene_ClearColor(u8 stage);
void Scene_ClearChanges(void); // all segments and colors back (done when a scene loads)
/* A scene material by its code name (Material editor) or Blender name, or NULL.
 * The pointer holds until the scene changes: look it up again after a scene load. */
nMaterialSlot* Scene_FindMaterial(const char* name);
/* The same in one call (looks the name up every time): */
nTex* Scene_GetMaterialTexture(const char* material, u8 slot);
nTex* Scene_GetMaterialExtra(const char* material, u8 index);

CollisionHeader* GetCollisionHeader(nMap* map);

#endif