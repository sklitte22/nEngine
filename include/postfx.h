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

/* built-in: color grading, a look over the whole picture:
 *   tint        multiplies each color (white = as it is; a warm or cold cast)
 *   contrast    0..2: 1 = as it is, below 1 flatter (towards mid gray), above harder
 *   saturation  0..2: 1 = as it is, 0 = gray, 2 = twice the color
 *   brightness  0..2: 1 = as it is
 * Like bloom, the scene sets it (editor: Scene Header > env > Color Grading),
 * mixed when the env changes, and code can take over:
 *
 *   PostFx_ColorGrade((nColor){ 255, 230, 200, 255 }, 1.15f, 0.8f, 1.0f); // warm, old film
 *   PostFx_ColorGradeOff();     // none, whatever the env says
 *   PostFx_ColorGradeRelease(); // the env's again
 *
 * One more full-screen pass is not needed: it is drawn in the pass that puts
 * the picture on the screen. An effect from PostFx_Set (and the grayscale)
 * takes its place while on. */
void PostFx_ColorGrade(nColor tint, f32 contrast, f32 saturation, f32 brightness);
void PostFx_ColorGradeOff(void);
void PostFx_ColorGradeRelease(void);
bool PostFx_ColorGradeOn(void);
nMaterial* PostFx_ColorGradeMaterial(void); // the grade on now, or NULL
void PostFx_EnvColorGrade(bool on, nColor tint, f32 contrast, f32 saturation, f32 brightness); // the env's

bool PostFx_Active(void); // an effect, bloom or a grade: the world goes to a texture

/* After a platform has the picture as a texture: the effect (or grade) and bloom, using
 * the platform's Platform_Pfx_* below (postfx.c). */
void PostFx_Compose(nTex* scene);

/* What each platform gives PostFx_Compose (in its *_gfx.c):
 *   Platform_Pfx_Level(n): a texture 1/2^n of the screen (n = 1..4) to draw into
 *   Platform_Pfx_Pass(src, n, mat): src, all of it, through mat into level n
 *   Platform_Pfx_Screen(src, mat, add): src over the whole screen; add = added
 *     to what is there (ONE + ONE), else in its place
 *   Platform_Pfx_AddInto(n, src, mat): src through mat added (ONE + ONE) to what
 *     level n holds, at level n's size: the bloom levels summed while small, so
 *     only one of them is drawn over the whole screen
 * mat's texture 0 is set to src. */
#define POSTFX_LEVELS 4
nTex* Platform_Pfx_Level(int level);
void Platform_Pfx_Pass(nTex* src, int level, nMaterial* mat);
void Platform_Pfx_Screen(nTex* src, nMaterial* mat, bool add);
void Platform_Pfx_AddInto(int level, nTex* src, nMaterial* mat);

/* Each platform's main loop, around the world (not the HUD):
 *   if Platform_PostFx_Begin() the world is drawn into the screen texture;
 *   Platform_PostFx_End() then draws the effect to the screen. */
#ifdef __3DS__
bool Platform_PostFx_Begin(void* screenTarget, u32 clearColor); // C3D_RenderTarget*
#else
bool Platform_PostFx_Begin(void);
#endif
void Platform_PostFx_End(void);

#if !defined(__3DS__) && !defined(__WII__)
/* PC (the editor's helpers, F1's lines): after Platform_PostFx_End, what is
 * drawn between these goes over the effect, untouched by it (no bloom, no
 * grading), and the world still hides it (its depth is the world's).
 * Returns false when the world went straight to the screen (no effect, and
 * Platform_PostFx_Always off): draw straight there then.
 *   bool layer = Platform_PostFx_OverlayBegin();
 *   ... BeginMode3D, lines, EndMode3D ...
 *   if (layer) Platform_PostFx_OverlayEnd(); */
bool Platform_PostFx_OverlayBegin(void);
void Platform_PostFx_OverlayEnd(void);
/* the world through the texture even with no effect on, so the layer above
 * always has its depth (the editor, F1) */
void Platform_PostFx_Always(bool on);
/* how thick the layer's lines are drawn, 1..4 pixels (1 = as drawn) */
void Platform_PostFx_OverlayThickness(int pixels);
#endif

#endif
