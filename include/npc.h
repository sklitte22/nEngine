#ifndef NPC_H
#define NPC_H

#include "raylib.h"
#include "types.h"
#include "gfx.h"

extern Shader shader0;

/* Lagrer overstyrt konstantfarge per stage (0..5) */
extern f32 gPcStageConstOverride[6][4];
extern u8   gPcStageConstOverrideMask[6];

static void PC_TevEnvSetStageColor(u8 stage, nColor color)
{
    if (stage >= 6)
    {
        return;
    }

    gPcStageConstOverride[stage][0] = color.r / 255.0f;
    gPcStageConstOverride[stage][1] = color.g / 255.0f;
    gPcStageConstOverride[stage][2] = color.b / 255.0f;
    gPcStageConstOverride[stage][3] = color.a / 255.0f;
    gPcStageConstOverrideMask[stage] = 1;
}

static void PC_TevEnvClearStageOverrides(void)
{
    for (int i = 0; i < 6; i++)
    {
        gPcStageConstOverrideMask[i] = 0;
    }
}

#endif