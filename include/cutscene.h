#ifndef CUTSCENE_H
#define CUTSCENE_H

#include "types.h"
#include <stdbool.h>

typedef enum CamPointMode
{

    CAM_POINT_LERP,
    CAM_POINT_LERP_SMOOTH,
    CAM_POINT_INSTANT,
} CamPointMode;

typedef enum CutsceneCmdId
{
    CS_CMD_NONE,
    CS_CMD_UNUSED_1, // was Camera Shake (removed); the number stays so saved scenes keep their commands
    CS_CMD_FADE_IN,
    CS_CMD_FADE_OUT,
    CS_CMD_DIALOG,
    CS_CMD_UNUSED_5,  // was Play SFX (removed: Run Function plays sounds); the number stays
    CS_CMD_GRAYSCALE, // commands[0] -> commands[1] (percent) from frameStart to frameEnd; stays after
    CS_CMD_SET_FLAG,  // at frameStart: Flags_SetEvent(commands[0]); also when skipped
    CS_CMD_EVENT,     // at frameStart: the game's Cutscene_SetEventFunc(commands[0] = event, commands[1] = arg); also when skipped
    CS_CMD_RUN_FUNC,  // a C function from the game's tables/cs_func_table.h (see cs_func.h)
    CS_CMD_MAX
} CutsceneCmdId;

typedef struct CutsceneCamPoint
{
    s16 frame;
    Vec3f eye;
    Vec3f at;
    u8 mode; // CamPointMode: how the camera gets here from the point before
    f32 fov; // the camera's fov at this point; 0 = leave it as it is
#ifdef __EDITOR__
    int id;
#endif
} CutsceneCamPoint;

/* Where the camera is between two points: t (0..1) from a to b, as b's mode
 * says (Lerp: even speed, Lerp Smooth: slow at both ends). */
static inline f32 Cutscene_CamT(const CutsceneCamPoint* a, const CutsceneCamPoint* b, f32 frame)
{
    f32 duration = (f32)(b->frame - a->frame);
    f32 t = duration > 0.0f ? (frame - a->frame) / duration : 1.0f;
    if (t < 0.0f)
        t = 0.0f;
    if (t > 1.0f)
        t = 1.0f;
    if (b->mode == CAM_POINT_LERP_SMOOTH)
        t = t * t * (3.0f - 2.0f * t); // ease in and out
    return t;
}

/* The fov between two points (fov 0 = not set: the other point's, or none). Returns false when neither has one. */
static inline bool Cutscene_CamFov(const CutsceneCamPoint* a, const CutsceneCamPoint* b, f32 t, f32* fov)
{
    if (a->fov > 0.0f && b->fov > 0.0f)
        *fov = a->fov + (b->fov - a->fov) * t;
    else if (b->fov > 0.0f)
        *fov = b->fov;
    else if (a->fov > 0.0f)
        *fov = a->fov;
    else
        return false;
    return true;
}

/* Cues: a cutscene's global cue channels (play->cutsceneCtx.cues[0..7]). The
 * game decides what each channel is for; an actor reads the one it wants:
 *
 *   const CutsceneCue* cue = Cutscene_GetCue(play, 0);
 *   if (cue->value != 0) {             // channel 0 has something for me
 *       this->actor.world.pos = cue->pos;
 *       this->actor.world.rot = cue->rot;
 *       if (cue->value == 2) ...       // e.g. 1 walk, 2 wave: the game's own numbers
 *       return;                        // not its own movement while the cutscene leads
 *   }
 *
 * A channel is its points (CutsceneCuePoint) in frame order. Before its first
 * point, and when no cutscene plays, the value is 0. From a point on, value is
 * that point's; pos and rot go from it to the channel's next point as that
 * point's mode says (like the camera points). After the last point it stays.
 * When the cutscene ends or is skipped, the actors get the last points for one
 * more frame (so they stand where the cutscene left them), then 0. */
#define CS_CUE_CHANNELS 8

typedef struct CutsceneCuePoint
{
    s16 frame;
    u8 channel; // 0..CS_CUE_CHANNELS-1
    u8 mode;    // CamPointMode: how pos/rot get here from the channel's point before
    u16 value;  // 0 = no cue from here on (the actor does its own thing)
    Vec3f pos;
    Vec3s rot;  // as an actor's world.rot (0x8000 = 180 degrees)
} CutsceneCuePoint;

typedef struct CutsceneCue
{
    u16 value;    // 0: nothing for this channel now
    Vec3f pos;
    Vec3s rot;
    bool changed; // value is not what it was last frame
} CutsceneCue;

/* Fade In / Fade Out: commands[0..2] are its colour (0..255 each; all 0 = black). */

typedef struct CutsceneCommands
{
#ifdef __EDITOR__
    char name[64];
#endif
    s16 id;
    u16 frameStart;
    u16 frameEnd;
    s16 commands[3];
} CutsceneCommands;

/* CutsceneData.flags */
#define CS_FLAG_NO_SKIP (1 << 0)     // START does not skip it
#define CS_FLAG_KEEP_CAMERA (1 << 1) // the camera stays at the last point when it ends (default: back where it was)

typedef struct CutsceneData
{
    u8 idx;
    u8 flags; // CS_FLAG_*
    char name[64];
    CutsceneCamPoint* camPoints;
    u16 camPointsCount;
    s16 frameDuration;
    s16 cmdCount;
    CutsceneCommands* csCmd;
    u16 cuePointsCount;
    CutsceneCuePoint* cuePoints; // sorted by channel, then frame
} CutsceneData;

typedef enum CutsceneState
{
    CUTSCENE_STATE_NONE,
    CUTSCENE_STATE_PLAY,
    CUTSCENE_STATE_PAUSE,
    CUTSCENE_STATE_SKIP,
    CUTSCENE_STATE_MAX
} CutsceneState;

#define CS_MAX_COMMANDS 256

typedef struct CutsceneContext
{
    CutsceneData* cutscene;
    f32 frame;
    u8 state;
    u8 index;   // which of the scene's cutscenes
    f32 speed;  // 1 = normal (the F1 tools slow it down); 0 counts as 1
    u8 fired[CS_MAX_COMMANDS / 8]; // the once-commands (Set Flag, Event) already done; Run Function: started
    u8 funcDone[CS_MAX_COMMANDS / 8]; // Run Function (every frame): its last call is made
    u8 camSaved;                   // the camera below is put back when the cutscene ends
    Vec3f savedEye;
    Vec3f savedAt;
    Vec3f savedUp;
    f32 savedFov;
    CutsceneCue cues[CS_CUE_CHANNELS]; // what the actors read (Cutscene_GetCue)
    u8 cuesHeld;                       // the cutscene ended: the last points stay for one frame
} CutsceneContext;

typedef struct PlayState PlayState;

/* What a cutscene's Event command calls: the game's code decides what an event
 * number does (give an item, move an actor...). It also runs when the cutscene
 * is skipped, so what the player gets is never lost.
 *
 *   static void MyGame_CutsceneEvent(PlayState* play, s16 event, s16 arg) {
 *       if (event == 1) { Inventory_Give(arg); }
 *   }
 *   Cutscene_SetEventFunc(MyGame_CutsceneEvent);   // once, at the start */
typedef void (*CutsceneEventFunc)(PlayState* play, s16 event, s16 arg);
void Cutscene_SetEventFunc(CutsceneEventFunc func);

void Cutscene_Update(PlayState* play);
void Cutscene_Play(PlayState* play, u8 index);
/* the header's start cutscene for the spawn the player came in by (the editor:
 * Scene Header > Start cutscenes), if any; Play_Init calls it */
void Cutscene_PlayStart(PlayState* play);
/* to the end at once: every Set Flag and Event not done yet is done, fades and
 * grayscale end as they would, open text is closed. START does it too, unless
 * the cutscene is marked "Can't skip". */
void Cutscene_Skip(PlayState* play);
void Cutscene_Stop(PlayState* play); // just stop (the F1 tools): nothing more is done
bool Cutscene_IsPlaying(PlayState* play);
/* the grayscale (0..1) the cutscene's Grayscale commands give at a frame,
 * or -1 if none has started by then (the game and the editor's timeline) */
f32 Cutscene_GrayscaleAt(const CutsceneData* cutscene, f32 frame);

/* a cue channel (0..CS_CUE_CHANNELS-1); never NULL: value 0 = nothing now */
const CutsceneCue* Cutscene_GetCue(PlayState* play, int channel);
/* the cue channels at a frame (the game, and the editor's preview); changed is
 * set against what *cues held before */
void Cutscene_CuesAt(const CutsceneData* cutscene, f32 frame, CutsceneCue cues[CS_CUE_CHANNELS]);
/* sort a cutscene's cue points by channel, then frame (the editor, after a change) */
void Cutscene_SortCuePoints(CutsceneData* cutscene);

#endif