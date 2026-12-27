#include "input.h"

#include "controller.h"
#include "n_math.h"
#include "play.h"
#include <math.h>

_Static_assert(INPUT_ACTION_COUNT <= INPUT_MAX, "tables/input_table.h: too many input actions (64 at most)");

/* ------------------------------------------------------------------------- */
/* The table                                                                 */
/* ------------------------------------------------------------------------- */

#define DEFINE_INPUT(name, gc, ctr, key, pad) { gc, ctr, key, pad },
#define DEFINE_ENGINE_INPUT(name, gc, ctr, key, pad)

static InputBinding sBindings[INPUT_MAX] = {
    // Engine defaults; a DEFINE_ENGINE_INPUT line in the game's table replaces them.
    [INPUT_CONFIRM] = { GC_A, CTR_A, PC_KEY(D), PC_PAD(RIGHT_FACE_DOWN) },
    [INPUT_CANCEL] = { GC_B, CTR_B, PC_KEY(SPACE), PC_PAD(RIGHT_FACE_RIGHT) },
    [INPUT_SKIP] = { GC_START, CTR_START, PC_KEY(ENTER), PC_PAD(MIDDLE_RIGHT) },
};

/* The game's own actions, in enum order after the engine's. */
static const InputBinding sGameBindings[] = {
#if __has_include("tables/input_table.h")
#include "tables/input_table.h"
#endif
    { 0, 0, 0, 0 } // keeps the array non-empty
};

#undef DEFINE_INPUT
#undef DEFINE_ENGINE_INPUT

typedef struct
{
    u8 action;
    InputBinding binding;
} EngineOverride;

#define DEFINE_INPUT(name, gc, ctr, key, pad)
#define DEFINE_ENGINE_INPUT(name, gc, ctr, key, pad) { name, { gc, ctr, key, pad } },

static const EngineOverride sEngineOverrides[] = {
#if __has_include("tables/input_table.h")
#include "tables/input_table.h"
#endif
    { 0xFF, { 0, 0, 0, 0 } }
};

#undef DEFINE_INPUT
#undef DEFINE_ENGINE_INPUT

#define DEFINE_INPUT(name, gc, ctr, key, pad) #name,
#define DEFINE_ENGINE_INPUT(name, gc, ctr, key, pad)

static const char* sNames[] = {
    "INPUT_CONFIRM",
    "INPUT_CANCEL",
    "INPUT_SKIP",
#if __has_include("tables/input_table.h")
#include "tables/input_table.h"
#endif
};

#undef DEFINE_INPUT
#undef DEFINE_ENGINE_INPUT

static bool sTableReady = false;

static void Input_SetupTable(void)
{
    u32 i;
    for (i = 0; i < INPUT_ACTION_COUNT - INPUT_ENGINE_COUNT; i++)
    {
        sBindings[INPUT_ENGINE_COUNT + i] = sGameBindings[i];
    }
    for (i = 0; sEngineOverrides[i].action != 0xFF; i++)
    {
        if (sEngineOverrides[i].action < INPUT_ENGINE_COUNT)
        {
            sBindings[sEngineOverrides[i].action] = sEngineOverrides[i].binding;
        }
    }
    sTableReady = true;
}

/* ------------------------------------------------------------------------- */
/* Reading the hardware                                                      */
/* ------------------------------------------------------------------------- */

#ifdef __WII__
#include <ogc/pad.h>

static const u32 sGcMask[GC_BUTTON_COUNT] = {
    [GC_NONE] = 0,
    [GC_A] = PAD_BUTTON_A,
    [GC_B] = PAD_BUTTON_B,
    [GC_X] = PAD_BUTTON_X,
    [GC_Y] = PAD_BUTTON_Y,
    [GC_Z] = PAD_TRIGGER_Z,
    [GC_L] = PAD_TRIGGER_L,
    [GC_R] = PAD_TRIGGER_R,
    [GC_START] = PAD_BUTTON_START,
    [GC_UP] = PAD_BUTTON_UP,
    [GC_DOWN] = PAD_BUTTON_DOWN,
    [GC_LEFT] = PAD_BUTTON_LEFT,
    [GC_RIGHT] = PAD_BUTTON_RIGHT,
};

static u64 Input_ReadActions(void)
{
    u32 held = PAD_ButtonsHeld(0);
    u64 mask = 0;
    u32 i;
    for (i = 0; i < INPUT_ACTION_COUNT; i++)
    {
        u8 b = sBindings[i].gc;
        if (b != GC_NONE && b < GC_BUTTON_COUNT && (held & sGcMask[b]))
        {
            mask |= (u64)1 << i;
        }
    }
    return mask;
}
#endif

#ifdef __3DS__
#include <3ds.h>

static const u32 sCtrMask[CTR_BUTTON_COUNT] = {
    [CTR_NONE] = 0,
    [CTR_A] = KEY_A,
    [CTR_B] = KEY_B,
    [CTR_X] = KEY_X,
    [CTR_Y] = KEY_Y,
    [CTR_L] = KEY_L,
    [CTR_R] = KEY_R,
    [CTR_ZL] = KEY_ZL,
    [CTR_ZR] = KEY_ZR,
    [CTR_START] = KEY_START,
    [CTR_SELECT] = KEY_SELECT,
    [CTR_UP] = KEY_DUP,
    [CTR_DOWN] = KEY_DDOWN,
    [CTR_LEFT] = KEY_DLEFT,
    [CTR_RIGHT] = KEY_DRIGHT,
};

static u64 Input_ReadActions(void)
{
    u32 held = hidKeysHeld(); // hidScanInput already ran this frame (3ds_main.c)
    u64 mask = 0;
    u32 i;
    for (i = 0; i < INPUT_ACTION_COUNT; i++)
    {
        u8 b = sBindings[i].ctr;
        if (b != CTR_NONE && b < CTR_BUTTON_COUNT && (held & sCtrMask[b]))
        {
            mask |= (u64)1 << i;
        }
    }
    return mask;
}
#endif

#ifdef __PC__
// raylib, declared here: raylib.h would clash with the engine's types
bool IsKeyDown(int key);
bool IsGamepadAvailable(int gamepad);
bool IsGamepadButtonDown(int gamepad, int button);

extern u8 gInputBlocked;

static u64 Input_ReadActions(void)
{
    u64 mask = 0;
    u32 i;
    bool pad = IsGamepadAvailable(0);
    if (gInputBlocked)
    {
        return 0;
    }
    for (i = 0; i < INPUT_ACTION_COUNT; i++)
    {
        const InputBinding* b = &sBindings[i];
        if ((b->key != NE_KEY_NONE && IsKeyDown(b->key)) ||
            (pad && b->pad != NE_PAD_NONE && IsGamepadButtonDown(0, b->pad)))
        {
            mask |= (u64)1 << i;
        }
    }
    return mask;
}
#endif

void Input_UpdateActions(Input* input)
{
    if (!sTableReady)
    {
        Input_SetupTable();
    }
    input->actPrev = input->actCur;
    input->actCur = Input_ReadActions();
}

/* ------------------------------------------------------------------------- */
/* API                                                                       */
/* ------------------------------------------------------------------------- */

static u64 Bit(InputAction action)
{
    return ((u32)action < INPUT_ACTION_COUNT) ? ((u64)1 << action) : 0;
}

bool Input_HeldIn(const Input* input, InputAction action)
{
    return (input->actCur & Bit(action)) != 0;
}

bool Input_PressedIn(const Input* input, InputAction action)
{
    return (input->actCur & ~input->actPrev & Bit(action)) != 0;
}

bool Input_ReleasedIn(const Input* input, InputAction action)
{
    return (~input->actCur & input->actPrev & Bit(action)) != 0;
}

bool Input_Held(PlayState* play, InputAction action)
{
    return Input_HeldIn(&play->input, action);
}

f32 Input_StickMagnitudeIn(const Input* input)
{
    f32 x = input->cur.stick_x;
    f32 y = input->cur.stick_y;
    f32 amount = sqrtf(x * x + y * y) / 127.0f;
    if (amount < INPUT_STICK_DEADZONE)
        return 0.0f;
    return amount > 1.0f ? 1.0f : amount;
}

f32 Input_StickMagnitude(PlayState* play)
{
    return Input_StickMagnitudeIn(&play->input);
}

s16 Input_StickYaw(PlayState* play)
{
    f32 x = play->input.cur.stick_x;
    f32 y = play->input.cur.stick_y;
    if (x == 0.0f && y == 0.0f)
        return 0;
    return Math_AngleFromXY(-x, y);
}

bool Input_Pressed(PlayState* play, InputAction action)
{
    return Input_PressedIn(&play->input, action);
}

bool Input_Released(PlayState* play, InputAction action)
{
    return Input_ReleasedIn(&play->input, action);
}

const char* Input_GetName(InputAction action)
{
    return ((u32)action < INPUT_ACTION_COUNT) ? sNames[action] : "?";
}

const InputBinding* Input_GetBinding(InputAction action)
{
    if (!sTableReady)
    {
        Input_SetupTable();
    }
    return &sBindings[((u32)action < INPUT_ACTION_COUNT) ? action : 0];
}

void Input_SetBinding(InputAction action, InputBinding binding)
{
    if (!sTableReady)
    {
        Input_SetupTable();
    }
    if ((u32)action < INPUT_ACTION_COUNT)
    {
        sBindings[action] = binding;
    }
}
