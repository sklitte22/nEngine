#ifndef GAME_H
#define GAME_H

#include <stdint.h>
#include "gfx.h"
#include "hud.h"
#include "object.h"
#include "lights.h"

typedef struct Game
{
    nColor backgroundColor;
    f32 updateTimer;
} Game;



#define NCOLOR_WHITE ((nColor){ 255, 255, 255, 255 })
#define NCOLOR_BLACK ((nColor){ 0, 0, 0, 255 })
#define NCOLOR_RED ((nColor){ 255, 0, 0, 255 })
#define NCOLOR_GREEN ((nColor){ 0, 255, 0, 255 })
#define NCOLOR_BLUE ((nColor){ 0, 0, 255, 255 })
#define NCOLOR_SKY ((nColor){ 104, 176, 216, 255 })

// Ta inn Game* i funksjonene
void Game_Init(Game* state);
/* The frame rate cap for this platform: config/game.h GAME_FPS_PC / _WII / _3DS
 * (60 or 30; 60 when not set). The game runs on delta time: same speed at both. */
int Game_TargetFps(void);
void Game_Update(Game* state);
void Game_Draw(Game* state);
void Game_Close(Game* state);

/* Set before Game_Init to start somewhere else than config/game.h: the
 * editor's Play (PC: --scene N --header H --spawn S --cutscene C). -1: config/game.h,
 * no spawn, the header's own start cutscene. */
extern s16 gStartSceneOverride;
extern s16 gStartHeaderOverride;
extern s16 gStartSpawnOverride;
extern s16 gStartCutsceneOverride;

#endif