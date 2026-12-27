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
 * The analog stick is not an action. Most games only need these two:
 *
 *   f32 amount = Input_StickMagnitude(play); // 0..1: how far it is pushed
 *   if (amount > 0.0f)  // where it points; + the camera's yaw: up = away from the camera
 *       this->actor.world.rot.y = Input_StickYaw(play) + Camera_GetYaw(play);
 *
 * The raw values are play->input.cur.stick_x/y (-127..127).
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

/* The stick. Magnitude: how far it is pushed, 0..1, and 0 while it is less
 * than INPUT_STICK_DEADZONE (a stick at rest is never exactly 0). Yaw: the
 * stick's own angle, the same units as an actor's rot.y: 0 = up, 0x4000 =
 * left, -0x4000 = right, 0x8000 = down (0 at rest). Add Camera_GetYaw(play)
 * (camera.h) to make up mean away from the camera. */
#define INPUT_STICK_DEADZONE 0.1f
f32 Input_StickMagnitude(struct PlayState* play);
s16 Input_StickYaw(struct PlayState* play);
f32 Input_StickMagnitudeIn(const struct Input* input);

const char* Input_GetName(InputAction action);  // "INPUT_JUMP"
const InputBinding* Input_GetBinding(InputAction action);

/* Change a binding while the game runs (an options menu). Not saved. */
void Input_SetBinding(InputAction action, InputBinding binding);
