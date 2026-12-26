#include "cutscene.h"

#include "play.h"
#include "postfx.h"
#include "save.h"
#include "input.h"
#include "scene.h"
#include "cs_func.h"

#include <string.h>
#include <stdlib.h>

static bool sCutsceneGray = false; // a Grayscale command changed it: back to none at the end

f32 Cutscene_GrayscaleAt(const CutsceneData* cutscene, f32 frame)
{
    f32 value = -1.0f;
    u16 latest = 0;
    if (cutscene == NULL || cutscene->csCmd == NULL)
    {
        return value;
    }
    // the last command that has started wins
    for (int i = 0; i < (int)cutscene->cmdCount; i++)
    {
        const CutsceneCommands* cmd = &cutscene->csCmd[i];
        if (cmd->id != CS_CMD_GRAYSCALE || frame < (f32)cmd->frameStart || (value >= 0.0f && cmd->frameStart < latest))
        {
            continue;
        }
        f32 from = cmd->commands[0] / 100.0f;
        f32 to = cmd->commands[1] / 100.0f;
        f32 t = (cmd->frameEnd > cmd->frameStart) ? (frame - cmd->frameStart) / (f32)(cmd->frameEnd - cmd->frameStart) : 1.0f;
        t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
        value = from + (to - from) * t;
        latest = cmd->frameStart;
    }
    return value;
}

/* ---------------------------------------------------------------- cues */

static s16 LerpAngle(s16 a, s16 b, f32 t)
{
    s16 diff = (s16)(b - a); // the short way round
    return (s16)(a + (s16)(diff * t));
}

void Cutscene_CuesAt(const CutsceneData* cutscene, f32 frame, CutsceneCue cues[CS_CUE_CHANNELS])
{
    for (int c = 0; c < CS_CUE_CHANNELS; c++)
    {
        const CutsceneCuePoint* prev = NULL;
        const CutsceneCuePoint* next = NULL;
        for (int i = 0; cutscene != NULL && cutscene->cuePoints != NULL && i < (int)cutscene->cuePointsCount; i++)
        {
            const CutsceneCuePoint* p = &cutscene->cuePoints[i];
            if (p->channel != c)
                continue;
            if ((f32)p->frame <= frame)
            {
                if (prev == NULL || p->frame >= prev->frame)
                    prev = p;
            }
            else if (next == NULL || p->frame < next->frame)
            {
                next = p;
            }
        }

        CutsceneCue* cue = &cues[c];
        u16 old = cue->value;
        if (prev == NULL)
        {
            cue->value = 0; // the channel has not started
        }
        else
        {
            cue->value = prev->value;
            cue->pos = prev->pos;
            cue->rot = prev->rot;
            if (next != NULL && next->mode != CAM_POINT_INSTANT && next->frame > prev->frame)
            {
                f32 t = (frame - prev->frame) / (f32)(next->frame - prev->frame);
                t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
                if (next->mode == CAM_POINT_LERP_SMOOTH)
                    t = t * t * (3.0f - 2.0f * t);
                cue->pos = Vec3f_Lerp(prev->pos, next->pos, t);
                cue->rot.x = LerpAngle(prev->rot.x, next->rot.x, t);
                cue->rot.y = LerpAngle(prev->rot.y, next->rot.y, t);
                cue->rot.z = LerpAngle(prev->rot.z, next->rot.z, t);
            }
        }
        cue->changed = cue->value != old;
    }
}

static int CompareCuePoints(const void* a, const void* b)
{
    const CutsceneCuePoint* p = (const CutsceneCuePoint*)a;
    const CutsceneCuePoint* q = (const CutsceneCuePoint*)b;
    if (p->channel != q->channel)
        return (int)p->channel - (int)q->channel;
    return (int)p->frame - (int)q->frame;
}

void Cutscene_SortCuePoints(CutsceneData* cutscene)
{
    if (cutscene != NULL && cutscene->cuePoints != NULL && cutscene->cuePointsCount > 1)
        qsort(cutscene->cuePoints, cutscene->cuePointsCount, sizeof(CutsceneCuePoint), CompareCuePoints);
}

const CutsceneCue* Cutscene_GetCue(PlayState* play, int channel)
{
    static const CutsceneCue sNone = { 0 };
    if (play == NULL || channel < 0 || channel >= CS_CUE_CHANNELS)
        return &sNone;
    return &play->cutsceneCtx.cues[channel];
}

/* No cutscene: the cues go to 0 (changed is set for one frame), but the frame
 * after one ended they keep its last points (cuesHeld). */
static void Cutscene_ClearCues(CutsceneContext* ctx)
{
    if (ctx->cuesHeld)
    {
        ctx->cuesHeld = 0;
        return;
    }
    for (int c = 0; c < CS_CUE_CHANNELS; c++)
    {
        ctx->cues[c].changed = ctx->cues[c].value != 0;
        ctx->cues[c].value = 0;
    }
}

static void Cutscene_EndGrayscale(void)
{
    if (sCutsceneGray)
    {
        PostFx_Grayscale(0.0f);
        sCutsceneGray = false;
    }
}

void Cutscene_UpdateCam(PlayState* play)
{
    CutsceneData* cutscene = play->cutsceneCtx.cutscene;
    f32 frame = play->cutsceneCtx.frame;

    if (cutscene->camPointsCount <= 0)
    {
        return;
    }

    for (int i = 0; i < cutscene->camPointsCount - 1; i++)
    {
        CutsceneCamPoint* a = &cutscene->camPoints[i];
        CutsceneCamPoint* b = &cutscene->camPoints[i + 1];

        if (b->mode != CAM_POINT_INSTANT)
        {
            if (frame >= a->frame && frame <= b->frame)
            {
                f32 t = Cutscene_CamT(a, b, frame);
                nCamera* cam = &play->mainCam;
                cam->eye = Vec3f_Lerp(a->eye, b->eye, t);
                cam->at = Vec3f_Lerp(a->at, b->at, t);
                f32 fov;
                if (Cutscene_CamFov(a, b, t, &fov))
                {
                    cam->fov = fov;
                }
                return;
            }
        }
    }

    CutsceneCamPoint* last = &cutscene->camPoints[cutscene->camPointsCount - 1];
    if (frame >= last->frame)
    {
        nCamera* camMain = &play->mainCam;
        camMain->eye = last->eye;
        camMain->at = last->at;
        if (last->fov > 0.0f)
        {
            camMain->fov = last->fov;
        }
    }
}

static void Cutscene_ExecCommand(PlayState* play, CutsceneData* cutscene, CutsceneCommands* cmd, float curFrame)
{
    (void)cutscene;
    (void)curFrame;

    switch (cmd->id)
    {
        case CS_CMD_FADE_IN:
        {
            float t = Math_CalcT(curFrame, cmd->frameStart, cmd->frameEnd);
            float alphaFloat = 255.0f * (1.0f - t);
            play->fadeCtx.color = (nColor){ (u8)cmd->commands[0], (u8)cmd->commands[1], (u8)cmd->commands[2],
                                            (u8)(alphaFloat + 0.5f) };
            break;
        }

        case CS_CMD_FADE_OUT:
        {
            float t = Math_CalcT(curFrame, cmd->frameStart, cmd->frameEnd);
            float alphaFloat = 255.0f * t;
            play->fadeCtx.color = (nColor){ (u8)cmd->commands[0], (u8)cmd->commands[1], (u8)cmd->commands[2],
                                            (u8)(alphaFloat + 0.5f) };
            play->fadeCtx.state = FADE_STATE_HALT;
            break;
        }

        case CS_CMD_DIALOG:
        {
            if (play->messageCtx.textId != cmd->commands[0])
            {
                Message_Open(play, cmd->commands[0]);
            }
            break;
        }

        default:
            break;
    }
}

/* ---------------------------------------------------------------- once-commands */

static CutsceneEventFunc sEventFunc = NULL;

void Cutscene_SetEventFunc(CutsceneEventFunc func)
{
    sEventFunc = func;
}

static bool IsOnceCommand(const CutsceneCommands* cmd)
{
    return cmd->id == CS_CMD_SET_FLAG || cmd->id == CS_CMD_EVENT ||
           (cmd->id == CS_CMD_RUN_FUNC && cmd->commands[1] != CS_FUNC_EVERY_FRAME);
}

static bool Bit(const u8* bits, int i)
{
    return i < CS_MAX_COMMANDS && ((bits[i >> 3] >> (i & 7)) & 1);
}

static void SetBit(u8* bits, int i)
{
    if (i < CS_MAX_COMMANDS)
    {
        bits[i >> 3] |= (u8)(1 << (i & 7));
    }
}

/* Run Function: one call to the game's function. */
static void Cutscene_CallFunc(PlayState* play, const CutsceneCommands* cmd, f32 t, bool first, bool last, bool skipped)
{
    CsFunc func = CsFunc_Find(cmd->commands[0]);
    if (func == NULL)
    {
#ifdef __PC__
        if (first)
        {
            Debug_Log("Cutscene: Run Function %d is not in tables/cs_func_table.h (removed or renamed?)",
                      cmd->commands[0]);
        }
#endif
        return;
    }
    CsFuncArgs args;
    args.frame = play->cutsceneCtx.frame;
    args.t = t;
    args.arg = cmd->commands[2];
    args.frameStart = cmd->frameStart;
    args.frameEnd = cmd->frameEnd;
    args.first = first;
    args.last = last;
    args.skipped = skipped;
    func(play, &args);
}

/* Run Function, every frame: from frameStart to frameEnd; the last call (t = 1)
 * always comes, also when the frame jumps past the end or the cutscene ends first. */
static void Cutscene_RunEveryFrame(PlayState* play, int i, const CutsceneCommands* cmd, bool ended, bool skipped)
{
    CutsceneContext* ctx = &play->cutsceneCtx;
    if (i >= CS_MAX_COMMANDS || Bit(ctx->funcDone, i) || (!skipped && ctx->frame < (f32)cmd->frameStart))
    {
        return;
    }
    bool first = !Bit(ctx->fired, i);
    bool last = skipped || ended || ctx->frame >= (f32)cmd->frameEnd;
    f32 t = last ? 1.0f : Math_CalcT(ctx->frame, cmd->frameStart, cmd->frameEnd);
    SetBit(ctx->fired, i);
    if (last)
    {
        SetBit(ctx->funcDone, i);
    }
    Cutscene_CallFunc(play, cmd, t, first, last, skipped);
}

/* Set Flag and Event: done once, when the frame reaches frameStart (or on a skip). */
static void Cutscene_FireOnce(PlayState* play, int i, const CutsceneCommands* cmd)
{
    CutsceneContext* ctx = &play->cutsceneCtx;
    if (i >= CS_MAX_COMMANDS || (ctx->fired[i >> 3] >> (i & 7)) & 1)
    {
        return;
    }
    ctx->fired[i >> 3] |= (u8)(1 << (i & 7));
    if (cmd->id == CS_CMD_SET_FLAG)
    {
        Flags_SetEvent((u16)cmd->commands[0]);
    }
    else if (cmd->id == CS_CMD_EVENT && sEventFunc != NULL)
    {
        sEventFunc(play, cmd->commands[0], cmd->commands[1]);
    }
    else if (cmd->id == CS_CMD_RUN_FUNC)
    {
        Cutscene_CallFunc(play, cmd, 1.0f, true, true, ctx->state == CUTSCENE_STATE_SKIP);
    }
}

/* ---------------------------------------------------------------- play, stop, skip */

bool Cutscene_IsPlaying(PlayState* play)
{
    return play != NULL && play->cutsceneCtx.state == CUTSCENE_STATE_PLAY && play->cutsceneCtx.cutscene != NULL;
}

static void Cutscene_Finish(PlayState* play)
{
    CutsceneContext* ctx = &play->cutsceneCtx;
    if (ctx->camSaved)
    {
        // back where the camera was before the cutscene: a fixed camera never moves
        // there by itself, and a follow camera starts from its own place again
        nCamera* cam = &play->mainCam;
        cam->eye = ctx->savedEye;
        cam->at = ctx->savedAt;
        cam->up = ctx->savedUp;
        cam->fov = ctx->savedFov;
        ctx->camSaved = 0;
    }
    if (ctx->cutscene != NULL)
    {
        Cutscene_CuesAt(ctx->cutscene, ctx->frame, ctx->cues); // where it left them
        ctx->cuesHeld = 1;                                       // for one more frame
    }
    ctx->state = CUTSCENE_STATE_NONE;
    Cutscene_EndGrayscale();
}

void Cutscene_Stop(PlayState* play)
{
    if (play != NULL)
    {
        Cutscene_Finish(play);
    }
}

void Cutscene_Skip(PlayState* play)
{
    if (!Cutscene_IsPlaying(play))
    {
        return;
    }
    CutsceneContext* ctx = &play->cutsceneCtx;
    CutsceneData* cutscene = ctx->cutscene;
    int count = (cutscene->csCmd != NULL) ? cutscene->cmdCount : 0;
    if (count > CS_MAX_COMMANDS)
    {
        count = CS_MAX_COMMANDS;
    }

    ctx->state = CUTSCENE_STATE_SKIP; // Run Function calls see args->skipped

    // every command in the order of its start frame, as if played to the end
    u8 done[CS_MAX_COMMANDS / 8] = { 0 };
    for (int n = 0; n < count; n++)
    {
        int next = -1;
        for (int i = 0; i < count; i++)
        {
            if (!((done[i >> 3] >> (i & 7)) & 1) &&
                (next < 0 || cutscene->csCmd[i].frameStart < cutscene->csCmd[next].frameStart))
            {
                next = i;
            }
        }
        done[next >> 3] |= (u8)(1 << (next & 7));
        CutsceneCommands* cmd = &cutscene->csCmd[next];
        if (IsOnceCommand(cmd))
        {
            Cutscene_FireOnce(play, next, cmd); // what the player gets is never lost
        }
        else if (cmd->id == CS_CMD_RUN_FUNC)
        {
            Cutscene_RunEveryFrame(play, next, cmd, true, true); // its last call, at once
        }
        else if (cmd->id == CS_CMD_FADE_IN || cmd->id == CS_CMD_FADE_OUT)
        {
            Cutscene_ExecCommand(play, cutscene, cmd, (f32)cmd->frameEnd); // as it ends
        }
    }

    if (Message_IsOpen(play))
    {
        Message_CloseText(play); // its text is not read
    }
    ctx->frame = (f32)cutscene->frameDuration;
    Cutscene_UpdateCam(play);
    Cutscene_Finish(play);
}

void Cutscene_Update(PlayState* play)
{
    if (play == NULL || play->cutsceneCtx.cutscene == NULL)
    {
        if (play)
        {
            play->cutsceneCtx.state = CUTSCENE_STATE_NONE;
            Cutscene_ClearCues(&play->cutsceneCtx);
        }
        Cutscene_EndGrayscale();
        return;
    }

    if (play->cutsceneCtx.state != CUTSCENE_STATE_PLAY)
    {
        Cutscene_ClearCues(&play->cutsceneCtx);
        Cutscene_EndGrayscale(); // ended or stopped some other way
        return;
    }

    CutsceneContext* ctx = &play->cutsceneCtx;
    f32* frame = &ctx->frame;
    CutsceneData* cutscene = ctx->cutscene;

    // START skips (unless the cutscene is marked "Can't skip")
    if (!(cutscene->flags & CS_FLAG_NO_SKIP) && Input_Pressed(play, INPUT_SKIP))
    {
        Cutscene_Skip(play);
        return;
    }

    f32 step = play->deltaTime * (ctx->speed > 0.0f ? ctx->speed : 1.0f);

    bool haltedByDialog = false;
    f32 haltFrame = 0.0f;

    if (play->messageCtx.state != MSG_STATE_NONE && cutscene->csCmd != NULL && cutscene->cmdCount > 0)
    {
        for (int i = 0; i < (int)cutscene->cmdCount; i++)
        {
            CutsceneCommands* cmd = &cutscene->csCmd[i];

            if (cmd->id == CS_CMD_DIALOG && cmd->frameEnd > cmd->frameStart &&
                *frame >= (f32)cmd->frameStart && *frame <= (f32)cmd->frameEnd)
            {
                haltedByDialog = true;
                haltFrame = (f32)cmd->frameEnd;
                break;
            }
        }
    }

    bool ended = false;
    if (haltedByDialog)
    {
        if (*frame < haltFrame)
        {
            *frame += step;
            if (*frame > haltFrame)
            {
                *frame = haltFrame;
            }
        }
        else if (*frame > haltFrame)
        {
            *frame = haltFrame;
        }
    }
    else
    {
        *frame += step;
        if (*frame >= cutscene->frameDuration)
        {
            *frame = (f32)cutscene->frameDuration;
            ended = true;
        }
    }

    if (cutscene->csCmd != NULL && cutscene->cmdCount > 0)
    {
        for (int i = 0; i < (int)cutscene->cmdCount; i++)
        {
            CutsceneCommands* cmd = &cutscene->csCmd[i];
            if (IsOnceCommand(cmd))
            {
                if (*frame >= (f32)cmd->frameStart)
                {
                    Cutscene_FireOnce(play, i, cmd);
                }
            }
            else if (cmd->id == CS_CMD_RUN_FUNC)
            {
                Cutscene_RunEveryFrame(play, i, cmd, ended, false);
            }
            else if (*frame >= (f32)cmd->frameStart && *frame <= (f32)cmd->frameEnd)
            {
                Cutscene_ExecCommand(play, cutscene, cmd, *frame);
            }
        }
    }

    Cutscene_UpdateCam(play);
    Cutscene_CuesAt(cutscene, *frame, ctx->cues);

    f32 gray = Cutscene_GrayscaleAt(cutscene, *frame);
    if (gray >= 0.0f)
    {
        PostFx_Grayscale(gray);
        sCutsceneGray = true;
    }

    if (ended)
    {
        Cutscene_Finish(play); // the cutscene is over: no gray left behind
    }
}

void Cutscene_Play(PlayState* play, u8 index)
{
    if (play->cutsceneCtx.state != CUTSCENE_STATE_NONE)
    {
        return;
    }

    nScene* scene = loadedScene;

    if (scene == NULL || scene->cutscenes == NULL || index >= scene->cutsceneCount)
    {
        return;
    }

    CutsceneContext* ctx = &play->cutsceneCtx;
    f32 speed = ctx->speed;
    memset(ctx, 0, sizeof(*ctx));
    ctx->speed = speed; // the F1 tools' speed stays
    ctx->cutscene = &scene->cutscenes[index];
    ctx->index = index;
    ctx->state = CUTSCENE_STATE_PLAY;

    // a cutscene that moves the camera gives it back when it ends (unless "Keep camera")
    if (ctx->cutscene->camPointsCount > 0 && !(ctx->cutscene->flags & CS_FLAG_KEEP_CAMERA))
    {
        nCamera* cam = &play->mainCam;
        ctx->savedEye = cam->eye;
        ctx->savedAt = cam->at;
        ctx->savedUp = cam->up;
        ctx->savedFov = cam->fov;
        ctx->camSaved = 1;
    }
}

void Cutscene_PlayStart(PlayState* play)
{
    nScene* scene = loadedScene;
    if (scene == NULL || scene->header == NULL || play->sceneCtx.curHeader >= scene->headerCount)
    {
        return;
    }
    const SceneHeader* header = &scene->header[play->sceneCtx.curHeader];
    u8 spawn = play->transitionCtx.nextEntrance;
    for (int i = 0; i < header->startCsCount; i++)
    {
        const StartCutscene* sc = &header->startCs[i];
        if (sc->spawn != START_CS_ANY_SPAWN && sc->spawn != spawn)
        {
            continue;
        }
        if (sc->onceFlag != EVENT_FLAG_NONE)
        {
            if (Flags_GetEvent(sc->onceFlag))
            {
                continue; // seen already
            }
            Flags_SetEvent(sc->onceFlag);
        }
        Cutscene_Play(play, sc->cutscene);
        return;
    }
}
