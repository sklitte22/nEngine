#pragma once

#include <vector>
#include "editor_math.hpp"

#define this _this
extern "C"
{
#include "camera.h"
};
#undef this

struct Inspector;

enum CutsceneActionType
{
    CUTSCENE_CAMERA_CUT,
    CUTSCENE_PLAY_ANIMATION,
    CUTSCENE_PLAY_SOUND,
    CUTSCENE_TRIGGER_EVENT
};

struct CutsceneAction
{
    CutsceneActionType type;
    int frame;
    int duration;
    char name[64];
    int targetId;
};

typedef struct TimeLine
{
    int startFrame;
    int endFrame;
    f32 curFrame;

    bool playing;

    int selectedCamPoint;
} TimeLine;

void DrawTimeline(Inspector* inspector);
void Scene_DrawCutsceneUI(Inspector* inspector);
void Cutscene_Update(Inspector* inspector);
void ResolveCamPointIds(Inspector* inspector);
/* The cutscene is being shown (played, or its timeline held): its camera
 * points are not drawn then, so the view is what the game shows. */
bool Cutscene_IsShowing(const Inspector* inspector);
unsigned int Cutscene_CueColor(int channel); // a cue channel's colour (ImU32)
/* a cue point being placed with the mouse (Cues > Place with mouse): true while
 * it takes the viewport's clicks (the selection gets none) */
bool CueEditor_UpdatePlacing(Inspector* inspector);