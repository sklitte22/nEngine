#ifndef CS_FUNC_H
#define CS_FUNC_H

/* Cutscene functions: C code a cutscene's "Run Function" command calls.
 *
 * The game lists them in tables/cs_func_table.h, one line each:
 *
 *   DEFINE_CS_FUNC(SetGrayscale, global)            // cutscenes/global.c
 *   DEFINE_CS_FUNC(OpenGate, scene_jungle_gym)       // cutscenes/scene_jungle_gym.c
 *
 * The second word says which file it lives in (global, or a scene's name); the
 * editor only offers a scene's own functions in that scene. Each is written with
 * CS_FUNC:
 *
 *   #include "cs_func.h"
 *   CS_FUNC(SetGrayscale) {
 *       PostFx_Grayscale(args->arg / 100.0f);
 *   }
 *
 * The command says when it runs:
 *   Once        - one call at Frame Start (also when the cutscene is skipped,
 *                 so what it gives is never lost). first and last are both true.
 *   Every frame - a call each frame from Frame Start to Frame End. args->t goes
 *                 0..1 over it; first is true on the first call and last on the
 *                 final one (t = 1), which always comes, also when skipped.
 *
 * The editor's cutscene preview does not run them: play the game to see them. */

#include "types.h"
#include <stdbool.h>

typedef struct PlayState PlayState;

typedef struct CsFuncArgs
{
    f32 frame;     // the cutscene's frame now
    f32 t;         // 0..1 from Frame Start to Frame End (Once: 1)
    s16 arg;       // the command's Arg
    u16 frameStart;
    u16 frameEnd;
    bool first;    // the first call for this command
    bool last;     // the last call for this command
    bool skipped;  // the cutscene was skipped: this is the last call, at once
} CsFuncArgs;

typedef void (*CsFunc)(PlayState* play, const CsFuncArgs* args);

#define CS_FUNC(name) void CsFunc_##name(PlayState* play, const CsFuncArgs* args)

/* Run Function: commands[0] = the function (CsFunc_Hash of its name),
 * commands[1] = CsFuncMode, commands[2] = arg */
typedef enum CsFuncMode
{
    CS_FUNC_ONCE,
    CS_FUNC_EVERY_FRAME,
} CsFuncMode;

/* The number a command stores for a function name: the same for the same name,
 * so the table's lines can move about. Never 0 (0 = no function chosen). */
static inline s16 CsFunc_Hash(const char* name)
{
    u32 h = 2166136261u;
    for (const char* c = name; *c; c++)
    {
        h ^= (u8)*c;
        h *= 16777619u;
    }
    h = (h ^ (h >> 15) ^ (h >> 30)) & 0x7FFF;
    return (s16)(h ? h : 1);
}

CsFunc CsFunc_Find(s16 hash);          // NULL if the table has none with that number
const char* CsFunc_Name(s16 hash);     // its name, or NULL
int CsFunc_Count(void);
const char* CsFunc_NameAt(int index);

#endif
