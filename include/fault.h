#ifndef FAULT_H
#define FAULT_H

#include "types.h"
#include <stdbool.h>

/* The crash screen: black, with a title and an explanation. Once shown, the
 * game stops (Play_Update does nothing) and the screen stays until a restart.
 * For mistakes in the game's data that can't be played past, such as an exit
 * to a spawn that doesn't exist. Lines break at '\n' and wrap at the edge.
 *
 *   Fault_Show("Missing spawn", "Exit 2 goes to scene %d, spawn %d.", scene, spawn); */
void Fault_Show(const char* title, const char* format, ...);
bool Fault_Active(void);
void Fault_Draw(void); // over everything (Hud_Draw calls it)

#endif
