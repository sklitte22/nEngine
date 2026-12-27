/*
 * Event flags and save files (save.h).
 *
 * File: "NSAV", u16 version, u16 0, u32 game data size, u32 checksum (FNV-1a of
 * all that follows), then: s16 scene, u8 header, u8 spawn, the event flags, the
 * game data. Numbers are little-endian; the game data is written as the game's
 * struct is in memory (a save is for the platform it was made on).
 * Written to a .tmp file first, so a save cut off half way never replaces a good one.
 */
#include "save.h"

#include "play.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef __PC__
#include <sys/types.h>
#endif

#define SAVE_VERSION 1
#define SAVE_HEADER_SIZE 16
#define SAVE_PLACE_SIZE 4

SaveContext gSaveContext = { .scene = -1, .spawn = SPAWN_NONE };

static void* sGameData = NULL;
static u32 sGameSize = 0;

/* ---------------------------------------------------------------- flags */

bool Flags_GetEvent(u16 flag)
{
    if (flag >= EVENT_FLAG_COUNT)
    {
        return false;
    }
    return (gSaveContext.eventFlags[flag >> 3] >> (flag & 7)) & 1;
}

void Flags_SetEvent(u16 flag)
{
    if (flag < EVENT_FLAG_COUNT)
    {
        gSaveContext.eventFlags[flag >> 3] |= (u8)(1 << (flag & 7));
    }
}

void Flags_ClearEvent(u16 flag)
{
    if (flag < EVENT_FLAG_COUNT)
    {
        gSaveContext.eventFlags[flag >> 3] &= (u8)~(1 << (flag & 7));
    }
}

/* ---------------------------------------------------------------- where the files go */

/* The game's name (project.json), from the makefile: its folder on the SD
 * card (sd:/3ds/<name>/, sd:/apps/<name>/). */
#ifndef NENGINE_APP_NAME
#define NENGINE_APP_NAME "nengine"
#endif

static const char* Save_Dir(void)
{
    static char dir[512];
    if (dir[0] != '\0')
    {
        return dir;
    }
#if defined(__3DS__)
    snprintf(dir, sizeof(dir), "sdmc:/3ds/" NENGINE_APP_NAME "/");
    mkdir("sdmc:/3ds", 0777);
#elif defined(__WII__)
    struct stat st;
    // a real Wii (Homebrew Channel) or Dolphin (the assets at the SD card's root)
    if (stat("sd:/apps/" NENGINE_APP_NAME, &st) == 0)
        snprintf(dir, sizeof(dir), "sd:/apps/" NENGINE_APP_NAME "/save/");
    else
        snprintf(dir, sizeof(dir), "sd:/save/");
#else
    // next to the game's assets folder: GAME/save/
    snprintf(dir, sizeof(dir), "%s../save/", Engine_GetAssetPath(""));
#endif
    // the folder, without its last slash
    char folder[512];
    snprintf(folder, sizeof(folder), "%s", dir);
    size_t n = strlen(folder);
    if (n > 0 && folder[n - 1] == '/')
    {
        folder[n - 1] = '\0';
    }
    mkdir(folder, 0777); // already there: fails, fine
    return dir;
}

const char* Save_GetPath(u8 slot)
{
    static char path[600];
    snprintf(path, sizeof(path), "%ssave%u.nsav", Save_Dir(), (unsigned)slot);
    return path;
}

/* ---------------------------------------------------------------- bytes */

static u32 Fnv1a(const u8* data, u32 size)
{
    u32 h = 2166136261u;
    for (u32 i = 0; i < size; i++)
    {
        h ^= data[i];
        h *= 16777619u;
    }
    return h;
}

static void PutU16(u8* p, u16 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
}

static void PutU32(u8* p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

static u16 GetU16(const u8* p)
{
    return (u16)(p[0] | (p[1] << 8));
}

static u32 GetU32(const u8* p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

/* The whole file in memory (malloc'd), checked; NULL if missing or broken. */
static u8* Save_LoadPath(const char* path, u32* outSize, bool* broken)
{
    *broken = false;
    FILE* f = fopen(path, "rb");
    if (f == NULL)
    {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < SAVE_HEADER_SIZE + SAVE_PLACE_SIZE + (long)sizeof(gSaveContext.eventFlags) || size > 1024 * 1024)
    {
        fclose(f);
        *broken = true;
        return NULL;
    }
    u8* buf = malloc((size_t)size);
    if (buf == NULL || fread(buf, 1, (size_t)size, f) != (size_t)size)
    {
        free(buf);
        fclose(f);
        *broken = true;
        return NULL;
    }
    fclose(f);

    u32 gameSize = GetU32(buf + 8);
    bool ok = memcmp(buf, "NSAV", 4) == 0 && GetU16(buf + 4) == SAVE_VERSION &&
              (u32)size == SAVE_HEADER_SIZE + SAVE_PLACE_SIZE + sizeof(gSaveContext.eventFlags) + gameSize &&
              GetU32(buf + 12) == Fnv1a(buf + SAVE_HEADER_SIZE, (u32)size - SAVE_HEADER_SIZE);
    if (!ok)
    {
        free(buf);
        *broken = true;
        return NULL;
    }
    *outSize = (u32)size;
    return buf;
}

static u8* Save_Load(u8 slot, u32* outSize, bool* broken)
{
    *broken = false;
    if (slot >= SAVE_SLOT_COUNT)
    {
        return NULL;
    }
    return Save_LoadPath(Save_GetPath(slot), outSize, broken);
}

/* ---------------------------------------------------------------- the API */

void Save_SetGameData(void* data, u32 size)
{
    sGameData = data;
    sGameSize = data ? size : 0;
}

/* A save file at path: gSaveContext's place and flags, then gameSize bytes of
 * game. Written to path.tmp first, then renamed. */
static bool Save_WritePath(const char* path, const void* game, u32 gameSize)
{
    u32 flagsSize = sizeof(gSaveContext.eventFlags);
    u32 size = SAVE_HEADER_SIZE + SAVE_PLACE_SIZE + flagsSize + gameSize;
    u8* buf = calloc(1, size);
    if (buf == NULL)
    {
        return false;
    }
    u8* p = buf + SAVE_HEADER_SIZE;
    PutU16(p, (u16)gSaveContext.scene);
    p[2] = gSaveContext.header;
    p[3] = gSaveContext.spawn;
    memcpy(p + SAVE_PLACE_SIZE, gSaveContext.eventFlags, flagsSize);
    if (gameSize > 0)
    {
        memcpy(p + SAVE_PLACE_SIZE + flagsSize, game, gameSize);
    }
    memcpy(buf, "NSAV", 4);
    PutU16(buf + 4, SAVE_VERSION);
    PutU16(buf + 6, 0);
    PutU32(buf + 8, gameSize);
    PutU32(buf + 12, Fnv1a(buf + SAVE_HEADER_SIZE, size - SAVE_HEADER_SIZE));

    char tmp[620];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE* f = fopen(tmp, "wb");
    bool ok = f != NULL && fwrite(buf, 1, size, f) == size;
    if (f != NULL)
    {
        ok = (fclose(f) == 0) && ok;
    }
    free(buf);
    if (!ok)
    {
        remove(tmp);
        Debug_Log("Save: could not write %s", tmp);
        return false;
    }
    remove(path); // some SD card file systems do not rename over a file
    if (rename(tmp, path) != 0)
    {
        Debug_Log("Save: could not rename %s", tmp);
        return false;
    }
    return true;
}

bool Save_Write(struct PlayState* play, u8 slot)
{
    if (slot >= SAVE_SLOT_COUNT)
    {
        return false;
    }
    if (play != NULL)
    {
        gSaveContext.scene = play->sceneId;
        gSaveContext.header = play->sceneCtx.curHeader;
        gSaveContext.spawn = play->transitionCtx.nextEntrance; // the spawn the player came in by
    }
    return Save_WritePath(Save_GetPath(slot), sGameData, sGameSize);
}

bool Save_Read(u8 slot)
{
    u32 size = 0;
    bool broken = false;
    u8* buf = Save_Load(slot, &size, &broken);
    if (buf == NULL)
    {
        if (broken)
        {
            Debug_Log("Save: slot %u is broken (%s)", (unsigned)slot, Save_GetPath(slot));
        }
        return false;
    }
    const u8* p = buf + SAVE_HEADER_SIZE;
    u32 flagsSize = sizeof(gSaveContext.eventFlags);
    gSaveContext.scene = (s16)GetU16(p);
    gSaveContext.header = p[2];
    gSaveContext.spawn = p[3];
    memcpy(gSaveContext.eventFlags, p + SAVE_PLACE_SIZE, flagsSize);

    // the game's data: as much as both have; a struct that grew gets zeros
    u32 fileGame = GetU32(buf + 8);
    if (sGameSize > 0)
    {
        memset(sGameData, 0, sGameSize);
        memcpy(sGameData, p + SAVE_PLACE_SIZE + flagsSize, fileGame < sGameSize ? fileGame : sGameSize);
        if (fileGame != sGameSize)
        {
            Debug_Log("Save: slot %u has %u bytes of game data, the game's struct is %u", (unsigned)slot,
                      (unsigned)fileGame, (unsigned)sGameSize);
        }
    }
    free(buf);
    return true;
}

bool Save_Exists(u8 slot)
{
    SaveSlotInfo info;
    return Save_GetInfo(slot, &info) && info.exists && !info.broken;
}

bool Save_GetInfo(u8 slot, SaveSlotInfo* info)
{
    memset(info, 0, sizeof(*info));
    u32 size = 0;
    bool broken = false;
    u8* buf = Save_Load(slot, &size, &broken);
    if (buf == NULL)
    {
        info->exists = broken;
        info->broken = broken;
        return broken;
    }
    const u8* p = buf + SAVE_HEADER_SIZE;
    info->exists = true;
    info->scene = (s16)GetU16(p);
    info->header = p[2];
    info->spawn = p[3];
    info->gameSize = GetU32(buf + 8);
    free(buf);
    return true;
}

bool Save_Delete(u8 slot)
{
    if (slot >= SAVE_SLOT_COUNT)
    {
        return false;
    }
    return remove(Save_GetPath(slot)) == 0;
}

void Save_New(void)
{
    memset(gSaveContext.eventFlags, 0, sizeof(gSaveContext.eventFlags));
    gSaveContext.scene = -1;
    gSaveContext.header = 0;
    gSaveContext.spawn = SPAWN_NONE;
    if (sGameSize > 0)
    {
        memset(sGameData, 0, sGameSize);
    }
}

void Save_Continue(struct PlayState* play)
{
    if (play == NULL || gSaveContext.scene < 0)
    {
        return;
    }
    Play_SetTransitionEx(play, gSaveContext.scene, gSaveContext.header, gSaveContext.spawn, TRANS_FADE_BLACK);
}

/* ---------------------------------------------------------------- the debug save test */

#ifdef NE_DEBUG
const char* Save_TestPath(void)
{
    static char path[600];
    snprintf(path, sizeof(path), "%ssavetest.nsav", Save_Dir());
    return path;
}

bool Save_TestWrite(u32 value)
{
    u8 game[4];
    PutU32(game, value);
    return Save_WritePath(Save_TestPath(), game, sizeof(game));
}

int Save_TestRead(u32* value)
{
    u32 size = 0;
    bool broken = false;
    u8* buf = Save_LoadPath(Save_TestPath(), &size, &broken);
    if (buf == NULL)
    {
        return broken ? -1 : 0;
    }
    int result = -1;
    if (GetU32(buf + 8) == 4)
    {
        *value = GetU32(buf + SAVE_HEADER_SIZE + SAVE_PLACE_SIZE + sizeof(gSaveContext.eventFlags));
        result = 1;
    }
    free(buf);
    return result;
}
#endif
