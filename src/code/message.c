#include "message.h"
#include "play.h"

#include "font.h"
#include "hud.h"
#include "input.h"
#include <string.h>


// INPUT_CONFIRM: its buttons are set in the game's tables/input_table.h
static s16 Msg_InputAcceptPressed(PlayState* play)
{
    return Input_Pressed(play, INPUT_CONFIRM) ? 1 : 0;
}

static s16 Msg_InputMoveChoice(PlayState* play)
{
    (void)play;
    return 0;
}

const MessageEntry* Message_FindEntry(u16 textId)
{
    for (s16 i = 0; gMessageTable[i].data != NULL; i++)
    {
        if (gMessageTable[i].textId == textId)
        {
            return &gMessageTable[i];
        }
    }
    return NULL;
}

static s16 Msg_GetEntryLength(const char* data)
{
    s16 len = 0;
    while (data[len] != '\0')
    {
        unsigned char cmd = (unsigned char)data[len];
        if (cmd == MSG_CTRL_COLOR || cmd == MSG_CTRL_SPEED || cmd == MSG_CTRL_WAIT)
        {
            if (data[len + 1] == '\0')
            {
                break;
            }
            len += 2;
        }
        else if (cmd == MSG_CTRL_SFX)
        {
            if (data[len + 1] == '\0' || data[len + 2] == '\0')
            {
                break;
            }
            len += 3;
        }
        else
        {
            len += 1;
        }
    }
    return len;
}

static void Msg_ConsumeInstantControls(MessageContext* ctx, const char* data, s16 maxLen)
{
    while (ctx->cursorOffset < maxLen)
    {
        unsigned char cmd = (unsigned char)data[ctx->cursorOffset];

        if (cmd == MSG_CTRL_COLOR)
        {
            ctx->cursorOffset += 2;
        }
        else if (cmd == MSG_CTRL_SPEED)
        {
            u8 spd = (u8)data[ctx->cursorOffset + 1];
            ctx->textSpeed = (spd == 0) ? 1 : spd;
            ctx->cursorOffset += 2;
        }
        else if (cmd == MSG_CTRL_WAIT)
        {
            ctx->waitTimer = (u8)data[ctx->cursorOffset + 1];
            ctx->cursorOffset += 2;
            break;
        }
        else if (cmd == MSG_CTRL_SFX)
        {
            ctx->cursorOffset += 3;
        }
        else if (cmd == MSG_CTRL_CHOICE_2)
        {
            ctx->hasChoice = 1;
            ctx->choiceIndex = 0;
            ctx->cursorOffset += 1;
        }
        else if (cmd == MSG_CTRL_INSTANT_ON)
        {
            ctx->instantMode = 1;
            ctx->cursorOffset += 1;
        }
        else if (cmd == MSG_CTRL_INSTANT_OFF)
        {
            ctx->instantMode = 0;
            ctx->cursorOffset += 1;
        }
        else if (cmd == MSG_CTRL_BOX_BREAK)
        {
            ctx->instantMode = 0;
            ctx->state = MSG_STATE_WAIT_NEXT;
            break;
        }
        else if (ctx->instantMode)
        {
            s16 bytes = 1;
            Font_FindIndex(&data[ctx->cursorOffset], &bytes);
            if (bytes <= 0)
            {
                bytes = 1;
            }
            ctx->cursorOffset += bytes;
        }
        else
        {
            break;
        }
    }
}

static void Msg_SkipToNextStop(MessageContext* ctx, const char* data, s16 maxLen)
{
    ctx->waitTimer = 0;
    ctx->speedCounter = 0;

    while (ctx->cursorOffset < maxLen)
    {
        unsigned char cmd = (unsigned char)data[ctx->cursorOffset];

        if (cmd == MSG_CTRL_BOX_BREAK)
        {
            ctx->state = MSG_STATE_WAIT_NEXT;
            return;
        }
        if (cmd == MSG_CTRL_COLOR)
        {
            ctx->cursorOffset += 2;
        }
        else if (cmd == MSG_CTRL_SPEED)
        {
            u8 spd = (u8)data[ctx->cursorOffset + 1];
            ctx->textSpeed = (spd == 0) ? 1 : spd;
            ctx->cursorOffset += 2;
        }
        else if (cmd == MSG_CTRL_WAIT)
        {
            ctx->cursorOffset += 2;
        }
        else if (cmd == MSG_CTRL_SFX)
        {
            ctx->cursorOffset += 3;
        }
        else if (cmd == MSG_CTRL_CHOICE_2)
        {
            ctx->hasChoice = 1;
            ctx->choiceIndex = 0;
            ctx->cursorOffset += 1;
        }
        else
        {
            s16 bytes = 1;
            Font_FindIndex(&data[ctx->cursorOffset], &bytes);
            if (bytes <= 0)
            {
                bytes = 1;
            }
            ctx->cursorOffset += bytes;
        }
    }

    ctx->state = ctx->hasChoice ? MSG_STATE_CHOICE : MSG_STATE_DONE;
}

/* The text box of the top HUD (HUD_TOP), or NULL: a HUD without it (or the
 * editor, which loads no HUD) shows the text without a box, never a crash. */
static HudItem* Msg_Box(PlayState* play)
{
    return HudCtx_FindItem(&play->hud, HUD_TOP, "textbox");
}

static void Msg_SetBoxScale(PlayState* play, f32 scale)
{
    HudItem* box = Msg_Box(play);
    if (box != NULL)
    {
        box->scale = scale;
    }
}

void Message_Init(PlayState* play)
{
    if (!play)
    {
        return;
    }

    MessageContext* ctx = &play->message;
    ctx->textId = 0;
    ctx->entry = NULL;
    ctx->state = MSG_STATE_NONE;
    ctx->pageStartOffset = 0;
    ctx->cursorOffset = 0;
    ctx->waitTimer = 0;
    ctx->textSpeed = 1;
    ctx->speedCounter = 0;
    ctx->hasChoice = 0;
    ctx->choiceIndex = 0;

    Msg_SetBoxScale(play, 0.0f);
}

void Message_Open(PlayState* play, u16 textId)
{
    if (!play)
    {
        return;
    }

    MessageContext* ctx = &play->message;
    const MessageEntry* entry = Message_FindEntry(textId);
    if (!entry || !entry->data)
    {
        ctx->state = MSG_STATE_NONE;
        ctx->entry = NULL;
        return;
    }

    ctx->fadeTimer = 0;
    if (entry->param != MSG_PARAM_NONE)
    {
        u8 paramCmd = MSG_PARAM_CMD(entry->param);
        u8 paramFrames = MSG_PARAM_FRAMES(entry->param);

        if (paramCmd == MSG_PARAM_FADE)
        {
            ctx->fadeTimer = (s16)paramFrames;
        }
    }

    ctx->textId = textId;
    ctx->entry = entry;
    ctx->pageStartOffset = 0;
    ctx->cursorOffset = 0;
    ctx->waitTimer = 0;
    ctx->textSpeed = 1;
    ctx->speedCounter = 0;
    ctx->hasChoice = 0;
    ctx->choiceIndex = 0;
    ctx->state = MSG_STATE_INIT;

    Msg_ConsumeInstantControls(ctx, entry->data, Msg_GetEntryLength(entry->data));
}

void Message_StartText(PlayState* play)
{
    if (!play)
    {
        return;
    }
    Message_Open(play, play->message.textId);
}

void Message_CloseText(PlayState* play)
{
    if (!play)
    {
        return;
    }

    MessageContext* ctx = &play->message;
    ctx->state = MSG_STATE_NONE;
    Msg_SetBoxScale(play, 0.0f);
    ctx->entry = NULL;
    ctx->waitTimer = 0;
    ctx->speedCounter = 0;
    ctx->hasChoice = 0;
}

bool Message_IsOpen(PlayState* play)
{
    if (play->message.state != MSG_STATE_NONE)
    {
        return true;
    }
    return false;
}

static void Msg_GetColorRGBA(u8 colorCode, u8* r, u8* g, u8* b)
{
    switch (colorCode)
    {
        case MSG_COLOR_RED:
            *r = 255;
            *g = 70;
            *b = 70;
            break;
        case MSG_COLOR_GREEN:
            *r = 80;
            *g = 255;
            *b = 100;
            break;
        case MSG_COLOR_BLUE:
            *r = 90;
            *g = 170;
            *b = 255;
            break;
        case MSG_COLOR_YELLOW:
            *r = 255;
            *g = 230;
            *b = 60;
            break;
        case MSG_COLOR_WHITE:
        case MSG_COLOR_DEFAULT:
        default:
            *r = 255;
            *g = 255;
            *b = 255;
            break;
    }
}

bool Message_ScaleBox(PlayState* play, HudItem* box)
{
    if (box->scale < 2.35)
    {
        box->scale += play->deltaTime;
    }
    else
    {
        play->message.state = MSG_STATE_OPEN;
        box->scale = 2.35;
        return true;
    }
    return false;
}

void Message_Update(PlayState* play)
{
    if (!play)
    {
        return;
    }

    MessageContext* ctx = &play->message;

    //Debug_Text(10, 10, 255, 255, 255, "%d", ctx->state);

    if (ctx->state == MSG_STATE_INIT)
    {
        // Message_StartText(play);
        Msg_SetBoxScale(play, 0.0f);
        play->message.state = MSG_STATE_OPENING;
        return;
    }

    if (ctx->state == MSG_STATE_OPENING)
    {
        HudItem* box = Msg_Box(play);
        if (box == NULL)
        {
            play->message.state = MSG_STATE_OPEN; // no box to grow: the text at once
            return;
        }
        if (Message_ScaleBox(play, box))
        {
            Debug_Text(10, 7, 255, 255, 255, "hello: %f", box->scale);
        }
        return;
    }

    if (ctx->state == MSG_STATE_CLOSE)
    {
        Message_CloseText(play);
        return;
    }

    if (ctx->state == MSG_STATE_NONE || !ctx->entry || !ctx->entry->data)
    {
        return;
    }

    const char* data = ctx->entry->data;
    s16 maxLen = Msg_GetEntryLength(data);

    if (ctx->state == MSG_STATE_WAIT_NEXT)
    {
        if (Msg_InputAcceptPressed(play))
        {
            // skip MSG_CTRL_BOX_BREAK and start a new page
            ctx->cursorOffset += 1;
            ctx->pageStartOffset = ctx->cursorOffset;
            ctx->waitTimer = 0;
            ctx->speedCounter = 0;
            ctx->state = MSG_STATE_OPEN;
            Msg_ConsumeInstantControls(ctx, data, maxLen);
            if (ctx->cursorOffset >= maxLen && ctx->state == MSG_STATE_OPEN)
            {
                if (ctx->fadeTimer > 0)
                {
                    // stays in MSG_STATE_OPEN, no input needed
                }
                else if (MSG_PARAM_CMD(ctx->entry->param) == MSG_PARAM_FADE)
                {
                    ctx->state = MSG_STATE_CLOSE;
                    return;
                }
                else
                {
                    ctx->state = ctx->hasChoice ? MSG_STATE_CHOICE : MSG_STATE_DONE;
                    return;
                }
            }
        }
        return;
    }

    if (ctx->state == MSG_STATE_CHOICE)
    {
        s16 move = Msg_InputMoveChoice(play);
        if (move != 0)
        {
            ctx->choiceIndex = (ctx->choiceIndex == 0) ? 1 : 0;
        }
        if (Msg_InputAcceptPressed(play))
        {
            ctx->state = MSG_STATE_CLOSE;
        }
        return;
    }

    if (ctx->state == MSG_STATE_DONE)
    {
        if (Msg_InputAcceptPressed(play))
        {
            ctx->state = MSG_STATE_CLOSE;
        }
        return;
    }

    if (ctx->state == MSG_STATE_OPEN)
    {
        if (Msg_InputAcceptPressed(play))
        {
            Msg_SkipToNextStop(ctx, data, maxLen);
            return;
        }

        if (ctx->waitTimer > 0)
        {
            ctx->waitTimer--;
            return;
        }

        if (ctx->textSpeed > 1)
        {
            ctx->speedCounter++;
            if (ctx->speedCounter < ctx->textSpeed)
            {
                return;
            }
            ctx->speedCounter = 0;
        }

        if (ctx->cursorOffset >= maxLen && ctx->fadeTimer > 0)
        {
            ctx->fadeTimer--;
            if (ctx->fadeTimer <= 0)
            {
                ctx->state = MSG_STATE_CLOSE;
            }
            return;
        }

        if (ctx->cursorOffset >= maxLen)
        {
            ctx->state = ctx->hasChoice ? MSG_STATE_CHOICE : MSG_STATE_DONE;
            return;
        }

        s16 bytes = 1;
        Font_FindIndex(&data[ctx->cursorOffset], &bytes);
        if (bytes <= 0)
        {
            bytes = 1;
        }
        ctx->cursorOffset += bytes;

        Msg_ConsumeInstantControls(ctx, data, maxLen);

        if (ctx->cursorOffset >= maxLen && ctx->state == MSG_STATE_OPEN)
        {
            if (ctx->fadeTimer > 0)
            {
                return;
            }
            ctx->state = ctx->hasChoice ? MSG_STATE_CHOICE : MSG_STATE_DONE;
        }
    }
}

/* The letters of a text box, laid out first, then drawn: all shadows at once,
 * then the letters one run per color (on the 3DS one draw call each). */
#define MSG_DRAW_MAX 512
static FontGlyph sMsgGlyphs[MSG_DRAW_MAX];
static u8 sMsgColor[MSG_DRAW_MAX][3];

void Message_Draw(MessageContext* msgCtx, const nFont* font, f32 boxX, f32 boxY, f32 scale)
{
    if (!msgCtx || !font)
    {
        return;
    }

    if (msgCtx->state == MSG_STATE_NONE || !msgCtx->entry || !msgCtx->entry->data)
    {
        return;
    }

    int count = 0;

    f32 penX = boxX + 16.0f;
    f32 penY = boxY + 12.0f;
    u8 r = 255, g = 255, b = 255, a = 255;

    const char* data = msgCtx->entry->data;
    s16 pos = msgCtx->pageStartOffset;

    while (pos < msgCtx->cursorOffset && data[pos] != '\0')
    {
        unsigned char cmd = (unsigned char)data[pos];

        if (cmd == MSG_CTRL_COLOR)
        {
            if (data[pos + 1] == '\0')
            {
                break;
            }
            Msg_GetColorRGBA((u8)data[pos + 1], &r, &g, &b);
            pos += 2;
            continue;
        }
        if (cmd == MSG_CTRL_SPEED || cmd == MSG_CTRL_WAIT)
        {
            if (data[pos + 1] == '\0')
            {
                break;
            }
            pos += 2;
            continue;
        }
        if (cmd == MSG_CTRL_SFX)
        {
            if (data[pos + 1] == '\0' || data[pos + 2] == '\0')
            {
                break;
            }
            pos += 3;
            continue;
        }
        if (cmd == MSG_CTRL_CHOICE_2)
        {
            pos += 1;
            continue;
        }
        if (cmd == MSG_CTRL_BOX_BREAK)
        {
            break;
        }
        if (cmd == '\n')
        {
            penX = boxX + 16.0f;
            penY += (f32)font->lineHeight * scale;
            pos += 1;
            continue;
        }

        s16 bytes = 1;
        s16 idx = Font_FindIndex(&data[pos], &bytes);
        if (bytes <= 0)
        {
            bytes = 1;
        }

        if (idx > 0 && count < MSG_DRAW_MAX) // 0 is the space: nothing to draw
        {
            FontGlyph* gl = &sMsgGlyphs[count];
            Font_GlyphCell(font, idx, &gl->srcX, &gl->srcY);
            gl->x = penX;
            gl->y = penY;
            sMsgColor[count][0] = r;
            sMsgColor[count][1] = g;
            sMsgColor[count][2] = b;
            count++;
        }
        penX += Font_Advance(font, idx) * scale;

        pos += bytes;
    }

    // the shadows, then the letters: a run for each color
    Font_DrawGlyphs(font, sMsgGlyphs, count, 1.5f * scale, 1.5f * scale, scale, 0, 0, 0, 150);
    for (int start = 0; start < count;)
    {
        int end = start + 1;
        while (end < count && memcmp(sMsgColor[end], sMsgColor[start], 3) == 0)
        {
            end++;
        }
        Font_DrawGlyphs(font, &sMsgGlyphs[start], end - start, 0.0f, 0.0f, scale, sMsgColor[start][0],
                        sMsgColor[start][1], sMsgColor[start][2], a);
        start = end;
    }
}