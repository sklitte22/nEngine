#ifndef PC_DEVTOOLS_H
#define PC_DEVTOOLS_H

/*
 * PC dev tools: an ImGui window inside the real game (F1). Pause/step, actors
 * (pick, edit, spawn, destroy), camera (fov, free camera), collision view, HUD.
 * PC only; the Wii and 3DS builds never see this.
 */

#include "types.h"
#include "actor_debug.h"

#ifdef __cplusplus
extern "C" {
#endif

struct PlayState;

/* DevField, DevActorFields: include/actor_debug.h */

u32 DevTools_CPlayStateSize(void);
u32 DevTools_CPlayStateLastOffset(void);
u32 DevTools_CActorSize(void);

void DevTools_Init(void);
void DevTools_Shutdown(void);

/* Before Game_Update: returns 0 while paused (unless stepping one frame). */
int DevTools_BeginUpdate(struct PlayState* play);
/* After Game_Update: free camera, picking. */
void DevTools_EndUpdate(struct PlayState* play);
/* Inside BeginMode3D, after Game_Draw: collision, actor markers. */
void DevTools_Draw3D(struct PlayState* play);
/* After the HUD, before EndDrawing: the window. */
void DevTools_DrawUI(struct PlayState* play);

#ifdef __cplusplus
}
#endif

#endif
