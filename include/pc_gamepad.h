#pragma once
/* The PC's gamepad (pad 0), read with SDL3 (external/SDL): raylib keeps the
 * window, the keyboard and the mouse. SDL knows far more pads than GLFW, and
 * talks to the ones that need it (a Switch Pro Controller sends nothing
 * useful before it is greeted). Buttons and axes keep raylib's numbers
 * (GAMEPAD_BUTTON_*, GAMEPAD_AXIS_*, NE_PAD_* in input_keys.h); buttons go by
 * their place, as on an Xbox pad: the bottom face button is 7 on every pad. */
#include <stdbool.h>
#include "types.h"

#ifdef __PC__
#ifdef __cplusplus
extern "C" {
#endif

void NE_Pad_Update(void);        // once a frame: the game's input poll, the editor's main loop
bool NE_Pad_Available(void);     // a pad is connected
const char* NE_Pad_Name(void);   // "" when none
bool NE_Pad_Down(int button);    // held now
bool NE_Pad_Pressed(int button); // down now, not at the last update
f32 NE_Pad_Axis(int axis);       // sticks -1..1 (down is +), triggers 0..1
// The face button with this name on it ('A', 'B', 'X' or 'Y'; on a PlayStation pad
// cross, circle, square, triangle), as a button number: A is right on a Switch pad,
// at the bottom on an Xbox pad.
int NE_Pad_Face(char name);

#ifdef __cplusplus
}
#endif
#endif
