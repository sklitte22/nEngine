#ifndef MESSAGE_H
#define MESSAGE_H

#include <stddef.h>
#include "types.h"
#include "gfx.h"

// forward declarations: no heavy headers here

typedef struct PlayState PlayState;

typedef enum
{
    MSG_STATE_NONE = 0,
    MSG_STATE_INIT,
    MSG_STATE_OPENING,
    MSG_STATE_OPEN,
    MSG_STATE_WAIT_NEXT,
    MSG_STATE_CHOICE,
    MSG_STATE_DONE,
    MSG_STATE_CLOSE,
    MSG_STATE_CLOSEING,
} MessageState;

// control codes in the text (never 0x00: it ends a C string)
#define MSG_CTRL_COLOR 0x01       // + 1 byte color id (1..5)
#define MSG_CTRL_SPEED 0x02       // + 1 byte frames per character (1..255)
#define MSG_CTRL_WAIT 0x03        // + 1 byte pause i frames (1..255)
#define MSG_CTRL_BOX_BREAK 0x04   // wait for A, a new page in the same box
#define MSG_CTRL_CHOICE_2 0x05    // To valgmuligheter (opp/ned + A-knapp)
#define MSG_CTRL_SFX 0x06         // + 2 bytes lyd-ID
#define MSG_CTRL_INSTANT_ON 0x07  // show characters at once until INSTANT_OFF
#define MSG_CTRL_INSTANT_OFF 0x08 // back to the normal typing speed
#define MSG_CTRL_END 0x00         // end of the message ('\0')

typedef enum
{
    MSG_COLOR_DEFAULT = 0,
    MSG_COLOR_WHITE = 1,
    MSG_COLOR_RED = 2,
    MSG_COLOR_GREEN = 3,
    MSG_COLOR_BLUE = 4,
    MSG_COLOR_YELLOW = 5,
} MsgColorId;

typedef enum
{
    TEXTBOX_TYPE_BLACK = 0,
    TEXTBOX_TYPE_WOODEN,
    TEXTBOX_TYPE_BLUE,
    TEXTBOX_TYPE_NONE,
} TextboxType;

typedef enum
{
    TEXTBOX_POS_BOTTOM = 0,
    TEXTBOX_POS_TOP,
    TEXTBOX_POS_CENTER,
} TextboxPos;

typedef enum
{
    TEXTBOX_PARAM_NORMAL = 0,
    TEXTBOX_PARAM_FADE = 1,
} TexboxParam;

#define MSG_PARAM_NONE 0
#define MSG_PARAM_FADE 0x01

// command (0xAA) in the high byte, frames (0xBB) in the low byte
#define MSG_MAKE_PARAM(cmd, frames) (s16)(((u16)((cmd) & 0xFF) << 8) | (u16)((frames) & 0xFF))

// e.g. FADE(0x0A) -> 0x010A, or FADE_FRAMES(10) -> 0x010A
#define FADE_HEX(framesHex) MSG_MAKE_PARAM(MSG_PARAM_FADE, 0x##framesHex)
#define FADE(frames) MSG_MAKE_PARAM(MSG_PARAM_FADE, (frames))

// the high and low byte of param
#define MSG_PARAM_CMD(param) (u8)(((u16)(param) >> 8) & 0xFF)
#define MSG_PARAM_FRAMES(param) (u8)((u16)(param) & 0xFF)

typedef struct
{
    u16 textId;
    s16 param;
    u8 textboxType;
    u8 textboxPos;
    const char* data; // UTF-8 text + control bytes
} MessageEntry;

typedef struct
{
    u16 textId;
    const MessageEntry* entry;
    s16 state;

    int pageStartOffset; // Byte-offset der gjeldende side starter
    int cursorOffset;    // byte offset up to the last visible character or command
    int waitTimer;       // frames left of MSG_CTRL_WAIT
    u8 textSpeed;        // frames per character (default 1)
    u8 speedCounter;

    u8 hasChoice;
    u8 choiceIndex; // 0 = the top choice, 1 = the bottom one
    u8 instantMode;
    s16 fadeTimer;
} MessageContext;

extern const MessageEntry gMessageTable[];

const MessageEntry* Message_FindEntry(u16 textId);
void Message_Init(PlayState* play);
void Message_Open(PlayState* play, u16 textId);
void Message_StartText(PlayState* play);
void Message_CloseText(PlayState* play);
void Message_Update(PlayState* play);
struct nFont;
void Message_Draw(MessageContext* msgCtx, const struct nFont* font, f32 boxX, f32 boxY, f32 scale);
bool Message_IsOpen(PlayState* play);

#endif