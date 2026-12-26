/* Input actions (see the engine's include/input.h). Made by the editor's
 * Tools > Input window, which rewrites this file: comments here are not kept.
 * In code: Input_Pressed(play, INPUT_...), Input_Held, Input_Released.
 *
 * Wii column: GameCube controller. PC: a key and a gamepad button. */

DEFINE_INPUT       (INPUT_A,       GC_A,      CTR_A,      PC_KEY(SPACE),     PC_PAD(RIGHT_FACE_DOWN))
DEFINE_INPUT       (INPUT_B,       GC_B,      CTR_B,      PC_KEY(D),         PC_PAD(RIGHT_FACE_RIGHT))
