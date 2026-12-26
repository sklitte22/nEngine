#pragma once

/* Input window (Tools > Input): the game's input actions, one row each, with a
 * button for Wii (GameCube pad), 3DS and PC (a key and a gamepad button).
 * Reads and writes GAME/tables/input_table.h (see include/input.h); the game
 * uses the new table after a rebuild. */

void InputEditor_Toggle(void);
bool InputEditor_IsOpen(void);
void InputEditor_Draw(void); // inside the ImGui frame

/* True while a row listens for a key: the editor's own shortcuts keep off. */
bool InputEditor_WantsKeys(void);
