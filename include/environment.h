#ifndef ENVIRONMENT_H
#define ENVIRONMENT_H

#include "gfx.h"
#include "object.h"
#include "save.h"
#include "scene.h"

/* The scene's look: ambient, two directional lights (a color, a direction and a
 * strength each: the key light is the main one, the fill light a softer second
 * one that lights the dark side; both can point anywhere), sky dome (top +
 * horizon), fog, bloom and color grading. Each scene header has ENV_COUNT envs, made in the
 * editor. What shows is environment.cur: one env, a fade to one, or a mix of two.
 * The engine changes nothing by itself (no clock, no day and night): the game
 * decides.
 *
 *   Env_Set(play, 1);                  // env 1 at once
 *   Env_FadeTo(play, 2, 3.0f);         // to env 2 over three seconds
 *   Env_Lerp(play, 0, 1, 0.25f);       // a quarter of the way from env 0 to 1
 *   Env_Get(play, 0)->fogFar = 3000;   // change an env while playing
 *   play->environment.cur.keyYaw += 1;      // or what shows this frame (until the next Env_*)
 */
typedef struct EnvContext
{
    HeaderEnv cur;     // what is drawn this frame
    HeaderEnv from;    // a fade starts here
    s8 target;         // the env shown (or faded to); -1: Env_Lerp's mix
    f32 fade;          // 0..1 of a fade; 1 = done
    f32 fadeSpeed;     // fade a second
    s8 lerpA, lerpB;   // Env_Lerp
    f32 lerpT;
} EnvContext;

void Env_Set(PlayState* play, s32 env);
void Env_FadeTo(PlayState* play, s32 env, f32 seconds);
void Env_Lerp(PlayState* play, s32 envA, s32 envB, f32 t);
HeaderEnv* Env_Get(PlayState* play, s32 env);
void Env_Mix(const HeaderEnv* a, const HeaderEnv* b, f32 t, HeaderEnv* out);

void Skybox_Init(PlayState* play);
void Skybox_Draw(PlayState* play);

void Environment_Init(PlayState* play);
void Environment_Update(PlayState* play);
void Environment_Draw(PlayState* play);

#endif
