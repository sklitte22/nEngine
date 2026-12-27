#ifndef SAVE_H
#define SAVE_H

#include "types.h"
#include <stdbool.h>

struct PlayState;

/* Event flags: what has happened in the game ("got the sword", "saw the intro").
 * Numbered 0..EVENT_FLAG_COUNT-1; the game picks what each number means.
 * Cutscenes set them (the Set Flag command, a start cutscene's "once" flag), the
 * game's code reads and sets them:
 *
 *   if (Flags_GetEvent(12)) { ... }   // has it happened?
 *   Flags_SetEvent(12);
 */
#define EVENT_FLAG_COUNT 512
#define EVENT_FLAG_NONE 0xFFFF // "no flag"

typedef struct SaveContext
{
    u8 eventFlags[EVENT_FLAG_COUNT / 8];
    // where the player was when the game was saved (Save_Write fills it in)
    s16 scene;
    u8 header;
    u8 spawn; // SPAWN_NONE: the scene's first Player
} SaveContext;

extern SaveContext gSaveContext;

bool Flags_GetEvent(u16 flag);
void Flags_SetEvent(u16 flag);
void Flags_ClearEvent(u16 flag);

/*
 * Saving. A save file holds the event flags, where the player was, and the
 * game's own data: a struct the game picks (hearts, items, ...) and hands to
 * the engine once. The engine writes and reads it; the game decides what is in it.
 *
 *   typedef struct { u8 hearts; u8 items[24]; } MyGameSave;
 *   MyGameSave gMyGame;
 *   Save_SetGameData(&gMyGame, sizeof(gMyGame));   // once, at the start
 *
 *   Save_Write(play, 0);                 // save in slot 0 (here: scene, header, spawn)
 *   if (Save_Read(0)) Save_Continue(play); // load slot 0 and go where it was saved
 *   Save_New();                          // a new game: no flags, the game data zeroed
 *
 * Slots 0..SAVE_SLOT_COUNT-1, one file each:
 *   PC:  GAME/save/save0.nsav (next to the game's assets)
 *   Wii: sd:/apps/<game name>/save/ (Dolphin: save/ on its SD card)
 *   3DS: sdmc:/3ds/<game name>/ (romfs: cannot be written)
 * <game name> is "name" in the game's project.json.
 * A file has a version and a checksum: a broken one is not read. If the game's
 * struct grows, an older file still reads (the new part is zero).
 */
#define SAVE_SLOT_COUNT 3

typedef struct SaveSlotInfo
{
    bool exists;
    bool broken; // there, but not readable (checksum, version)
    s16 scene;
    u8 header;
    u8 spawn;
    u32 gameSize; // the game data's size in the file
} SaveSlotInfo;

void Save_SetGameData(void* data, u32 size);
bool Save_Write(struct PlayState* play, u8 slot); // play NULL: gSaveContext's place as it is
bool Save_Read(u8 slot);
bool Save_Exists(u8 slot);
bool Save_Delete(u8 slot);
bool Save_GetInfo(u8 slot, SaveSlotInfo* info); // what a slot holds, without loading it
void Save_New(void);
void Save_Continue(struct PlayState* play); // to gSaveContext's scene, header and spawn
const char* Save_GetPath(u8 slot);         // the slot's file (for messages)

#ifdef NE_DEBUG
/* The debug save test (L+R+D-left, PC F8): a file of its own, savetest.nsav in
 * the save folder, written and read by the same code as the slots. The game's
 * saves are not touched. */
const char* Save_TestPath(void);
bool Save_TestWrite(u32 value);
int Save_TestRead(u32* value); // 1: read, 0: no file, -1: broken
#endif

#endif
