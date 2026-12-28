/* The PC's gamepad through SDL3 (see pc_gamepad.h). Only SDL's gamepad part is
 * built and started: no SDL window, sound or drawing. */
#ifdef __PC__
#include "pc_gamepad.h"
#include <SDL3/SDL.h>

// raylib's button numbers (GamepadButton) -> SDL's; 10 and 12 are the triggers' axes
#define PAD_BUTTONS 18
static const int kSdlButton[PAD_BUTTONS] = {
    -1,
    SDL_GAMEPAD_BUTTON_DPAD_UP,       // 1 LEFT_FACE_UP
    SDL_GAMEPAD_BUTTON_DPAD_RIGHT,    // 2 LEFT_FACE_RIGHT
    SDL_GAMEPAD_BUTTON_DPAD_DOWN,     // 3 LEFT_FACE_DOWN
    SDL_GAMEPAD_BUTTON_DPAD_LEFT,     // 4 LEFT_FACE_LEFT
    SDL_GAMEPAD_BUTTON_NORTH,         // 5 RIGHT_FACE_UP
    SDL_GAMEPAD_BUTTON_EAST,          // 6 RIGHT_FACE_RIGHT
    SDL_GAMEPAD_BUTTON_SOUTH,         // 7 RIGHT_FACE_DOWN
    SDL_GAMEPAD_BUTTON_WEST,          // 8 RIGHT_FACE_LEFT
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, // 9 LEFT_TRIGGER_1
    -1,                               // 10 LEFT_TRIGGER_2: the left trigger
    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,// 11 RIGHT_TRIGGER_1
    -1,                               // 12 RIGHT_TRIGGER_2: the right trigger
    SDL_GAMEPAD_BUTTON_BACK,          // 13 MIDDLE_LEFT
    SDL_GAMEPAD_BUTTON_GUIDE,         // 14 MIDDLE
    SDL_GAMEPAD_BUTTON_START,         // 15 MIDDLE_RIGHT
    SDL_GAMEPAD_BUTTON_LEFT_STICK,    // 16 LEFT_THUMB
    SDL_GAMEPAD_BUTTON_RIGHT_STICK,   // 17 RIGHT_THUMB
};

// raylib's axis numbers (GamepadAxis) -> SDL's
static const int kSdlAxis[6] = {
    SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, SDL_GAMEPAD_AXIS_RIGHTX,
    SDL_GAMEPAD_AXIS_RIGHTY, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
};

static bool sStarted, sFailed;
static SDL_Gamepad* sPad;
static bool sDown[PAD_BUTTONS], sPrev[PAD_BUTTONS];
static int sFace[4] = { 7, 6, 8, 5 }; // A, B, X, Y: where an Xbox pad has them

// which face button bears which name, from SDL (it knows the pad's labels)
static void Pad_ReadLabels(void)
{
    static const int kFace[4] = { 7, 6, 8, 5 }; // bottom, right, left, top
    int i, n;
    sFace[0] = 7, sFace[1] = 6, sFace[2] = 8, sFace[3] = 5;
    for (i = 0; i < 4; i++)
    {
        switch (SDL_GetGamepadButtonLabel(sPad, (SDL_GamepadButton)kSdlButton[kFace[i]]))
        {
        case SDL_GAMEPAD_BUTTON_LABEL_A: case SDL_GAMEPAD_BUTTON_LABEL_CROSS: n = 0; break;
        case SDL_GAMEPAD_BUTTON_LABEL_B: case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: n = 1; break;
        case SDL_GAMEPAD_BUTTON_LABEL_X: case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: n = 2; break;
        case SDL_GAMEPAD_BUTTON_LABEL_Y: case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: n = 3; break;
        default: n = -1; break;
        }
        if (n >= 0)
        {
            sFace[n] = kFace[i];
        }
    }
}

static void Pad_Start(void)
{
    sStarted = true;
    // the pad works while another window has the focus, as it did with GLFW
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD))
    {
        sFailed = true; // no pads then; the keyboard still works
    }
}

static void Pad_Open(void)
{
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    if (ids != NULL && count > 0)
    {
        sPad = SDL_OpenGamepad(ids[0]);
        if (sPad != NULL)
        {
            Pad_ReadLabels();
        }
    }
    SDL_free(ids);
}

void NE_Pad_Update(void)
{
    int i;
    if (!sStarted)
    {
        Pad_Start();
    }
    for (i = 0; i < PAD_BUTTONS; i++)
    {
        sPrev[i] = sDown[i];
        sDown[i] = false;
    }
    if (sFailed)
    {
        return;
    }
    // pads plugged in or out, and their state; nobody reads SDL's events
    SDL_PumpEvents();
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    if (sPad != NULL && !SDL_GamepadConnected(sPad))
    {
        SDL_CloseGamepad(sPad);
        sPad = NULL;
    }
    if (sPad == NULL)
    {
        Pad_Open();
        if (sPad == NULL)
        {
            return;
        }
    }
    for (i = 1; i < PAD_BUTTONS; i++)
    {
        if (kSdlButton[i] >= 0)
        {
            sDown[i] = SDL_GetGamepadButton(sPad, (SDL_GamepadButton)kSdlButton[i]);
        }
    }
    sDown[10] = NE_Pad_Axis(4) > 0.5f;
    sDown[12] = NE_Pad_Axis(5) > 0.5f;
}

bool NE_Pad_Available(void)
{
    return sPad != NULL;
}

const char* NE_Pad_Name(void)
{
    const char* name = (sPad != NULL) ? SDL_GetGamepadName(sPad) : NULL;
    return (name != NULL) ? name : "";
}

int NE_Pad_Face(char name)
{
    switch (name)
    {
    case 'A': return sFace[0];
    case 'B': return sFace[1];
    case 'X': return sFace[2];
    case 'Y': return sFace[3];
    default: return 0;
    }
}

bool NE_Pad_Down(int button)
{
    return button > 0 && button < PAD_BUTTONS && sDown[button];
}

bool NE_Pad_Pressed(int button)
{
    return button > 0 && button < PAD_BUTTONS && sDown[button] && !sPrev[button];
}

f32 NE_Pad_Axis(int axis)
{
    if (sPad == NULL || axis < 0 || axis >= 6)
    {
        return 0.0f;
    }
    f32 v = SDL_GetGamepadAxis(sPad, (SDL_GamepadAxis)kSdlAxis[axis]) / 32767.0f;
    return (v < -1.0f) ? -1.0f : (v > 1.0f) ? 1.0f : v;
}
#endif
