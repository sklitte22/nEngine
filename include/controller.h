#pragma once
#include "types.h"

#define BTN_A (1 << 0)
#define BTN_B (1 << 1)
#define BTN_X (1 << 2)
#define BTN_Y (1 << 3)
#define BTN_START (1 << 4)
#define BTN_SELECT (1 << 5)
#define BTN_TARGET (1 << 6)
#define BTN_UP (1 << 7)
#define BTN_DOWN (1 << 8)
#define BTN_LEFT (1 << 9)
#define BTN_RIGHT (1 << 10)
#define BTN_R (1 << 11) // right shoulder (3DS R, Wii/GC R, PC key R): debug text on/off

typedef struct
{
    u16 button;
    s16 stick_x;
    s16 stick_y;
    u8 err; // not "errno": that is a macro in C++, and the struct would shrink there
} ControllerInputs;

typedef struct Deadzone
{
    s8 analogue;
    s8 c_stick;
} Deadzone;

typedef struct Input
{
    ControllerInputs cur;
    ControllerInputs press;
    ControllerInputs rel;
    ControllerInputs prev;
    Deadzone deadzone;
    u64 actCur;  // input actions (input.h) down this frame, one bit each
    u64 actPrev; // ... and last frame
} Input;

#define BTN_CHECK_ANY(current, buttons) ((current) & (buttons))
#define BTN(current, buttons) ((current) & (buttons))

void Controller_Update(Input* input);
void Controller_Init(Input* input);
void Input_UpdateActions(Input* input); // input.c, from Controller_Update