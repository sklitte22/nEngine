#include "editor_music.hpp"
#include "editor_wav.hpp"
#include "editor_sound.hpp"
#include "editor_hud.hpp"
#include "editor_atlas.hpp"
#include "editor_setup.hpp"
#include "editor_input.hpp"
#include "editor_cam.hpp"
#include "editor_undo.hpp"
#include "editor_material.hpp"
#include "editor_inspector.hpp"
#include "editor_project.hpp"
#include "editor_light.hpp"
#include "editor_scene.hpp"
#include <stdio.h>
#include <nfd.h>
#include "editor_sd_deploy.hpp"

#include <string.h>
#include <stddef.h>
#include <stdlib.h>
#include "raylib.h"
#include "raymath.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <string>

#include "editor_cutscenes.hpp"

using json = nlohmann::json;

namespace fs = std::filesystem;

static /* A path saved in a project (a .nproj, the recent list) that is gone, because the
 * game project moved: the part after "assets/" in this game's assets folder, if
 * that is there. So a project can be moved (or the engine split from the game)
 * without breaking its scenes. Otherwise the path stays as it is. */
static std::string RebaseAssetPath(const std::string& path)
{
    if (path.empty())
        return path;
    std::error_code ec;
    if (fs::exists(path, ec))
        return path;
    size_t at = path.rfind("/assets/");
    if (at == std::string::npos)
        return path;
    std::string moved = std::string(Engine_GetAssetPath(path.substr(at + 8).c_str()));
    if (fs::exists(moved, ec) || fs::is_directory(fs::path(moved).parent_path(), ec))
        return moved;
    return path;
}

static void RebaseAssetPath(char* path, size_t size)
{
    std::string moved = RebaseAssetPath(std::string(path));
    if (moved != path)
    {
        Debug_Log("moved: %s -> %s", path, moved.c_str());
        snprintf(path, size, "%s", moved.c_str());
    }
}

std::vector<std::string> LoadRecentProjectsFromJson(int& outCount)
{
    std::vector<std::string> result;
    outCount = 0;

    std::ifstream in("editor_save.json");
    if (!in.is_open())
    {
        return result;
    }

    nlohmann::json root;
    try
    {
        in >> root;
    }
    catch (...)
    {
        return result;
    }

    if (root.contains("recent_projects") && root["recent_projects"].is_array())
    {
        for (const auto& item : root["recent_projects"])
        {
            if (item.is_string() && result.size() < 15)
            {
                std::string p = RebaseAssetPath(item.get<std::string>());
                if (!p.empty())
                {
                    result.push_back(p);
                }
            }
        }
    }

    outCount = static_cast<int>(result.size());
    return result;
}

// the file name of a path
const char* GetFilenameFromPath(const char* path)
{
    if (path == NULL)
    {
        return "";
    }

    const char* lastSlash = strrchr(path, '/');
    if (lastSlash != NULL)
    {
        return lastSlash + 1;
    }

    const char* lastBackslash = strrchr(path, '\\');
    if (lastBackslash != NULL)
    {
        return lastBackslash + 1;
    }

    return path;
}

// the folder of a path
void GetDirectoryFromPath(const char* fullPath, char* outDir, size_t maxLen)
{
    const char* lastSlash = strrchr(fullPath, '/');
    if (lastSlash == NULL)
    {
        lastSlash = strrchr(fullPath, '\\');
    }

    if (lastSlash != NULL)
    {
        size_t len = (size_t)(lastSlash - fullPath + 1);
        if (len >= maxLen)
        {
            len = maxLen - 1;
        }
        strncpy(outDir, fullPath, len);
        outDir[len] = '\0';
    }
    else
    {
        strncpy(outDir, "./", maxLen);
    }
}

/* The scene headers' envs (version 6): names, lights, sky, fog. Field by field,
 * so the light structs can grow without breaking saved projects. */
struct SavedEnv
{
    char name[64];
    float ambient[3];
    float key[3];
    float keyStrength;
    float fill[3];
    float fillStrength;
    float sky[3];
    float horizon[3];
    float fogColor[3];
    float fogStart;
    float fogEnd;
    u8 fogOn;
    // added later: an older save's SavedEnv ends before these (EnvBlock_Read)
    u8 bloomOn;
    float bloomThreshold;
    float bloomIntensity;
    float keyDir[2]; // pitch, yaw (degrees)
    float fillDir[2];
    u8 gradeOn;
    float gradeTint[3];
    float gradeContrast;
    float gradeSaturation;
    float gradeBrightness;
};
#define SAVED_ENV_V1_SIZE (offsetof(SavedEnv, fogOn) + sizeof(u8) + 3) // up to fogOn, padded

static void EnvBlock_Write(FILE* file, Inspector* inspector)
{
    u32 headers = 16, envs = 16, size = sizeof(SavedEnv);
    fwrite(&headers, sizeof(u32), 1, file);
    fwrite(&envs, sizeof(u32), 1, file);
    fwrite(&size, sizeof(u32), 1, file);
    for (u32 h = 0; h < headers; h++)
    {
        for (u32 e = 0; e < envs; e++)
        {
            const Environment* env = &inspector->header[h].environment[e];
            SavedEnv s;
            memset(&s, 0, sizeof(s));
            memcpy(s.name, inspector->header[h].envNames[e], sizeof(s.name));
            memcpy(s.ambient, env->lightInfo.ambient, sizeof(s.ambient));
            memcpy(s.key, env->lightInfo.key.color, sizeof(s.key));
            s.keyStrength = env->lightInfo.key.strength;
            memcpy(s.fill, env->lightInfo.fill.color, sizeof(s.fill));
            s.fillStrength = env->lightInfo.fill.strength;
            memcpy(s.sky, env->sky, sizeof(s.sky));
            memcpy(s.horizon, env->horizon, sizeof(s.horizon));
            memcpy(s.fogColor, env->fog.color, sizeof(s.fogColor));
            s.fogStart = env->fog.start;
            s.fogEnd = env->fog.end;
            s.fogOn = env->fogOn ? 1 : 0;
            s.bloomOn = env->bloomOn ? 1 : 0;
            s.bloomThreshold = env->bloomThreshold;
            s.bloomIntensity = env->bloomIntensity;
            s.keyDir[0] = env->lightInfo.key.dir.x;
            s.keyDir[1] = env->lightInfo.key.dir.y;
            s.fillDir[0] = env->lightInfo.fill.dir.x;
            s.fillDir[1] = env->lightInfo.fill.dir.y;
            s.gradeOn = env->gradeOn ? 1 : 0;
            memcpy(s.gradeTint, env->gradeTint, sizeof(s.gradeTint));
            s.gradeContrast = env->gradeContrast;
            s.gradeSaturation = env->gradeSaturation;
            s.gradeBrightness = env->gradeBrightness;
            fwrite(&s, sizeof(s), 1, file);
        }
    }
}

static void EnvBlock_Read(FILE* file, Inspector* inspector)
{
    u32 headers = 0, envs = 0, size = 0;
    if (fread(&headers, sizeof(u32), 1, file) != 1 || fread(&envs, sizeof(u32), 1, file) != 1 ||
        fread(&size, sizeof(u32), 1, file) != 1 || size < SAVED_ENV_V1_SIZE || size > 4096 || headers > 16 || envs > 16)
    {
        return;
    }
    for (u32 h = 0; h < headers; h++)
    {
        for (u32 e = 0; e < envs; e++)
        {
            // an older save's entry is shorter: the fields it lacks keep their defaults
            SavedEnv s;
            memset(&s, 0, sizeof(s));
            s.bloomThreshold = 0.6f;
            s.bloomIntensity = 1.0f;
            s.keyDir[0] = -45.0f;
            s.keyDir[1] = 30.0f;
            s.fillDir[0] = -45.0f;
            s.fillDir[1] = 210.0f;
            s.gradeTint[0] = s.gradeTint[1] = s.gradeTint[2] = 1.0f;
            s.gradeContrast = s.gradeSaturation = s.gradeBrightness = 1.0f;
            size_t take = size < sizeof(s) ? size : sizeof(s);
            if (fread(&s, take, 1, file) != 1)
            {
                return;
            }
            if (size > take)
            {
                fseek(file, (long)(size - take), SEEK_CUR);
            }
            Environment* env = &inspector->header[h].environment[e];
            s.name[sizeof(s.name) - 1] = '\0';
            memcpy(inspector->header[h].envNames[e], s.name, sizeof(s.name));
            memcpy(env->lightInfo.ambient, s.ambient, sizeof(s.ambient));
            memcpy(env->lightInfo.key.color, s.key, sizeof(s.key));
            env->lightInfo.key.strength = s.keyStrength;
            memcpy(env->lightInfo.fill.color, s.fill, sizeof(s.fill));
            env->lightInfo.fill.strength = s.fillStrength;
            memcpy(env->sky, s.sky, sizeof(s.sky));
            memcpy(env->horizon, s.horizon, sizeof(s.horizon));
            memcpy(env->fog.color, s.fogColor, sizeof(s.fogColor));
            env->fog.start = s.fogStart;
            env->fog.end = s.fogEnd;
            env->fogOn = s.fogOn != 0;
            env->bloomOn = s.bloomOn != 0;
            env->bloomThreshold = s.bloomThreshold;
            env->bloomIntensity = s.bloomIntensity;
            env->lightInfo.key.dir.x = s.keyDir[0];
            env->lightInfo.key.dir.y = s.keyDir[1];
            env->lightInfo.fill.dir.x = s.fillDir[0];
            env->lightInfo.fill.dir.y = s.fillDir[1];
            env->gradeOn = s.gradeOn != 0;
            memcpy(env->gradeTint, s.gradeTint, sizeof(env->gradeTint));
            env->gradeContrast = s.gradeContrast;
            env->gradeSaturation = s.gradeSaturation;
            env->gradeBrightness = s.gradeBrightness;
        }
    }
}

/* Version 9: how many headers the scene has, the open one and their names. */
static void HeaderBlock_Write(FILE* file, Inspector* inspector)
{
    u32 count = (u32)inspector->headerCount, cur = (u32)inspector->curHeader, names = 16, size = sizeof(inspector->headerNames[0]);
    fwrite(&count, sizeof(u32), 1, file);
    fwrite(&cur, sizeof(u32), 1, file);
    fwrite(&names, sizeof(u32), 1, file);
    fwrite(&size, sizeof(u32), 1, file);
    fwrite(inspector->headerNames, size, names, file);
}

static bool HeaderBlock_Read(FILE* file, Inspector* inspector)
{
    u32 count = 0, cur = 0, names = 0, size = 0;
    if (fread(&count, sizeof(u32), 1, file) != 1 || fread(&cur, sizeof(u32), 1, file) != 1 ||
        fread(&names, sizeof(u32), 1, file) != 1 || fread(&size, sizeof(u32), 1, file) != 1 ||
        names != 16 || size != sizeof(inspector->headerNames[0]) || count < 1 || count > 15)
    {
        return false;
    }
    if (fread(inspector->headerNames, size, names, file) != names)
    {
        return false;
    }
    for (int h = 0; h < 16; h++)
    {
        inspector->headerNames[h][sizeof(inspector->headerNames[h]) - 1] = '\0';
    }
    inspector->headerCount = (int)count;
    inspector->curHeader = cur < count ? (int)cur : 0;
    return true;
}

/* Version 10: each cutscene's flags, then each header's start cutscenes. */
static void StartCsBlock_Write(FILE* file, Inspector* inspector)
{
    u32 cutscenes = (u32)inspector->cutsceneCount;
    fwrite(&cutscenes, sizeof(u32), 1, file);
    for (u32 c = 0; c < cutscenes; c++)
    {
        fwrite(&inspector->cutscenes[c].flags, sizeof(u8), 1, file);
    }
    u32 headers = 16;
    fwrite(&headers, sizeof(u32), 1, file);
    for (u32 h = 0; h < headers; h++)
    {
        const EditorSceneHeader* hd = &inspector->header[h];
        u32 count = (u32)hd->startCsCount;
        fwrite(&count, sizeof(u32), 1, file);
        for (u32 i = 0; i < count; i++)
        {
            s32 v[3] = { hd->startCs[i].spawn, hd->startCs[i].cutscene, hd->startCs[i].onceFlag };
            fwrite(v, sizeof(s32), 3, file);
        }
    }
}

/* Version 11: each cutscene's cue points, field by field. */
static void CueBlock_Write(FILE* file, Inspector* inspector)
{
    u32 cutscenes = (u32)inspector->cutsceneCount;
    fwrite(&cutscenes, sizeof(u32), 1, file);
    for (u32 c = 0; c < cutscenes; c++)
    {
        const CutsceneData* cs = &inspector->cutscenes[c];
        u32 count = cs->cuePoints ? cs->cuePointsCount : 0;
        fwrite(&count, sizeof(u32), 1, file);
        for (u32 i = 0; i < count; i++)
        {
            const CutsceneCuePoint* p = &cs->cuePoints[i];
            fwrite(&p->frame, sizeof(s16), 1, file);
            fwrite(&p->channel, sizeof(u8), 1, file);
            fwrite(&p->mode, sizeof(u8), 1, file);
            fwrite(&p->value, sizeof(u16), 1, file);
            fwrite(&p->pos, sizeof(Vec3f), 1, file);
            fwrite(&p->rot, sizeof(Vec3s), 1, file);
        }
    }
}

static void CueBlock_Read(FILE* file, Inspector* inspector)
{
    u32 cutscenes = 0;
    if (fread(&cutscenes, sizeof(u32), 1, file) != 1)
        return;
    for (u32 c = 0; c < cutscenes; c++)
    {
        u32 count = 0;
        if (fread(&count, sizeof(u32), 1, file) != 1 || count > 4096)
            return;
        CutsceneCuePoint* points = count ? (CutsceneCuePoint*)calloc(count, sizeof(CutsceneCuePoint)) : NULL;
        for (u32 i = 0; i < count; i++)
        {
            CutsceneCuePoint* p = &points[i];
            if (fread(&p->frame, sizeof(s16), 1, file) != 1 || fread(&p->channel, sizeof(u8), 1, file) != 1 ||
                fread(&p->mode, sizeof(u8), 1, file) != 1 || fread(&p->value, sizeof(u16), 1, file) != 1 ||
                fread(&p->pos, sizeof(Vec3f), 1, file) != 1 || fread(&p->rot, sizeof(Vec3s), 1, file) != 1)
            {
                free(points);
                return;
            }
            if (p->channel >= CS_CUE_CHANNELS)
                p->channel = CS_CUE_CHANNELS - 1;
        }
        if ((int)c < inspector->cutsceneCount)
        {
            free(inspector->cutscenes[c].cuePoints);
            inspector->cutscenes[c].cuePoints = points;
            inspector->cutscenes[c].cuePointsCount = (u16)count;
        }
        else
        {
            free(points);
        }
    }
}

/* Version 12: each header's music: mode, then the song's name (32 bytes). */
static void MusicBlock_Write(FILE* file, Inspector* inspector)
{
    u32 headers = 16;
    fwrite(&headers, sizeof(u32), 1, file);
    for (u32 h = 0; h < headers; h++)
    {
        u8 mode = (u8)inspector->header[h].musicMode;
        fwrite(&mode, sizeof(u8), 1, file);
        fwrite(inspector->header[h].music, 1, sizeof(inspector->header[h].music), file);
    }
}

static void MusicBlock_Read(FILE* file, Inspector* inspector)
{
    u32 headers = 0;
    if (fread(&headers, sizeof(u32), 1, file) != 1 || headers > 16)
        return;
    for (u32 h = 0; h < headers; h++)
    {
        u8 mode = 0;
        char name[32];
        if (fread(&mode, sizeof(u8), 1, file) != 1 || fread(name, 1, sizeof(name), file) != sizeof(name))
            return;
        name[sizeof(name) - 1] = '\0';
        inspector->header[h].musicMode = mode <= MUSIC_SILENT ? mode : MUSIC_KEEP;
        memcpy(inspector->header[h].music, name, sizeof(name));
    }
}

/* The rooms' extra objects (version 13): u32 rooms, then each: u32 count, its s16 ids. */
static void RoomBlock_Write(FILE* file, Inspector* inspector)
{
    u32 rooms = ROOM_MAX;
    fwrite(&rooms, sizeof(u32), 1, file);
    for (u32 r = 0; r < rooms; r++)
    {
        const RoomObjects* ro = &inspector->roomObjects[r];
        u32 count = (u32)(ro->count < 0 ? 0 : ro->count > ROOM_EXTRA_OBJECTS ? ROOM_EXTRA_OBJECTS : ro->count);
        fwrite(&count, sizeof(u32), 1, file);
        fwrite(ro->ids, sizeof(s16), count, file);
    }
}

static void RoomBlock_Read(FILE* file, Inspector* inspector)
{
    u32 rooms = 0;
    if (fread(&rooms, sizeof(u32), 1, file) != 1 || rooms > ROOM_MAX)
        return;
    for (u32 r = 0; r < rooms; r++)
    {
        RoomObjects* ro = &inspector->roomObjects[r];
        u32 count = 0;
        if (fread(&count, sizeof(u32), 1, file) != 1 || count > ROOM_EXTRA_OBJECTS)
            return;
        if (fread(ro->ids, sizeof(s16), count, file) != count)
            return;
        ro->count = (int)count;
    }
}

/* The actors as projects before version 13 kept them: no room. The same
 * fields in the same order, so the new struct starts the same way. */
typedef struct EngineActorSpawnV12
{
    int actorId;
    bool selectable;
    int selectedMode;
    Vector3 pos;
    Vector3 rot;
    Vector3 scale;
    u32 param[2];
    int camId;
    bool visibleInAllHeaders;
    bool visibleInHeader[16];
    int objectIdx;
    bool showModels[128];
} EngineActorSpawnV12;

typedef struct ActorInfoV12
{
    int count;
    EngineActorSpawnV12 actorSpawn[512];
} ActorInfoV12;

static_assert(offsetof(EngineActorSpawn, room) >= sizeof(EngineActorSpawnV12), "the room comes after the old fields");

static void ActorInfo_ReadV12(FILE* file, Inspector* inspector)
{
    ActorInfoV12* old = (ActorInfoV12*)calloc(1, sizeof(ActorInfoV12));
    if (!old)
        return;
    fread(old, sizeof(ActorInfoV12), 1, file);
    inspector->actorInfo.count = old->count;
    for (int i = 0; i < 512; i++)
    {
        memcpy(&inspector->actorInfo.actorSpawn[i], &old->actorSpawn[i], sizeof(EngineActorSpawnV12));
        inspector->actorInfo.actorSpawn[i].room = ROOM_ALL; // as before rooms: always there
    }
    free(old);
}

static void StartCsBlock_Read(FILE* file, Inspector* inspector)
{
    u32 cutscenes = 0;
    if (fread(&cutscenes, sizeof(u32), 1, file) != 1)
        return;
    for (u32 c = 0; c < cutscenes; c++)
    {
        u8 flags = 0;
        if (fread(&flags, sizeof(u8), 1, file) != 1)
            return;
        if ((int)c < inspector->cutsceneCount)
            inspector->cutscenes[c].flags = flags;
    }
    u32 headers = 0;
    if (fread(&headers, sizeof(u32), 1, file) != 1 || headers > 16)
        return;
    for (u32 h = 0; h < headers; h++)
    {
        EditorSceneHeader* hd = &inspector->header[h];
        u32 count = 0;
        if (fread(&count, sizeof(u32), 1, file) != 1 || count > EDITOR_MAX_START_CS)
            return;
        for (u32 i = 0; i < count; i++)
        {
            s32 v[3];
            if (fread(v, sizeof(s32), 3, file) != 3)
                return;
            hd->startCs[i].spawn = v[0];
            hd->startCs[i].cutscene = v[1];
            hd->startCs[i].onceFlag = v[2];
        }
        hd->startCsCount = (int)count;
    }
}

/* A project from before version 9: as many headers as its actors and lights use. */
static void HeaderCount_FromContent(Inspector* inspector)
{
    int count = 1;
    for (int a = 0; a < inspector->actorInfo.count; a++)
        for (int h = count; h < 15; h++)
            if (inspector->actorInfo.actorSpawn[a].visibleInHeader[h])
                count = h + 1;
    for (int l = 0; l < inspector->lightInfo.count; l++)
        for (int h = count; h < 15; h++)
            if (inspector->lightInfo.lights[l].visibleInHeader[h])
                count = h + 1;
    inspector->headerCount = count;
    inspector->curHeader = 0;
}

/* Version 7: the exits and the collision surfaces' settings, field by field. */
static void ExitBlock_Write(FILE* file, Inspector* inspector)
{
    u32 exits = (u32)inspector->exitCount;
    fwrite(&exits, sizeof(u32), 1, file);
    for (u32 i = 0; i < exits; i++)
    {
        const EditorExit* e = &inspector->exits[i];
        s32 v[4] = { e->scene, e->header, e->spawn, e->fade };
        fwrite(v, sizeof(v), 1, file);
    }
    u32 surfaces = inspector->surfaceData ? (u32)inspector->surfaceDataCount : 0;
    fwrite(&surfaces, sizeof(u32), 1, file);
    for (u32 s = 0; s < surfaces; s++)
    {
        const CollisionSurfaceData* d = &inspector->surfaceData[s];
        u8 v[6] = { d->material, d->ignoreCameraCollision, d->ignorePlayerCollision,
                    d->ignoreProjectileCollision, d->camId, d->exit };
        fwrite(v, sizeof(v), 1, file);
        fwrite(d->name, 1, sizeof(d->name), file); // version 8: by material name
    }
}

static void ExitBlock_Read(FILE* file, Inspector* inspector, u32 version)
{
    u32 exits = 0;
    if (fread(&exits, sizeof(u32), 1, file) != 1 || exits > MAX_EXITS)
        return;
    for (u32 i = 0; i < exits; i++)
    {
        s32 v[4];
        if (fread(v, sizeof(v), 1, file) != 1)
            return;
        inspector->exits[i] = (EditorExit){ v[0], v[1], v[2], v[3] };
        inspector->exitCount = (int)i + 1;
    }
    u32 surfaces = 0;
    if (fread(&surfaces, sizeof(u32), 1, file) != 1 || surfaces > 0xFFFF)
        return;
    free(inspector->surfaceData);
    inspector->surfaceData = (CollisionSurfaceData*)calloc(surfaces ? surfaces : 1, sizeof(CollisionSurfaceData));
    inspector->surfaceDataCount = (int)surfaces;
    for (u32 s = 0; s < surfaces; s++)
    {
        u8 v[6];
        if (fread(v, sizeof(v), 1, file) != 1)
            return;
        CollisionSurfaceData* d = &inspector->surfaceData[s];
        d->material = v[0];
        d->ignoreCameraCollision = v[1] != 0;
        d->ignorePlayerCollision = v[2] != 0;
        d->ignoreProjectileCollision = v[3] != 0;
        d->camId = v[4];
        d->exit = v[5];
        if (version >= 8 && fread(d->name, 1, sizeof(d->name), file) == sizeof(d->name))
            d->name[sizeof(d->name) - 1] = '\0';
    }
}

static bool WriteProjectBinary(Inspector* inspector, const char* targetPath)
{
    FILE* file = fopen(targetPath, "wb");
    if (!file)
    {
        TraceLog(LOG_ERROR, "Could not open the file for saving: %s", targetPath);
        return false;
    }

    fwrite("NPRJ", 1, 4, file);
    u32 version = 13; // 13: actors have a room, then the rooms' extra objects; 12: then each header's music; 5: hierarchy folders at the end; 6: then the scene header envs; 7: then exits + surfaces; 8: surfaces named; 9: then the headers; 10: then cutscene flags + start cutscenes; 11: then cue points
    fwrite(&version, sizeof(u32), 1, file);
    fwrite(&inspector->mapPath, sizeof(inspector->mapPath), 1, file);
    fwrite(&inspector->actorInfo, sizeof(ActorInfo), 1, file);
    fwrite(&inspector->camCtx, sizeof(CameraCtx), 1, file);
    fwrite(&inspector->lightInfo, sizeof(EngineLightInfo), 1, file);
    fwrite(inspector->sceneName, 1, sizeof(inspector->sceneName), file);
    fwrite(&inspector->timeLine, sizeof(TimeLine), 1, file);
    // cutscene count
    fwrite(&inspector->cutsceneCount, sizeof(int), 1, file);

    for (int i = 0; i < inspector->cutsceneCount; i++)
    {
        CutsceneData* cutscene = &inspector->cutscenes[i];

        TraceLog(LOG_INFO,
                 "Cutscene %d: camPoints=%p count=%d csCmd=%p cmdCount=%d",
                 i,
                 (void*)cutscene->camPoints,
                 cutscene->camPointsCount,
                 (void*)cutscene->csCmd,
                 cutscene->cmdCount);

        // Grunnleggende data
        fwrite(cutscene->name, sizeof(cutscene->name), 1, file);
        fwrite(&cutscene->frameDuration, sizeof(cutscene->frameDuration), 1, file);
        TraceLog(LOG_INFO, "#########Frame Count: %d", cutscene->frameDuration);
        fwrite(&cutscene->camPointsCount, sizeof(cutscene->camPointsCount), 1, file);

        // Camera points
        if (cutscene->camPoints != NULL && cutscene->camPointsCount > 0)
        {
            fwrite(
                cutscene->camPoints,
                sizeof(CutsceneCamPoint),
                (size_t)cutscene->camPointsCount,
                file);
        }

        u16 cmdCount = cutscene->cmdCount;

        fwrite(&cmdCount, sizeof(u16), 1, file);

        if (cmdCount > 0)
        {
            if (!cutscene->csCmd)
            {
                fclose(file);
                return false;
            }

            fwrite(
                cutscene->csCmd,
                sizeof(CutsceneCommands),
                cmdCount,
                file);
        }
    }

    fwrite(&inspector->selectableCount,
           sizeof(int),
           1,
           file);

    for (int i = 0; i < inspector->selectableCount; i++)
    {
        SelectableRef* src = &inspector->selectables[i];

        SavedSelectableRef saved = {
            .type = src->type,
            .index = src->index,
            .radius = src->radius,
        };

        snprintf(saved.name, sizeof(saved.name), "%s", src->name ? src->name : "");

        fwrite(&saved, sizeof(saved), 1, file);
    }

    fwrite(inspector->savePath, 1, sizeof(inspector->savePath), file);

    fwrite(inspector->exportPath, 1, sizeof(inspector->exportPath), file);

    Hierarchy_Write(file, inspector);

    EnvBlock_Write(file, inspector);

    ExitBlock_Write(file, inspector);

    HeaderBlock_Write(file, inspector);

    StartCsBlock_Write(file, inspector);
    CueBlock_Write(file, inspector);
    MusicBlock_Write(file, inspector);
    RoomBlock_Write(file, inspector);

    fclose(file);
    TraceLog(LOG_INFO, "Project saved to: %s", targetPath);
    return true;
}

/* The scene as it is now, to another file: savePath stays (the reload's session copy). */
bool Inspector_WriteProjectTo(Inspector* inspector, const char* path)
{
    return inspector && path && WriteProjectBinary(inspector, path);
}

void Inspector_SaveProject(Inspector* inspector)
{
    if (!inspector)
    {
        return;
    }

    // saved before: the same path
    if (inspector->savePath[0] != '\0')
    {
        WriteProjectBinary(inspector, inspector->savePath);
        return;
    }

    // no path yet: ask, and keep it
    nfdchar_t* path = NULL;

    nfdfilteritem_t filter = {
        "Nengine Project",
        "nproj"
    };

    nfdresult_t result = NFD_SaveDialog(
        &path,
        &filter,
        1,
        NULL,
        "scene_project.nproj");

    if (result == NFD_OKAY)
    {
        if (WriteProjectBinary(inspector, path))
        {
            snprintf(inspector->savePath, sizeof(inspector->savePath), "%s", path);
        }

        NFD_FreePath(path);
    }
    else if (result == NFD_CANCEL)
    {
        TraceLog(LOG_INFO, "Save cancelled");
    }
    else if (result == NFD_ERROR)
    {
        TraceLog(LOG_ERROR, "NFD error: %s", NFD_GetError());
    }
}

void LoadScene(Inspector* inspector)
{
    if (inspector->currentMap != NULL)
    {
        FreeNMap(inspector->currentMap);
        inspector->currentMap = NULL;
    }

    inspector->currentMap = LoadNMap(inspector->mapPath);
    inspector->isSceneSelected = true;

    CollisionHeader* colHeader = GetCollisionHeader(inspector->currentMap);

    if (colHeader != NULL)
    {
        inspector->collision.colHeader = colHeader;
    }
}

static void RecordOpenedProjectInJson(const char* openedPath)
{
    if (!openedPath || openedPath[0] == '\0' || strstr(openedPath, "/.reload/") != NULL || strstr(openedPath, "/.editor_state/") != NULL)
    {
        return; // nothing, or a session copy (auto reload, start screen)
    }

    const char* jsonFilePath = "editor_save.json";
    const size_t maxEntries = 15;
    nlohmann::json root;

    std::ifstream in(jsonFilePath);
    if (in.is_open())
    {
        try
        {
            in >> root;
        }
        catch (...)
        {
            root = nlohmann::json::object();
        }
    }

    nlohmann::json list = nlohmann::json::array();
    if (root.contains("recent_projects") && root["recent_projects"].is_array())
    {
        for (const auto& entry : root["recent_projects"])
        {
            if (entry.is_string())
            {
                std::string p = entry.get<std::string>();
                if (!p.empty() && p != openedPath)
                {
                    list.push_back(p);
                }
            }
        }
    }

    // newest first
    list.insert(list.begin(), std::string(openedPath));

    // at most 15
    while (list.size() > maxEntries)
    {
        list.erase(list.end() - 1);
    }

    root["current_project"] = std::string(openedPath);
    root["recent_projects"] = list;
    root["count"] = static_cast<int>(list.size());

    std::ofstream out(jsonFilePath, std::ios::binary | std::ios::trunc);
    if (out.is_open())
    {
        out << root.dump(2) << '\n';
    }
}

void Inspector_LoadProjectFromPath(Inspector* inspector, const char* path)
{
    if (!inspector || !path || path[0] == '\0')
        return;

    Undo_Clear(); // the history points at the old project's lists
    Editor_ClearActors(inspector); // spawned again from the loaded list

    FILE* file = fopen(path, "rb");
    if (!file)
    {
        TraceLog(LOG_ERROR, "Could not open the project file: %s", path);
        return;
    }

    char magic[5];
    if (fread(magic, 1, 4, file) != 4)
    {
        fclose(file);
        return;
    }
    magic[4] = '\0';

    if (memcmp(magic, "NPRJ", 4) != 0)
    {
        fclose(file);
        return;
    }

    uint32_t version = 0;
    fread(&version, sizeof(uint32_t), 1, file);
    Debug_Log("VERISON %d", version);

    fread(&inspector->mapPath, 1, sizeof(inspector->mapPath), file);
    inspector->mapPath[sizeof(inspector->mapPath) - 1] = '\0';
    RebaseAssetPath(inspector->mapPath, sizeof(inspector->mapPath));
    if (version >= 13)
        fread(&inspector->actorInfo, sizeof(ActorInfo), 1, file);
    else
        ActorInfo_ReadV12(file, inspector); // no rooms yet: every actor in all rooms
    fread(&inspector->camCtx, sizeof(CameraCtx), 1, file);
    fread(&inspector->lightInfo, sizeof(EngineLightInfo), 1, file);
    fread(&inspector->sceneName, 1, sizeof(inspector->sceneName), file);
    fread(&inspector->timeLine, sizeof(TimeLine), 1, file);

    fread(&inspector->cutsceneCount, sizeof(int), 1, file);

    if (inspector->cutsceneCount < 0 || inspector->cutsceneCount > 256)
    {
        TraceLog(LOG_ERROR, "Invalid cutscene count");
        fclose(file);
        return;
    }

    if (inspector->cutsceneCount > 0)
    {
        inspector->cutscenes = (CutsceneData*)calloc(
            (size_t)inspector->cutsceneCount,
            sizeof(CutsceneData));

        if (!inspector->cutscenes)
        {
            fclose(file);
            return;
        }
    }
    else
    {
        inspector->cutscenes = NULL;
    }

    for (int i = 0; i < inspector->cutsceneCount; i++)
    {
        CutsceneData* cutscene = &inspector->cutscenes[i];

        fread(cutscene->name, sizeof(cutscene->name), 1, file);

        long pos = ftell(file);
        size_t result = fread(
            &cutscene->frameDuration,
            sizeof(cutscene->frameDuration),
            1,
            file);

        TraceLog(LOG_INFO,
                 "FrameDuration: pos=%ld result=%zu size=%zu value=%d",
                 pos,
                 result,
                 sizeof(cutscene->frameDuration),
                 cutscene->frameDuration);

        fread(&cutscene->camPointsCount, sizeof(cutscene->camPointsCount), 1, file);

        if (cutscene->camPointsCount > 0)
        {
            cutscene->camPoints = (CutsceneCamPoint*)calloc(
                (size_t)cutscene->camPointsCount,
                sizeof(CutsceneCamPoint));

            if (cutscene->camPoints)
            {
                fread(
                    cutscene->camPoints,
                    sizeof(CutsceneCamPoint),
                    (size_t)cutscene->camPointsCount,
                    file);
            }
        }

        // READ commands
        if (version >= 4)
        {
            if (fread(&cutscene->cmdCount, sizeof(u16), 1, file) != 1)
            {
                TraceLog(LOG_ERROR, "Failed to read cutscene commands count");
                fclose(file);
                return;
            }

            if (cutscene->cmdCount > 0)
            {
                cutscene->csCmd = (CutsceneCommands*)calloc(
                    cutscene->cmdCount,
                    sizeof(CutsceneCommands));

                if (!cutscene->csCmd)
                {
                    fclose(file);
                    return;
                }

                if (fread(
                        cutscene->csCmd,
                        sizeof(CutsceneCommands),
                        cutscene->cmdCount,
                        file) != cutscene->cmdCount)
                {
                    fclose(file);
                    return;
                }
            }
        }
    }
    inspector->selectableCount = 0;

    int savedCount = 0;
    if (fread(&savedCount, sizeof(int), 1, file) != 1 ||
        savedCount < 0 || savedCount > 256)
    {
        TraceLog(LOG_ERROR, "Invalid selectable count");
        fclose(file);
        return;
    }

    for (int i = 0; i < savedCount; i++)
    {
        SavedSelectableRef saved;

        if (fread(&saved, sizeof(saved), 1, file) != 1)
        {
            TraceLog(LOG_ERROR, "Failed to read selectable %d", i);
            fclose(file);
            return;
        }

        switch (saved.type)
        {
            case SELECTION_ACTOR:
            {
                if (saved.index < 0 || saved.index >= 512)
                {
                    break;
                }

                EngineActorSpawn* actor =
                    &inspector->actorInfo.actorSpawn[saved.index];

                Select_Register(
                    inspector,
                    saved.type,
                    saved.index,
                    &actor->pos,
                    &actor->rot,
                    &actor->scale,
                    saved.radius,
                    &actor->selectedMode);

                SelectableRef* registered =
                    &inspector->selectables[inspector->selectableCount - 1];

                memcpy(registered->name, saved.name, sizeof(registered->name));
                registered->name[sizeof(registered->name) - 1] = '\0';
                break;
            }

            case SELECTION_LIGHT:
            {
                EngineLight* light = &inspector->lightInfo.lights[saved.index];
                Select_Register(
                    inspector,
                    saved.type,
                    saved.index,
                    &light->pos,
                    &light->dir,
                    NULL,
                    saved.radius,
                    &light->selectedMode);

                SelectableRef* registered =
                    &inspector->selectables[inspector->selectableCount - 1];

                memcpy(registered->name, saved.name, sizeof(registered->name));
                registered->name[sizeof(registered->name) - 1] = '\0';
                break;
            }

            case SELECTION_CAMERA:
            {
                Cam* cam = &inspector->camCtx.camera[saved.index];
                Select_Register(
                    inspector,
                    saved.type,
                    saved.index,
                    &cam->pos,
                    &cam->rot,
                    NULL,
                    saved.radius,
                    &cam->selectedMode);

                SelectableRef* registered =
                    &inspector->selectables[inspector->selectableCount - 1];

                memcpy(registered->name, saved.name, sizeof(registered->name));
                registered->name[sizeof(registered->name) - 1] = '\0';
                break;
            }

            default:
                break;
        }
    }

    Debug_Log("%s", inspector->mapPath);

    LoadScene(inspector);

    if (version >= 2)
    {
        fread(inspector->savePath, 1, sizeof(inspector->savePath), file);
        inspector->savePath[sizeof(inspector->savePath) - 1] = '\0';
        RebaseAssetPath(inspector->savePath, sizeof(inspector->savePath));
    }

    if (version >= 3)
    {
        fread(inspector->exportPath, 1, sizeof(inspector->exportPath), file);
        inspector->exportPath[sizeof(inspector->exportPath) - 1] = '\0';
        RebaseAssetPath(inspector->exportPath, sizeof(inspector->exportPath));
    }

    inspector->folderCount = 0;
    if (version >= 5)
    {
        Hierarchy_Read(file, inspector);
    }
    if (version >= 6)
    {
        EnvBlock_Read(file, inspector);
    }
    inspector->exitCount = 0;
    free(inspector->surfaceData);
    inspector->surfaceData = NULL;
    inspector->surfaceDataCount = 0;
    if (version >= 7)
    {
        ExitBlock_Read(file, inspector, version);
    }
    if (version < 9 || !HeaderBlock_Read(file, inspector))
    {
        HeaderCount_FromContent(inspector);
    }
    for (int h = 0; h < 16; h++)
    {
        inspector->header[h].startCsCount = 0;
    }
    if (version >= 10)
    {
        StartCsBlock_Read(file, inspector);
    }
    if (version >= 11)
    {
        CueBlock_Read(file, inspector);
    }
    for (int h = 0; h < 16; h++)
    {
        inspector->header[h].musicMode = MUSIC_KEEP; // older projects: what plays goes on
        inspector->header[h].music[0] = '\0';
    }
    if (version >= 12)
    {
        MusicBlock_Read(file, inspector);
    }
    memset(inspector->roomObjects, 0, sizeof(inspector->roomObjects));
    if (version >= 13)
    {
        RoomBlock_Read(file, inspector);
    }

    LoadScene(inspector);

    if (path && path[0] != '\0')
    {
        snprintf(inspector->savePath, sizeof(inspector->savePath), "%s", path);
        RecordOpenedProjectInJson(inspector->savePath);
    }

    fclose(file);

    ResolveCamPointIds(inspector);
}

void Inspector_LoadProject(Inspector* inspector)
{
    if (!inspector)
    {
        return;
    }

    nfdchar_t* path = NULL;

    nfdfilteritem_t filter = {
        "Nengine Project",
        "nproj"
    };

    nfdresult_t result = NFD_OpenDialog(
        &path,
        &filter,
        1,
        NULL);

    if (result == NFD_OKAY)
    {
        Inspector_LoadProjectFromPath(inspector, path);
        NFD_FreePath(path);
    }
    else if (result == NFD_CANCEL)
    {
        TraceLog(LOG_INFO, "Load cancelled");
    }
    else
    {
        TraceLog(LOG_ERROR, "NFD error: %s", NFD_GetError());
    }
}

void Inspector_ImportMap(Inspector* inspector)
{
    nfdchar_t* path = NULL;

    nfdfilteritem_t filter = {
        "Nengine Scene",
        "nmap"
    };

    nfdresult_t result = NFD_OpenDialog(
        &path,
        &filter,
        1,
        NULL);

    if (result == NFD_OKAY)
    {
        if (inspector->availableSceneCount < MAX_SCENES)
        {
            int idx = inspector->availableSceneCount;

            const char* fileName = GetFileNameWithoutExt(path);

            snprintf(
                inspector->availableScenes[idx].name,
                sizeof(inspector->availableScenes[idx].name),
                "%s",
                fileName);

            snprintf(
                inspector->availableScenes[idx].path,
                sizeof(inspector->availableScenes[idx].path),
                "%s",
                path);

            // Last inn scenen
            inspector->availableScenes[idx].map = LoadNMap(path);

            inspector->availableSceneCount++;

            inspector->currentMap = inspector->availableScenes[idx].map;
            inspector->isSceneSelected = true;

            snprintf(
                inspector->mapPath,
                sizeof(inspector->mapPath),
                "%s",
                path);

            TraceLog(
                LOG_INFO,
                "Loaded scene [%d]: %s",
                idx,
                fileName);

            LoadScene(inspector);
        }
        else
        {
            TraceLog(LOG_WARNING, "MAX_SCENES reached");
        }

        NFD_FreePath(path);
    }
    else if (result == NFD_ERROR)
    {
        TraceLog(LOG_ERROR, "NFD error: %s", NFD_GetError());
    }
}

void RenderInspectorWindow(Inspector* inspector)
{
    float panelWidth = 280.0f;
    float menuBarHeight = 20.0f; // the toolbar along the top
    float screenWidth = (float)GetScreenWidth();
    float screenHeight = (float)GetScreenHeight() - menuBarHeight;

    ImGui::SetNextWindowPos(ImVec2(screenWidth - panelWidth, menuBarHeight), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(panelWidth, screenHeight), ImGuiCond_Always);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoCollapse;

    ImGui::Begin("Inspector Panel", NULL, flags);

    Scene_DrawUI(inspector);
    ImGui::Separator();

    ImGui::End();
}

void RenderLeftPanel(Inspector* inspector)
{
    float panelWidth = 200.0f;
    float menuBarHeight = 20.0f; // the toolbar along the top
    float screenHeight = (float)GetScreenHeight() - menuBarHeight;

    ImGui::SetNextWindowPos(ImVec2(0, menuBarHeight), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(panelWidth, screenHeight), ImGuiCond_Always);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoCollapse;

    ImGui::Begin("Left Panel", NULL, flags);

    Hierarchy_Draw(inspector);

    ImGui::End();
}

void DrawContextMenu(Inspector* inspector)
{
    if (ImGui::Begin("Left Panel", nullptr, ImGuiWindowFlags_NoMove))
    {
        if (ImGui::BeginPopupContextWindow("LeftPanelContextMenu", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            if (ImGui::MenuItem("New Actor"))
            {
                Engine_ActorSpawn(inspector);
            }
            if (ImGui::MenuItem("New Light Source"))
            {
                Engine_Light_Spawn(&inspector->lightInfo, inspector);
            }
            if (ImGui::MenuItem("New Camera"))
            {
                Engine_CameraSpawn(inspector);
            }
            ImGui::EndPopup();
        }
    }
    ImGui::End();
}

void DrawTopToolbar(Inspector* inspector)
{
    bool cmdOrCtrl = IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER) ||
                     IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);

    if (cmdOrCtrl && IsKeyPressed(KEY_S) && !SoundEditor_WantsKeys() && !InputEditor_WantsKeys())
    {
        Project_SaveScene(inspector); // .nproj + .nscene
    }

    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu("File"))
        {
            Project_DrawFileMenuItems(inspector); // New Scene, Open Scene
            ImGui::Separator();

            if (inspector->currentMap == nullptr && ImGui::MenuItem("Open Map File"))
            {
                Inspector_ImportMap(inspector); // only while no map is open: Scene > Import Map puts one in a scene
            }

            if (ImGui::MenuItem("Load", "Ctrl+O"))
            {
                Inspector_LoadProject(inspector);
            }

            if (ImGui::BeginMenu("Open Recent"))
            {
                int recentCount = 0;
                std::vector<std::string> recentProjects = LoadRecentProjectsFromJson(recentCount);

                if (recentCount == 0)
                {
                    ImGui::MenuItem("(No recent projects)");
                }
                else
                {
                    for (int i = 0; i < recentCount; i++)
                    {
                        const std::string& fullPath = recentProjects[i];
                        std::string label = fs::path(fullPath).filename().string();

                        // unique ids: two files may have the same name in different folders
                        std::string menuLabel = label + "##recent_" + std::to_string(i);

                        if (ImGui::MenuItem(menuLabel.c_str()))
                        {
                            Inspector_LoadProjectFromPath(inspector, fullPath.c_str());
                        }
                    }
                }

                ImGui::Separator();

                bool selected = false;
                if (ImGui::MenuItem("Clear Recent", (const char*)nullptr, &selected, recentCount > 0))
                {
                    std::ifstream in("editor_save.json");
                    nlohmann::json root;
                    if (in.is_open())
                    {
                        try
                        {
                            in >> root;
                        }
                        catch (...)
                        {
                        }
                    }

                    root["recent_projects"] = nlohmann::json::array();
                    root["count"] = 0;

                    std::ofstream out("editor_save.json", std::ios::binary | std::ios::trunc);
                    if (out.is_open())
                    {
                        out << root.dump(2) << '\n';
                    }
                }

                ImGui::EndMenu();
            }

            // the rest needs an open map
            ImGui::BeginDisabled(inspector->currentMap == nullptr);

            if (ImGui::MenuItem("Save", "Ctrl+S"))
            {
                Project_SaveScene(inspector);
            }

            if (ImGui::MenuItem("Export Scene to game"))
            {
                Inspector_ExportScene(inspector);
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Exit"))
            {
                // Logikk
            }

            ImGui::EndDisabled();

            ImGui::EndMenu();
        }

        Project_DrawMenus(inspector); // Project and Scene

        if (ImGui::BeginMenu("Edit"))
        {
            const bool kNotChecked = false;
            char label[128];
            snprintf(label, sizeof(label), "Undo %s", Undo_UndoLabel());
            if (ImGui::MenuItem(Undo_CanUndo() ? label : "Undo", "Cmd+Z", kNotChecked, Undo_CanUndo()))
            {
                Undo_Undo(inspector);
            }
            snprintf(label, sizeof(label), "Redo %s", Undo_RedoLabel());
            if (ImGui::MenuItem(Undo_CanRedo() ? label : "Redo", "Cmd+Shift+Z", kNotChecked, Undo_CanRedo()))
            {
                Undo_Redo(inspector);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Tools"))
        {
            if (ImGui::MenuItem("HUD Editor", nullptr, HudEditor_IsOpen()))
            {
                HudEditor_Toggle();
            }
            if (ImGui::MenuItem("Atlas Editor", nullptr, AtlasEditor_IsOpen()))
            {
                AtlasEditor_Toggle();
            }
            if (ImGui::MenuItem("Setup Check..."))
            {
                SetupCheck_Open();
            }

            if (ImGui::MenuItem("Input", nullptr, InputEditor_IsOpen()))
            {
                InputEditor_Toggle();
            }

            if (ImGui::MenuItem("Sound Editor", nullptr, SoundEditor_IsOpen()))
            {
                SoundEditor_Toggle();
            }

            if (ImGui::MenuItem("Music", nullptr, MusicEditor_IsOpen()))
            {
                MusicEditor_Toggle();
            }

            if (ImGui::MenuItem("Wavs", nullptr, WavEditor_IsOpen()))
            {
                WavEditor_Toggle();
            }

            if (ImGui::MenuItem("Material Editor", nullptr, MaterialEditor_IsOpen()))
            {
                MaterialEditor_Toggle();
            }

            ImGui::Separator();
            if (ImGui::MenuItem("New Actor..."))
            {
                ActorCreate_Open();
            }

            ImGui::EndMenu();
        }

        Viewport_DrawWindowMenu(inspector->viewSettings);

        // Platform for Build & Run: the make targets in the root makefile.
        //   PC  -> rp (raylib), 3DS -> r3 (Azahar), Wii -> rw (Dolphin)
        static int sRunPlatform = 0;
        static const char* kRunPlatformNames[] = { "PC", "3DS", "Wii" };
        static const char* kRunCommands[] = {
            "make -C '" NENGINE_TOP_DIR "' rp",
            "make -C '" NENGINE_TOP_DIR "' r3",
            "make -C '" NENGINE_TOP_DIR "' rw",
        };

        ImGui::SetNextItemWidth(70.0f);
        ImGui::Combo("##runPlatform", &sRunPlatform, kRunPlatformNames, IM_ARRAYSIZE(kRunPlatformNames));

        if (ImGui::Button("Build & Run"))
        {
            system(kRunCommands[sRunPlatform]);
        }

        // 3DS / Wii: build and copy to the SD card
        SdDeploy_DrawMenuBar(sRunPlatform);

        if (inspector->exportPath[0] != '\0')
        {
            if (ImGui::Button("Export, Build & Run"))
            {

                Inspector_ExportScene(inspector);
                system(kRunCommands[sRunPlatform]);
            }
        }

        ImGui::EndMainMenuBar();
    }
}