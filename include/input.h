#pragma once

/* Input actions: name what the player does (INPUT_JUMP), not which button.
 *
 * The game lists its actions in tables/input_table.h, one line each, with a
 * button for every platform (the editor's Tools > Input window writes it):
 *
 *   //            name           Wii (GC pad)  3DS      PC key          PC gamepad
 *   DEFINE_INPUT(INPUT_JUMP,     GC_A,         CTR_A,   PC_KEY(SPACE),  PC_PAD(RIGHT_FACE_DOWN))
 *
 * and in code:
 *
 *   if (Input_Pressed(play, INPUT_JUMP)) { ... }   // this frame only
 *   if (Input_Held(play, INPUT_JUMP))    { ... }   // every frame it is down
 *   if (Input_Released(play, INPUT_JUMP)) { ... }
 *
 * The engine owns three actions, always first, that its own code uses:
 *   INPUT_CONFIRM  next message page, choose in a menu
 *   INPUT_CANCEL   back out
 *   INPUT_SKIP     skip a cutscene
 * Their buttons are the game's to choose: a DEFINE_ENGINE_INPUT line in the
 * same table changes them; without one they keep the defaults below.
 *
 * The analog stick is not an action: read play->input.cur.stick_x/y.
 * At most INPUT_MAX actions (engine ones included). */

#include "types.h"
#include "input_keys.h"
#include <stdbool.h>

typedef enum InputAction
{
    INPUT_CONFIRM,
    INPUT_CANCEL,
    INPUT_SKIP,

#define DEFINE_INPUT(name, gc, ctr, key, pad) name,
#define DEFINE_ENGINE_INPUT(name, gc, ctr, key, pad)
#if __has_include("tables/input_table.h")
#include "tables/input_table.h"
#endif
#undef DEFINE_INPUT
#undef DEFINE_ENGINE_INPUT

    INPUT_ACTION_COUNT
} InputAction;

#define INPUT_ENGINE_COUNT 3 // INPUT_CONFIRM, INPUT_CANCEL, INPUT_SKIP
#define INPUT_MAX 64

typedef struct InputBinding
{
    u8 gc;   // GcButton
    u8 ctr;  // CtrButton
    u16 key; // NeKey (raylib key code)
    u8 pad;  // NePad (raylib gamepad button)
} InputBinding;

struct PlayState;
struct Input;

bool Input_Pressed(struct PlayState* play, InputAction action);
bool Input_Held(struct PlayState* play, InputAction action);
bool Input_Released(struct PlayState* play, InputAction action);

/* The same on an Input directly (no PlayState needed). */
bool Input_PressedIn(const struct Input* input, InputAction action);
bool Input_HeldIn(const struct Input* input, InputAction action);
bool Input_ReleasedIn(const struct Input* input, InputAction action);

const char* Input_GetName(InputAction action);  // "INPUT_JUMP"
const InputBinding* Input_GetBinding(InputAction action);

/* Change a binding while the game runs (an options menu). Not saved. */
void Input_SetBinding(InputAction action, InputBinding binding);
