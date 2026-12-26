#include "debug_stats.h"
#include "game.h"
#include "play.h"
#include "debug.h"
#include "matrix.h"
#include "random.h"
#include "save.h"
#include "config/game.h" // the game project's settings (GAME/config/game.h)

/* Defaults for a config/game.h older than these settings. */
#ifndef GAME_START_HEADER
#define GAME_START_HEADER 0
#endif
#ifndef GAME_TEST_START
#define GAME_TEST_START 0
#endif
#ifndef GAME_FPS_PC
#define GAME_FPS_PC 60
#endif
#ifndef GAME_FPS_WII
#define GAME_FPS_WII 60
#endif
#ifndef GAME_FPS_3DS
#define GAME_FPS_3DS 60
#endif
#ifndef GAME_HUD_TOP
#define GAME_HUD_TOP "main"
#endif
#ifndef GAME_HUD_BOTTOM
#define GAME_HUD_BOTTOM "bottom"
#endif

/* The game's two HUDs (config/game.h, named in the HUD Editor): HUD_TOP and HUD_BOTTOM */
const char* Game_HudTopName(void)
{
    return GAME_HUD_TOP;
}
const char* Game_HudBottomName(void)
{
    return GAME_HUD_BOTTOM;
}

int Game_TargetFps(void)
{
#if defined(__3DS__)
    int fps = GAME_FPS_3DS;
#elif defined(__WII__)
    int fps = GAME_FPS_WII;
#else
    int fps = GAME_FPS_PC;
#endif
    return fps >= 10 && fps <= 240 ? fps : 60;
}

/* The test start (a debug start for trying out a scene) takes the start's place while it is on. */
#if GAME_TEST_START
#define START_SCENE GAME_TEST_SCENE
#define START_HEADER GAME_TEST_HEADER
#else
#define START_SCENE GAME_START_SCENE
#define START_HEADER GAME_START_HEADER
#endif

u8 ColorState[4];
s16 gStartSceneOverride = -1;
s16 gStartHeaderOverride = -1;
s16 gStartSpawnOverride = -1;
s16 gStartCutsceneOverride = -1;
u32 sRandomSeed = 1;

void Game_Init(GameState* state)
{
    PlayState* play = (PlayState*)state;

    play->fadeCtx.color.a = 255;
    Controller_Init(&play->input);

    state->backgroundColor = NCOLOR_BLUE;
    Hud_Init();

    // The game's two HUDs, made in the editor's HUD Editor (assets/hud/<name>.nhud)
    HudCtx_Init(&play->hudCtx);
    HudCtx_Load(&play->hudCtx, HUD_TOP);
    HudCtx_Load(&play->hudCtx, HUD_BOTTOM); // only the 3DS shows it (its bottom screen)

    // config/game.h: the start, or the test start while GAME_TEST_START is 1
    play->sceneId = START_SCENE;
    play->transitionCtx.nextHeader = START_HEADER;
    if (gStartSceneOverride >= 0 && gStartSceneOverride < SCENE_ID_MAX)
    {
        play->sceneId = gStartSceneOverride; // the editor's Play
        play->transitionCtx.nextHeader = gStartHeaderOverride >= 0 ? (u8)gStartHeaderOverride : 0;
        Debug_Log("Started by the editor: scene %d, header %d", play->sceneId, play->transitionCtx.nextHeader);
    }
    play->transitionCtx.nextEntrance = SPAWN_NONE;  // no exit brought us here
    if (gStartSpawnOverride >= 0 && gStartSpawnOverride < SPAWN_NONE)
    {
        play->transitionCtx.nextEntrance = (u8)gStartSpawnOverride; // the editor's Play: as if by this spawn
    }
#if GAME_TEST_START
    Debug_Log("TEST START: scene %d, header %d (config/game.h)", START_SCENE, START_HEADER);
#endif
    Play_Init(play);

    // the editor's "Play in game" of a cutscene: this one, not the header's start cutscene
    if (gStartCutsceneOverride >= 0)
    {
        Cutscene_Stop(play);
        Cutscene_Play(play, (u8)gStartCutsceneOverride);
        gStartCutsceneOverride = -1;
    }
}

void Game_Update(GameState* state)
{
    PlayState* play = (PlayState*)state;
    play->colCtx.activeDebugCount = 0;
    Mesh_ResetOrder();
    DebugStats_UpdateBegin();
    Play_Update(play);
    Fade_Update(play);
    DebugStats_UpdateEnd();
}

void Game_Draw(GameState* state)
{
    PlayState* play = (PlayState*)state;

    DebugStats_DrawBegin();
    if (play->transitionCtx.state == TRANS_LOAD || loadedScene == NULL)
    {
        DebugStats_DrawEnd();
        return; // black frame of a scene change: the old scene's meshes are let go of next
    }
    Nengine_SetLights(play);
    Play_Draw(play);
    Scene_Draw(play);
#ifdef __PC__
    Debug_DrawRaycasts(play);
#endif
    Actor_DrawAllActors(play);
    Mesh_SetSortCamera(play->mainCam.eye.x, play->mainCam.eye.y, play->mainCam.eye.z);
    Mesh_Rendering();
    DebugStats_DrawEnd();
}

void Game_Close(GameState* state)
{
}