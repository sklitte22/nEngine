#include "controller.h"

#include "debug.h"
#ifdef __3DS__
#include <3ds.h>
void NE_Input_Poll(Input* input)
{
    // hidScanInput ran once already this frame (3ds_main.c): a second scan
    // would make hidKeysDown() empty for everything after it (the debug buttons)

    circlePosition pos;

    hidCircleRead(&pos);

    input->cur.stick_x = pos.dx * 0.84f;
    input->cur.stick_y = pos.dy * 0.84f;

    // what the 3DS holds now (hidKeysHeld)
    u32 held = hidKeysHeld();

    u32 translatedButtons = 0;

    // libctru buttons to nengine buttons
    if (held & KEY_A)
    {
        translatedButtons |= BTN_A;
    }
    if (held & KEY_B)
    {
        translatedButtons |= BTN_B;
    }
    if (held & KEY_X)
    {
        translatedButtons |= BTN_X;
    }
    if (held & KEY_Y)
    {
        translatedButtons |= BTN_Y;
    }
    if (held & KEY_START)
    {
        translatedButtons |= BTN_START;
    }
    if (held & KEY_SELECT)
    {
        translatedButtons |= BTN_SELECT;
    }
    if (held & KEY_L)
    {
        translatedButtons |= BTN_TARGET;
    }
    if (held & KEY_R)
    {
        translatedButtons |= BTN_R;
    }
    if (held & KEY_DUP)
    {
        translatedButtons |= BTN_UP;
    };
    if (held & KEY_DDOWN)
    {
        translatedButtons |= BTN_DOWN;
    };
    if (held & KEY_DLEFT)
    {
        translatedButtons |= BTN_LEFT;
    };
    if (held & KEY_DRIGHT)
    {
        translatedButtons |= BTN_RIGHT;
    };

    // the translated buttons into the input system
    input->prev.button = input->cur.button;
    input->cur.button = translatedButtons;

    input->press.button = input->cur.button & ~input->prev.button;
    input->rel.button = input->prev.button & ~input->cur.button;
}
#endif

#ifdef __PC__
#include <raylib.h>
#include "pc_gamepad.h"

/* Set by the PC dev tools while a text field or the tools window has the keyboard. */
u8 gInputBlocked = 0;

void NE_Input_Poll(Input* input)
{
    u32 translatedButtons = 0;
    NE_Pad_Update(); // even while blocked: a press is not saved up for later
    if (gInputBlocked)
    {
        input->prev.button = input->cur.button;
        input->cur.button = 0;
        input->press.button = 0;
        input->rel.button = input->prev.button;
        return;
    }
    if (IsKeyDown(KEY_A))
    {
        translatedButtons |= BTN_TARGET;
    }
    if (IsKeyDown(KEY_D))
    {
        translatedButtons |= BTN_A;
    }
    if (IsKeyDown(KEY_SPACE))
    {
        translatedButtons |= BTN_B;
    }
    if (IsKeyDown(KEY_R))
    {
        translatedButtons |= BTN_R;
    }
    if (IsKeyDown(KEY_X))
    {
        translatedButtons |= BTN_X;
    }
    if (IsKeyDown(KEY_C)) // next to X
    {
        translatedButtons |= BTN_Y;
    }
    if (IsKeyDown(KEY_I))
    {
        translatedButtons |= BTN_UP;
    }
    if (IsKeyDown(KEY_K))
    {
        translatedButtons |= BTN_DOWN;
    }
    if (IsKeyDown(KEY_J))
    {
        translatedButtons |= BTN_LEFT;
    }
    if (IsKeyDown(KEY_L))
    {
        translatedButtons |= BTN_RIGHT;
    }

    if (IsKeyDown(KEY_UP))
    {
        input->cur.stick_y = 127;
    }

    if (IsKeyDown(KEY_DOWN))
    {
        input->cur.stick_y = -127;
    }

    if (IsKeyDown(KEY_LEFT))
    {
        input->cur.stick_x = -127;
    }

    if (IsKeyDown(KEY_RIGHT))
    {
        input->cur.stick_x = 127;
    }

    // A gamepad (pad 0) as well: A, B, X and Y as written on the pad (A is
    // right on a Switch pad, at the bottom on an Xbox pad), the left stick as the stick.
    if (NE_Pad_Available())
    {
        const struct { int pad; u16 btn; } kPad[] = {
            { NE_Pad_Face('A'), BTN_A }, { NE_Pad_Face('B'), BTN_B },
            { NE_Pad_Face('X'), BTN_X }, { NE_Pad_Face('Y'), BTN_Y },
            { GAMEPAD_BUTTON_LEFT_TRIGGER_1, BTN_TARGET }, { GAMEPAD_BUTTON_LEFT_TRIGGER_2, BTN_TARGET },
            { GAMEPAD_BUTTON_RIGHT_TRIGGER_1, BTN_R },  { GAMEPAD_BUTTON_RIGHT_TRIGGER_2, BTN_R },
            { GAMEPAD_BUTTON_MIDDLE_RIGHT, BTN_START }, { GAMEPAD_BUTTON_MIDDLE_LEFT, BTN_SELECT },
            { GAMEPAD_BUTTON_LEFT_FACE_UP, BTN_UP },    { GAMEPAD_BUTTON_LEFT_FACE_DOWN, BTN_DOWN },
            { GAMEPAD_BUTTON_LEFT_FACE_LEFT, BTN_LEFT }, { GAMEPAD_BUTTON_LEFT_FACE_RIGHT, BTN_RIGHT },
        };
        u32 i;
        for (i = 0; i < sizeof(kPad) / sizeof(kPad[0]); i++)
        {
            if (NE_Pad_Down(kPad[i].pad))
            {
                translatedButtons |= kPad[i].btn;
            }
        }
        // the pad: -1..1, down is +; the engine: -127..127, up is +.
        // Only when it is moved, so the arrow keys still work.
        f32 sx = NE_Pad_Axis(GAMEPAD_AXIS_LEFT_X);
        f32 sy = NE_Pad_Axis(GAMEPAD_AXIS_LEFT_Y);
        if (sx * sx + sy * sy > 0.01f)
        {
            input->cur.stick_x = (s16)(sx * 127.0f);
            input->cur.stick_y = (s16)(-sy * 127.0f);
        }
    }

    input->prev.button = input->cur.button;
    input->cur.button = translatedButtons;
    input->press.button = input->cur.button & ~input->prev.button;
    input->rel.button = input->prev.button & ~input->cur.button;
}
#endif

#ifdef __WII__
#include <gccore.h>
#include <wiiuse/wpad.h>
#include <ogc/pad.h>
void NE_Input_Poll(Input* input)
{

    // what pad 0 holds now
    u32 held = PAD_ButtonsHeld(0);

    input->cur.stick_x = PAD_StickX(0) * 1.27f;
    input->cur.stick_y = PAD_StickY(0) * 1.27f;

    u32 translatedButtons = 0;

    // Wii buttons to nengine buttons
    if (held & PAD_BUTTON_A)
    {
        translatedButtons |= BTN_A;
    }
    if (held & PAD_BUTTON_B)
    {
        translatedButtons |= BTN_B;
    }
    if (held & PAD_BUTTON_X)
    {
        translatedButtons |= BTN_X;
    }
    if (held & PAD_BUTTON_Y)
    {
        translatedButtons |= BTN_Y;
    }
    if (held & PAD_TRIGGER_L)
    {
        translatedButtons |= BTN_TARGET;
    };
    if (held & PAD_TRIGGER_R)
    {
        translatedButtons |= BTN_R;
    };
    if (held & PAD_BUTTON_UP)
    {
        translatedButtons |= BTN_UP;
    };
    if (held & PAD_BUTTON_DOWN)
    {
        translatedButtons |= BTN_DOWN;
    };
    if (held & PAD_BUTTON_LEFT)
    {
        translatedButtons |= BTN_LEFT;
    };
    if (held & PAD_BUTTON_RIGHT)
    {
        translatedButtons |= BTN_RIGHT;
    };

    // cur, press and rel
    input->prev.button = input->cur.button;
    input->cur.button = translatedButtons;
    input->press.button = input->cur.button & ~input->prev.button;
    input->rel.button = input->prev.button & ~input->cur.button;
}
#endif

void PadUtils_UpdateRelXY(Input* input)
{
    s32 curX = input->cur.stick_x;
    s32 curY = input->cur.stick_y;
    s32 relX;
    s32 relY;

    if (curX > 7)
    {
        relX = (curX < 0x43) ? curX - 7 : 0x43 - 7;
    }
    else if (curX < -7)
    {
        relX = (curX > -0x43) ? curX + 7 : -0x43 + 7;
    }
    else
    {
        relX = 0;
    }

    if (curY > 7)
    {
        relY = (curY < 0x43) ? curY - 7 : 0x43 - 7;
    }
    else if (curY < -7)
    {
        relY = (curY > -0x43) ? curY + 7 : -0x43 + 7;
    }
    else
    {
        relY = 0;
    }

    input->rel.stick_x = relX;
    input->rel.stick_y = relY;
}

void Controller_Init(Input* input)
{
    input->deadzone.analogue = 13;
}

void Controller_Update(Input* input)
{
    input->prev = input->cur;

    input->cur.stick_y = 0;
    input->cur.stick_x = 0;
    input->press.button = 0;

    NE_Input_Poll(input);
    Input_UpdateActions(input);

    if (abs(input->cur.stick_x) < input->deadzone.analogue)
    {
        input->cur.stick_x = 0;
    }
    if (abs(input->cur.stick_y) < input->deadzone.analogue)
    {
        input->cur.stick_y = 0;
    }

    Math_ClampS8(input->cur.stick_x);
    Math_ClampS8(input->cur.stick_y);

    PadUtils_UpdateRelXY(input);

    input->press.button =
        input->cur.button & ~input->prev.button;

    input->rel.button =
        input->prev.button & ~input->cur.button;
}
