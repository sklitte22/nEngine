#include "music.h"
#include "debug_stats.h"
#ifdef __3DS__
#include <citro3d.h>
#endif
#include "play.h"
#include "postfx.h"
#include <stdlib.h>
#include "actor.h"
#include "audio.h"
#include "save.h"
#include "fault.h"
#include <string.h>
#include <stdio.h>
#ifdef __3DS__
#include <3ds.h>
#include <malloc.h>
#endif
#ifdef __WII__
#include <malloc.h>
#endif
#if defined(__PC__) && defined(__APPLE__)
#include <malloc/malloc.h>
#elif defined(__PC__)
#include <malloc.h>
#endif

CollisionHeader* GetCollisionHeader(nMap* map)
{
    if (map == NULL)
    {
        return NULL;
    }

    CollisionHeader* header = &map->collisionHeader;

    header->triangleCount = map->header.triangleCount;
    header->surfaceCount = map->header.surfaceCount;

    header->triangles = map->triangles;

    header->maxBounds = (Vec3s){
        map->header.maxBounds[0],
        map->header.maxBounds[1],
        map->header.maxBounds[2]
    };

    header->minBounds = (Vec3s){
        map->header.minBounds[0],
        map->header.minBounds[1],
        map->header.minBounds[2]
    };

    return header;
}


static const char* Play_SceneName(s16 scene)
{
    if (scene < 0 || scene >= SCENE_ID_MAX || gSceneTable[scene].name == NULL)
    {
        return "?";
    }
    return gSceneTable[scene].name;
}

void Play_Init(PlayState* play)
{
    Scene_Load(play, play->sceneId);
    if (loadedScene == NULL)
    {
        Debug_Log("Play_Init: scene %d did not load", play->sceneId);
        Fault_Show("Scene did not load",
                   "Scene %d (%s) could not be loaded. Is it exported, and is its file in the scene table?",
                   play->sceneId, Play_SceneName(play->sceneId));
        return;
    }
    u8 headerIdx = play->transition.nextHeader;
    if (headerIdx >= loadedScene->headerCount)
    {
        // headers count from 0: say which numbers there are, not only how many
        int count = loadedScene->headerCount;
        char have[64];
        if (count == 1)
        {
            snprintf(have, sizeof(have), "only 1 header: header 0");
        }
        else
        {
            snprintf(have, sizeof(have), "%d headers: header 0 to %d", count, count - 1);
        }
        Fault_Show("Missing header",
                   "Scene %d (%s) has %s.\n\n"
                   "Header %d was asked for, but it does not exist!\n\n",
                   play->sceneId, Play_SceneName(play->sceneId), have, headerIdx);
        headerIdx = 0;
    }
    play->scene.curHeader = headerIdx;
    const SceneHeader* header = &loadedScene->header[headerIdx];
    if (header->cameraCount == 0)
    {
        // The engine follows no player: what the game shows comes from the scene's camera.
        Fault_Show("No camera",
                   "Scene %d (%s), header %d has no camera.\n\n"
                   "Every scene needs a scene camera: add one in the editor\n"
                   "(camera 0 is the one the game starts with), save and build again.",
                   play->sceneId, Play_SceneName(play->sceneId), headerIdx);
    }

    CollisionHeader* colHeader = GetCollisionHeader(loadedScene->map);
    if (colHeader != NULL)
    {
        play->collision.colHeader = colHeader;
    }

    Collision_Init(play);
    Scene_Init(play);

    // The header's music (editor: Scene Header > Music). The same song already
    // playing goes on through the scene change.
    if (loadedScene->header != NULL && play->scene.curHeader < loadedScene->headerCount)
    {
        const SceneHeader* hd = &loadedScene->header[play->scene.curHeader];
        if (hd->musicMode == MUSIC_SET)
        {
            Music_Play(hd->music, 0);
        }
        else if (hd->musicMode == MUSIC_SILENT)
        {
            Music_Stop(500);
        }
    }
    Environment_Init(play);
    Camera_Init(play);
    Cutscene_PlayStart(play); // the header's start cutscene for this spawn (editor: Scene Header)
    Message_Init(play);

    // Every actor of the header, as placed: the engine looks for no player. An actor
    // that should not be here (e.g. a Player at another spawn) removes itself: Actor_Kill.
    // (the actor list starts empty: Play_Create; KEEP actors from the last scene stay in it)
    for (int16_t i = 0; i < header->actorCount; i++)
    {
        const ActorSpawns* actor = &header->actors[i];
        Actor* kept = Actor_IsKept(actor->id) ? Actor_Find(play, actor->id) : NULL;
        if (kept != NULL)
        {
            // already here from the last scene: to the new scene's spot
            kept->world.pos = kept->home.pos = actor->pos;
            kept->world.rot.y = kept->shape.rot.y = actor->rot.y;
            continue;
        }
        Vec3f pos = {
            actor->pos.x,
            actor->pos.y,
            actor->pos.z
        };
        Actor_Spawn(
            play,
            actor->id,
            &pos,
            actor->rot.x,
            actor->rot.y,
            actor->rot.z,
            actor->param[0],
            actor->param[1]);
    }

    play->fade.state = FADE_STATE_IN;
}

bool Play_CheckExit(PlayState* play, Actor* actor)
{
    if (actor == NULL || loadedScene == NULL || loadedScene->exitCount == 0 || play->transition.state != TRANS_OFF)
    {
        return false;
    }
    if (actor->floorPoly == NULL || !(actor->collisionFlags & ACTOR_ON_GROUND) || play->collision.polys == NULL)
    {
        return false;
    }
    int tri = (int)(actor->floorPoly - play->collision.polys);
    const SceneExit* exit = Scene_GetTriangleExit(loadedScene, play->collision.colHeader, tri);
    if (exit == NULL)
    {
        return false;
    }
    if (exit->scene < 0 || exit->scene >= SCENE_ID_MAX)
    {
        Fault_Show("Bad exit",
                   "Scene %d (%s) has an exit to scene %d, which is not in the scene table.",
                   play->sceneId, Play_SceneName(play->sceneId), exit->scene);
        return false;
    }
    Play_SetTransitionEx(play, exit->scene, exit->header, exit->spawn, exit->fade);
    return true;
}

void Play_Destroy(PlayState* play)
{
    play->cutscene = (CutscenePlayer){ 0 }; // it points into the scene's cutscenes
    Actor_DestroyAll(play, true);
    Object_UnloadScene();
    Collision_Destroy(&play->collision);
    Scene_Free(loadedScene);
    play->scene.loadedScene = NULL;
}

void Play_SetTransition(PlayState* play, s16 scene, u8 entrance, u8 fadeType)
{
    Play_SetTransitionEx(play, scene, 0, entrance, fadeType);
}

void Play_SetTransitionEx(PlayState* play, s16 scene, u8 header, u8 entrance, u8 fadeType)
{
    TransitionContext* t = &play->transition;
    if (t->state != TRANS_OFF || scene < 0 || scene >= SCENE_ID_MAX)
    {
        return; // one at a time (two doors on one frame)
    }
    t->state = TRANS_START;
    t->nextScene = scene;
    t->nextEntrance = entrance;
    t->nextHeader = header;
    t->fadeType = fadeType;
    t->fadeTime = 0;
    t->fadeOut = 0.0f;
    if (t->fadeSpeed == 0)
    {
        t->fadeSpeed = 25;
    }
}

bool Play_InTransition(PlayState* play)
{
    return play->transition.state != TRANS_OFF;
}

void Play_GetMemory(u32* heapUsed, u32* linearFree, u32* vramFree)
{
    *heapUsed = *linearFree = *vramFree = 0;
#if defined(__3DS__) || defined(__WII__)
    *heapUsed = (u32)mallinfo().uordblks;
#elif defined(__PC__) && defined(__APPLE__)
    malloc_statistics_t st;
    malloc_zone_statistics(NULL, &st);
    *heapUsed = (u32)st.size_in_use;
#elif defined(__PC__)
    *heapUsed = (u32)mallinfo().uordblks;
#endif
#ifdef __3DS__
    *linearFree = (u32)linearSpaceFree();
    *vramFree = (u32)vramSpaceFree();
#endif
}

/* The scene change, step by step. Before the actors: they never run while
 * their scene goes away. */
static void Play_UpdateTransition(PlayState* play)
{
    TransitionContext* t = &play->transition;
    FadeContext* fade = &play->fade;
    s32 step = (s32)(t->fadeSpeed * play->deltaTime + 0.5f);
    if (step < 1)
    {
        step = 1;
    }
    switch (t->state)
    {
        case TRANS_OFF:
            return;
        case TRANS_START:
            fade->state = FADE_STATE_HALT; // the transition moves the alpha, not Fade_Update
            fade->color = t->fadeType == TRANS_FADE_WHITE ? (nColor){ 255, 255, 255, fade->color.a }
                                                          : (nColor){ 0, 0, 0, fade->color.a };
            t->state = t->fadeType == TRANS_FADE_INSTANT ? TRANS_LOAD : TRANS_FADE_OUT;
            if (t->state == TRANS_LOAD)
            {
                fade->color.a = 255;
            }
            break;
        case TRANS_FADE_OUT:
            if (t->fadeTime != 0)
            {
                // 1.5 animation frames a tick; a slow fade is less than one alpha a frame
                t->fadeOut += 255.0f * 1.5f * play->deltaTime / t->fadeTime;
                fade->color.a = (u8)(t->fadeOut >= 255.0f ? 255.0f : t->fadeOut);
            }
            else
            {
                fade->color.a = (u8)(fade->color.a + step > 255 ? 255 : fade->color.a + step);
            }
            if (fade->color.a == 255)
            {
                t->state = TRANS_LOAD; // this frame draws black only: the GPU lets go of the old scene
            }
            break;
        case TRANS_LOAD:
        {
            u32 before, lin, vram;
            Play_GetMemory(&before, &lin, &vram);
            Play_Destroy(play);
            u32 between;
            Play_GetMemory(&between, &lin, &vram);
            play->sceneId = (u8)t->nextScene;
            Play_Init(play);
            u32 after;
            Play_GetMemory(&after, &lin, &vram);
            t->count++;
            Debug_Log("scene change %d -> scene %d: heap %u -> %u (empty) -> %u", t->count, play->sceneId, before, between, after);
            fade->state = FADE_STATE_HALT;
            fade->color.a = 255;
            t->state = TRANS_FADE_IN;
            break;
        }
        case TRANS_FADE_IN:
            fade->color.a = (u8)(fade->color.a < step ? 0 : fade->color.a - step);
            if (fade->color.a == 0)
            {
                fade->state = FADE_STATE_NONE;
                t->state = TRANS_OFF;
            }
            break;
    }
}

PlayState* Play_Create()
{
    PlayState* play = calloc(1, sizeof(PlayState));
    return play;
}

void Play_SetFrameTime(PlayState* play, f32 seconds)
{
    if (!(seconds > 0.0f))
    {
        seconds = 1.0f / 60.0f;
    }
    if (seconds > 0.1f)
    {
        seconds = 0.1f; // a hitch (loading, a breakpoint) must not become a jump
    }
    play->fps = 1.0f / seconds;
    play->deltaTime = seconds * 20.0f; // same speed in real time on Wii, 3DS and PC, at any frame rate
}

// Audio cost on screen: under the stats overlay when it is full (debug_stats.h).
// A debug text row is 10 units and the letters 16: two rows a line, so they have room.
#define AUDIO_DEBUG_ROW(line) (17 + (line) * 2)

static void Play_AudioDebug(PlayState* play)
{
    (void)play;
    if (gDebugOverlay != DEBUG_OVERLAY_FULL)
    {
        return;
    }

    AudioStats st;
    Audio_GetStats(&st);
    // green: fine, yellow: watch it, red: too much for one core's spare time
    f32 r = st.cpuPeakPercent < 25.0f ? 0 : 255;
    f32 g = st.cpuPeakPercent < 50.0f ? 255 : 0;
    Debug_Text(1, AUDIO_DEBUG_ROW(0), r, g, 0, "AUDIO cpu %.1f%% peak %.1f%%%s", st.cpuPercent, st.cpuPeakPercent, st.output ? "" : " (no out)");
    Debug_Text(1, AUDIO_DEBUG_ROW(1), 255, 255, 255, "voices %d peak %d steal %u", st.voices, st.voicesPeak, st.voiceSteals);
    Debug_Text(1, AUDIO_DEBUG_ROW(2), 255, 255, 255, "pcm %uK smp %d fnt %d seq %d", st.sampleBytes / 1024, st.samples, st.fonts, st.sequences);
    if (st.lastLoad[0])
    {
        bool hitch = st.lastLoadMs > 50; // orange: the game stood still that long
        Debug_Text(1, AUDIO_DEBUG_ROW(3), 255, hitch ? 160 : 255, hitch ? 0 : 255, "load %s %ums", st.lastLoad, st.lastLoadMs);
    }
    if (st.pack != NULL)
    {
        Debug_Text(1, AUDIO_DEBUG_ROW(6), 160, 255, 160, "pack: %s", st.pack);
    }
    if (!st.output && st.outputError[0])
    {
        Debug_Text(1, AUDIO_DEBUG_ROW(5), 255, 64, 64, "no sound: %s", st.outputError);
    }
    if (st.clipped || st.loadFailures)
    {
        Debug_Text(1, AUDIO_DEBUG_ROW(4), 255, 64, 64, "clipped %u  load fail %u", st.clipped, st.loadFailures);
    }
}

void Play_Update(PlayState* play)
{
    // During a scene change the actors get no input. The real one is kept for the
    // next Controller_Update, so held buttons are not "pressed" again after it.
    static ControllerInputs sHeldCur;
    static bool sInputHidden = false;
    if (sInputHidden)
    {
        play->input.cur = sHeldCur;
        sInputHidden = false;
    }
    Controller_Update(&play->input);
    DebugStats_Input(play); // L + R + ... (F4-F6 on PC): taken away from the game

    if (Fault_Active())
    {
        return; // the crash screen: the game has stopped
    }

    Play_UpdateTransition(play);
    if (play->transition.state == TRANS_LOAD)
    {
        return; // black frame: nothing of the old scene runs or draws
    }

    if (play->transition.state != TRANS_OFF)
    {
        sHeldCur = play->input.cur;
        sInputHidden = true;
        memset(&play->input.cur, 0, sizeof(play->input.cur));
        memset(&play->input.press, 0, sizeof(play->input.press));
        memset(&play->input.rel, 0, sizeof(play->input.rel));
    }
    Camera_Update(play, &play->mainCam);
    Audio_SetListener(&play->mainCam.eye, &play->mainCam.at, &play->mainCam.up);
    Actor_UpdateAllActors(play);
    Scene_Update(play);
    Cutscene_Update(play);
    Message_Update(play);
    Environment_Update(play);
    Play_AudioDebug(play);
    DebugStats_Draw(play);
}

void Play_Draw(PlayState* play)
{
    Environment_Draw(play);
}