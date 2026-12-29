#ifndef PLAY_H
#define PLAY_H

#include "hud_layout.h"
#include "camera.h"
#include "scene.h"
#include "controller.h"
#include "input.h"
#include "game.h"
#include "hud.h"
#include "cutscene.h"
#include "message.h"
#include "environment.h"
#include "collider.h"

#define MAX_ACTOR_COUNT 64

typedef struct ActorList
{
    Actor* actors[MAX_ACTOR_COUNT];
    u8 count;
} ActorList;

typedef struct SceneContext
{
    nScene* loadedScene;
    u8 curHeader;
    u8 curRoom;
} SceneContext;

/* Scene changes. An actor (a door, an exit) asks with Play_SetTransition; the
 * change itself runs at the start of Play_Update, never inside an actor's update. */
typedef enum TransitionState
{
    TRANS_OFF,      // playing
    TRANS_START,    // asked for: the fade out starts next update
    TRANS_FADE_OUT, // to black
    TRANS_LOAD,     // black: this frame draws no world; the next update unloads and loads
    TRANS_FADE_IN,  // the new scene, from black
} TransitionState;

typedef enum TransitionFade
{
    TRANS_FADE_BLACK,
    TRANS_FADE_WHITE,
    TRANS_FADE_INSTANT, // no fade: one black frame
} TransitionFade;

typedef struct TransitionContext
{
    u8 state;        // TransitionState
    s16 nextScene;   // SCENE_*
    u8 nextEntrance; // the exit's spawn number, for the game's actors to read; SPAWN_NONE: none
    u8 nextHeader;   // the scene header to load
    u8 fadeType;     // TransitionFade
    u8 fadeSpeed;    // alpha a tick (20 a second): 25 = half a second
    u8 fadeTime;     // this change only: animation frames (30 a second) until it is black.
                     // 0: fadeSpeed. Set it after Play_SetTransition, which clears it
    f32 fadeOut;     // how far the fade out is, 0 to 255
    u8 count;        // scene changes since start (debug)
} TransitionContext;

#define MAX_LIGHTS 8

typedef struct
{
    nLight lights[MAX_LIGHTS];
    Vec3f ambientColor;
    Vec3f keyColor;
    Vec3f fillColor;
} LightingContext;

struct PlayState
{
    Game game;
    nCamera mainCam;
    u8 camId;
    // scene
    u8 sceneId;
    SceneContext scene;
    SceneCollision collision;
    ActorList actorList;
    Actor* player; // the player: the first actor whose profile has .type = ACTOR_CATEGORY_PLAYER
                   // (set by the engine at its spawn, NULL when none; the engine itself never uses it)
    ColliderContext colliders; // collision between actors (collider.h)
    Input input;
    f32 deltaTime;
    f32 fps;
    nMtx viewMatrix;
    LightingContext lights;
    FadeContext fade;
    CutscenePlayer cutscene;
    MessageContext message;
    HudContext hud; // HUD layouts from the editor (hud_layout.h)
    TransitionContext transition;
    EnvContext environment; // the scene's look now (environment.h)
};

PlayState* Play_Create();
/* Each frame, before Game_Update, on every platform: the real time since the last
 * frame. Sets deltaTime (20 per second, 1/3 at 60 fps) and fps. */
void Play_SetFrameTime(PlayState* play, f32 seconds);
void Play_Update(PlayState* play);
void Play_Init(PlayState* play);   // loads play->sceneId and spawns all its header's actors
/* The actor stands on an exit's floor: starts the scene change it names and
 * returns true. The engine calls it for no actor: the game's actors do (e.g. its player). */
bool Play_CheckExit(PlayState* play, Actor* actor);
void Play_Destroy(PlayState* play); // frees the scene and all in it, but KEEP actors / objects
/* asks for a scene change (ignored while one runs); fadeType: TransitionFade.
 * entrance: a spawn number for the game's actors (transition.nextEntrance),
 * SPAWN_NONE for none. Header 0. */
void Play_SetTransition(PlayState* play, s16 scene, u8 entrance, u8 fadeType);
/* the same, to any header: what an exit does */
void Play_SetTransitionEx(PlayState* play, s16 scene, u8 header, u8 entrance, u8 fadeType);
bool Play_InTransition(PlayState* play);
/* memory, for the debug line: heap bytes in use, and (3DS) linear / vram bytes free */
void Play_GetMemory(u32* heapUsed, u32* linearFree, u32* vramFree);
void Play_Draw(PlayState* play);

#endif