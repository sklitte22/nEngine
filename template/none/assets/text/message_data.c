#include "message.h"

/* The game's text boxes: { textId, fade, box type, box position, text }.
 * Message_Open(play, textId) shows one. The last line (text NULL) ends the table. */
const MessageEntry gMessageTable[] = {
    { 0x0001, 0, TEXTBOX_TYPE_BLACK, TEXTBOX_POS_BOTTOM, "Hello!" },

    { 0x0000, 0, 0, 0, NULL },
};
