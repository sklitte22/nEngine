#ifndef POSTFX_H
#define POSTFX_H

#include "gfx.h"
#include <stdbool.h>

/* Screen effects. After the world is drawn (before the HUD and the text) the
 * picture becomes a texture and a quad over the whole screen is drawn with a
 * material: its TEV stages read the picture as texture 0. So an effect is a
 * plain nMaterial (3DS stages for 3DS and PC, an nWiiMaterial for the Wii,
 * or the Wii translates the 3DS stages).
 *
 *   PostFx_Grayscale(1.0f);   // all gray (0.5f = half the color gone)
 *   PostFx_Set(&myMaterial);  // an effect of your own: texture 0 = the screen
 *   PostFx_Off();
 *
 * Costs one copy of the screen and one full-screen quad a frame while on;
 * nothing while off. */
void PostFx_Set(nMaterial* mat); // NULL = off
void PostFx_Off(void);
nMaterial* PostFx_Get(void);     // the effect on now, or NULL

/* built-in: gray by luminance (0.30 R + 0.59 G + 0.11 B), mixed with the
 * picture by amount (0 = the picture, 1 = all gray) */
void PostFx_Grayscale(f32 amount);
nMaterial* PostFx_GrayscaleMaterial(void);

/* built-in: bloom. What is brighter than threshold (0..1) glows: it is cut out
 * at half size, made smaller and softer three times (1/4, 1/8, 1/16) and added
 * back over the picture, intensity strong (0 = off, 1 = normal, up to 2).
 * Works with or without an effect from PostFx_Set (that one goes first).
 *
 * The scene sets it: each env of a header has its bloom (editor: Scene Header >
 * env > Bloom), mixed like its colors when the env changes. Code can take over
 * for a while, then give it back to the env:
 *
 *   PostFx_Bloom(0.3f, 2.0f);  // a flash: this, whatever the env says
 *   PostFx_BloomOff();         // none, whatever the env says
 *   PostFx_BloomRelease();     // the env's again */
void PostFx_Bloom(f32 threshold, f32 intensity);
void PostFx_BloomOff(void);
void PostFx_BloomRelease(void);
bool PostFx_BloomOn(void);
void PostFx_EnvBloom(bool on, f32 threshold, f32 intensity); // the env's (environment.c, the editor)

bool PostFx_Active(void); // an effect or bloom: the world goes to a texture

/* After a platform has the picture as a texture: the effect and bloom, using
 * the platform's Platform_Pfx_* below (postfx.c). */
void PostFx_Compose(nTex* scene);

/* What each platform gives PostFx_Compose (in its *_gfx.c):
 *   Platform_Pfx_Level(n): a texture 1/2^n of the screen (n = 1..4) to draw into
 *   Platform_Pfx_Pass(src, n, mat): src, all of it, through mat into level n
 *   Platform_Pfx_Screen(src, mat, add): src over the whole screen; add = added
 *     to what is there (ONE + ONE), else in its place
 * mat's texture 0 is set to src. */
#define POSTFX_LEVELS 4
nTex* Platform_Pfx_Level(int level);
void Platform_Pfx_Pass(nTex* src, int level, nMaterial* mat);
void Platform_Pfx_Screen(nTex* src, nMaterial* mat, bool add);

/* Each platform's main loop, around the world (not the HUD):
 *   if Platform_PostFx_Begin() the world is drawn into the screen texture;
 *   Platform_PostFx_End() then draws the effect to the screen. */
#ifdef __3DS__
bool Platform_PostFx_Begin(void* screenTarget, u32 clearColor); // C3D_RenderTarget*
#else
bool Platform_PostFx_Begin(void);
#endif
void Platform_PostFx_End(void);

#endif
