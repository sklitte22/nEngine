#include "music.h"
#include "scene.h"
#include "play.h"
#include "lights.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "files.h"
#include "debug.h"
#include "matrix.h"
#include "nmat.h"
#include "object.h"

nScene* loadedScene;

/* Scene files before version 2 had four time-of-day envs (morning, day,
 * evening, night) and no sky or fog: day and night become env 0 and 1. */
static void Scene_UpgradeEnvV1(HeaderEnv* env)
{
    static const u8 kSky[2][3] = { { 60, 110, 230 }, { 6, 8, 30 } };
    static const u8 kHorizon[2][3] = { { 190, 210, 255 }, { 20, 30, 70 } };
    HeaderEnv day = env[1];
    HeaderEnv night = env[3];
    env[0] = day;
    env[1] = night;
    for (int e = 0; e < ENV_COUNT; e++)
    {
        int src = (e == 1) ? 1 : 0;
        if (e > 1)
        {
            memcpy(env[e].amb, day.amb, 3);
            memcpy(env[e].key, day.key, 3);
            memcpy(env[e].fill, day.fill, 3);
        }
        memcpy(env[e].sky, kSky[src], 3);
        memcpy(env[e].horizon, kHorizon[src], 3);
        memcpy(env[e].fog, kHorizon[src], 3);
        env[e].fogOn = 0;
        env[e].fogNear = 2000.0f;
        env[e].fogFar = 8000.0f;
    }
}

#define SCENE_FILE_VERSION 10 // the newest .nscene this engine reads (editor: export.cpp)

nScene* LoadnScene(const char* filename_relative)
{
    char scene_path[512];
    snprintf(scene_path, sizeof(scene_path), "%s.nscene", filename_relative);
    const char* full_path = Engine_GetAssetPath(scene_path);

    FILE* file = fopen(full_path, "rb");
    if (!file)
    {
        Debug_Error("scene %s: the file is missing", scene_path);
        return NULL;
    }

    char magic[5];
    if (fread(magic, 1, 4, file) != 4 || memcmp(magic, "nscn", 4) != 0)
    {
        Debug_Error("scene %s: not an .nscene file (export it again)", scene_path);
        fclose(file);
        return NULL;
    }
    magic[4] = '\0';

    nScene* loadedScene = (nScene*)calloc(1, sizeof(nScene)); // zeroed: Scene_Free can free a half-read one
    if (!loadedScene)
    {
        fclose(file);
        return NULL;
    }

    u16 version = ReadU16(file);
    if (version == 0 || version > SCENE_FILE_VERSION)
    {
        Debug_Error("scene %s: version %u is newer than this engine (%u): update the engine", scene_path, version, SCENE_FILE_VERSION);
        fclose(file);
        free(loadedScene);
        return NULL;
    }

    loadedScene->headerCount = ReadU16(file);
    Debug_Log("header count: %d", loadedScene->headerCount);
    if (loadedScene->headerCount == 0 || loadedScene->headerCount > 64)
    {
        Debug_Error("scene %s: broken (%u headers): open it in the editor and save it again", scene_path, loadedScene->headerCount);
        fclose(file);
        free(loadedScene);
        return NULL;
    }
    loadedScene->header = calloc(loadedScene->headerCount ? loadedScene->headerCount : 1, sizeof(SceneHeader));

    for (int i = 0; i < loadedScene->headerCount; i++)
    {
        SceneHeader* header = &loadedScene->header[i];

        char headerMagic[5];
        if (fread(headerMagic, 1, 4, file) != 4)
        {
            fclose(file);
            Scene_Free(loadedScene);
            return NULL;
        }
        headerMagic[4] = '\0';

        Debug_Log("%s", headerMagic);

        header->actorCount = ReadU16(file);
        Debug_Log("actor count: %d", header->actorCount);
        if (memcmp(headerMagic, "hdr", 3) != 0 || header->actorCount > 4096)
        {
            Debug_Error("scene %s: header %d is broken (file version %u): open the scene in the editor and save it again", scene_path, i, version);
            fclose(file);
            Scene_Free(loadedScene);
            return NULL;
        }
        header->actors = malloc(header->actorCount * sizeof(ActorSpawns));
        for (int a = 0; a < header->actorCount; a++)
        {
            ActorSpawns* actor = &header->actors[a];

            u16 actorIdx = ReadU16(file);
            actor->id = (s16)ReadU16(file);

            actor->pos.x = ReadFloat(file);
            actor->pos.y = ReadFloat(file);
            actor->pos.z = ReadFloat(file);

            actor->rot.x = ReadS16(file);
            actor->rot.y = ReadS16(file);
            actor->rot.z = ReadS16(file);

// the scale is not in the spawn struct:
            // read it into a temporary to keep the file position right
            Vec3f scale;
            fread(&scale, sizeof(Vec3f), 1, file);

            actor->param[0] = ReadU32(file);
            actor->param[1] = ReadU32(file);
        }

        header->lightCount = ReadS16(file);

        for (int e = 0; e < ENV_COUNT; e++)
        {
            HeaderEnv* env = &header->env[e];
            for (int c = 0; c < 3; c++)
                env->amb[c] = ReadU8(file);
            for (int c = 0; c < 3; c++)
                env->key[c] = ReadU8(file);
            for (int c = 0; c < 3; c++)
                env->fill[c] = ReadU8(file);

            if (version >= 2)
            {
                for (int c = 0; c < 3; c++)
                    env->sky[c] = ReadU8(file);
                for (int c = 0; c < 3; c++)
                    env->horizon[c] = ReadU8(file);
                for (int c = 0; c < 3; c++)
                    env->fog[c] = ReadU8(file);
                env->fogOn = ReadU8(file);
                env->fogNear = ReadFloat(file);
                env->fogFar = ReadFloat(file);
            }
            env->bloomOn = 0;
            env->bloomThreshold = 153; // 0.6
            env->bloomIntensity = 100;
            if (version >= 4)
            {
                env->bloomOn = ReadU8(file);
                env->bloomThreshold = ReadU8(file);
                env->bloomIntensity = ReadU8(file);
            }
            // the light directions (before version 6 the clock turned them)
            env->keyPitch = -45;
            env->keyYaw = 30;
            env->fillPitch = -45;
            env->fillYaw = 210;
            env->keyIntensity = 1.0f;
            env->fillIntensity = 1.0f;
            if (version >= 6)
            {
                env->keyPitch = ReadS16(file);
                env->keyYaw = ReadS16(file);
                env->fillPitch = ReadS16(file);
                env->fillYaw = ReadS16(file);
                env->keyIntensity = ReadFloat(file);
                env->fillIntensity = ReadFloat(file);
            }
            // version 9: color grading
            env->gradeOn = 0;
            memset(env->gradeTint, 255, 3);
            env->gradeContrast = env->gradeSaturation = env->gradeBrightness = 100;
            if (version >= 9)
            {
                env->gradeOn = ReadU8(file);
                for (int c = 0; c < 3; c++)
                    env->gradeTint[c] = ReadU8(file);
                env->gradeContrast = ReadU8(file);
                env->gradeSaturation = ReadU8(file);
                env->gradeBrightness = ReadU8(file);
            }
        }

        if (version < 2)
        {
            Scene_UpgradeEnvV1(header->env);
        }

        header->cameraCount = ReadU16(file);

        Debug_Log("Camera count: %d", header->cameraCount);
        if (header->cameraCount > 1024)
        {
            Debug_Error("scene %s: header %d is broken (%u cameras, file version %u): open the scene in the editor and save it again", scene_path, i, header->cameraCount, version);
            fclose(file);
            Scene_Free(loadedScene);
            return NULL;
        }

        header->cameras = calloc(header->cameraCount, sizeof(nCamera));
        for (int c = 0; c < header->cameraCount; c++)
        {
            nCamera* cam = &header->cameras[c];
            u16 idx = ReadU16(file);
            cam->id = idx;
            cam->fov = 60;
            cam->eye = ReadVec3f(file);
            cam->at = ReadVec3f(file);
            cam->mode = ReadU8(file);
        }
    }

    loadedScene->cutsceneCount = ReadU8(file);
    Debug_Log("cutscenes: %x", loadedScene->cutsceneCount);
    loadedScene->cutscenes = calloc(
        loadedScene->cutsceneCount,
        sizeof(CutsceneData));

    for (int i = 0; i < loadedScene->cutsceneCount; i++)
    {
        CutsceneData* cutscene = &loadedScene->cutscenes[i];
        cutscene->idx = ReadU16(file);
        cutscene->frameDuration = ReadS16(file);
        cutscene->camPointsCount = ReadU16(file);
        cutscene->camPoints = calloc(cutscene->camPointsCount, sizeof(CutsceneCamPoint));
        for (int p = 0; p < cutscene->camPointsCount; p++)
        {
            CutsceneCamPoint* cp = &cutscene->camPoints[p];
            cp->frame = ReadS16(file);
            cp->eye = ReadVec3f(file);
            cp->at = ReadVec3f(file);
            cp->mode = ReadU8(file);
            cp->fov = ReadFloat(file);
        }

        cutscene->cmdCount = ReadS16(file);
        cutscene->csCmd = calloc(cutscene->cmdCount, sizeof(CutsceneCommands));
        for (int c = 0; c < cutscene->cmdCount; c++)
        {
            CutsceneCommands* cmd = &cutscene->csCmd[c];
            cmd->id = ReadS16(file);
            cmd->frameStart = ReadU16(file);
            cmd->frameEnd = ReadU16(file);
            cmd->commands[0] = ReadS16(file);
            cmd->commands[1] = ReadS16(file);
            cmd->commands[2] = ReadS16(file);
        }
        Debug_Log("COMMANDS: %d", cutscene->cmdCount);
        Debug_Log("cs%d - frames: %i, points: %i", cutscene->idx, cutscene->frameDuration, cutscene->camPointsCount);
    }

    if (version >= 3)
    {
        loadedScene->exitCount = ReadU8(file);
        loadedScene->exits = calloc(loadedScene->exitCount ? loadedScene->exitCount : 1, sizeof(SceneExit));
        for (int e = 0; e < loadedScene->exitCount; e++)
        {
            SceneExit* ex = &loadedScene->exits[e];
            ex->scene = ReadS16(file);
            ex->header = ReadU8(file);
            ex->spawn = ReadU8(file);
            ex->fade = ReadU8(file);
        }
        loadedScene->surfaceExitCount = ReadU16(file);
        loadedScene->surfaceExits = calloc(loadedScene->surfaceExitCount ? loadedScene->surfaceExitCount : 1, 1);
        for (int s = 0; s < loadedScene->surfaceExitCount; s++)
        {
            loadedScene->surfaceExits[s] = ReadU8(file);
        }
    }

    // version 5: each cutscene's flags, then each header's start cutscenes
    for (int h = 0; h < loadedScene->headerCount; h++)
    {
        loadedScene->header[h].startCsCount = 0;
        loadedScene->header[h].startCs = NULL;
    }
    if (version >= 5)
    {
        for (int c = 0; c < loadedScene->cutsceneCount; c++)
        {
            loadedScene->cutscenes[c].flags = ReadU8(file);
        }
        for (int h = 0; h < loadedScene->headerCount; h++)
        {
            SceneHeader* hd = &loadedScene->header[h];
            hd->startCsCount = ReadU8(file);
            hd->startCs = calloc(hd->startCsCount ? hd->startCsCount : 1, sizeof(StartCutscene));
            for (int i = 0; i < hd->startCsCount; i++)
            {
                hd->startCs[i].spawn = ReadU8(file);
                hd->startCs[i].cutscene = ReadU8(file);
                hd->startCs[i].onceFlag = ReadU16(file);
            }
        }
    }

    // version 7: each cutscene's cue points
    if (version >= 7)
    {
        for (int c = 0; c < loadedScene->cutsceneCount; c++)
        {
            CutsceneData* cutscene = &loadedScene->cutscenes[c];
            cutscene->cuePointsCount = ReadU16(file);
            cutscene->cuePoints = calloc(cutscene->cuePointsCount ? cutscene->cuePointsCount : 1, sizeof(CutsceneCuePoint));
            for (int i = 0; i < cutscene->cuePointsCount; i++)
            {
                CutsceneCuePoint* p = &cutscene->cuePoints[i];
                p->frame = ReadS16(file);
                p->channel = ReadU8(file);
                p->mode = ReadU8(file);
                p->value = ReadU16(file);
                p->pos = ReadVec3f(file);
                p->rot.x = ReadS16(file);
                p->rot.y = ReadS16(file);
                p->rot.z = ReadS16(file);
                if (p->channel >= CS_CUE_CHANNELS)
                {
                    p->channel = CS_CUE_CHANNELS - 1;
                }
            }
        }
    }

    // version 8: each header's music (u8 mode, u8 length, the name)
    for (int h = 0; h < loadedScene->headerCount; h++)
    {
        loadedScene->header[h].musicMode = MUSIC_KEEP;
        loadedScene->header[h].music[0] = '\0';
    }
    if (version >= 8)
    {
        for (int h = 0; h < loadedScene->headerCount; h++)
        {
            SceneHeader* hd = &loadedScene->header[h];
            hd->musicMode = ReadU8(file);
            u8 len = ReadU8(file);
            for (int i = 0; i < len; i++)
            {
                u8 c = ReadU8(file);
                if (i < (int)sizeof(hd->music) - 1)
                    hd->music[i] = (char)c;
            }
            hd->music[len < sizeof(hd->music) ? len : sizeof(hd->music) - 1] = '\0';
        }
    }

    // version 10: each header's actors' rooms, then its rooms' object lists
    for (int h = 0; h < loadedScene->headerCount; h++)
    {
        SceneHeader* hd = &loadedScene->header[h];
        for (int a = 0; a < hd->actorCount; a++)
        {
            hd->actors[a].room = ROOM_ALL; // older scenes: every actor always there
        }
        hd->roomCount = 0;
        hd->rooms = NULL;
    }
    if (version >= 10)
    {
        for (int h = 0; h < loadedScene->headerCount; h++)
        {
            SceneHeader* hd = &loadedScene->header[h];
            for (int a = 0; a < hd->actorCount; a++)
            {
                hd->actors[a].room = (s8)ReadU8(file);
            }
            hd->roomCount = ReadU8(file);
            hd->rooms = calloc(hd->roomCount ? hd->roomCount : 1, sizeof(RoomObjectList));
            for (int r = 0; r < hd->roomCount; r++)
            {
                RoomObjectList* list = &hd->rooms[r];
                list->count = ReadU8(file);
                list->ids = calloc(list->count ? list->count : 1, sizeof(s16));
                for (int i = 0; i < list->count; i++)
                {
                    list->ids[i] = ReadS16(file);
                }
            }
        }
    }

    fclose(file); // all read: the map is a file of its own

    char map_path[512];
    snprintf(map_path, sizeof(map_path), "%s.nmap", filename_relative);

    const char* full_map_path = Engine_GetAssetPath(map_path);

    loadedScene->map = LoadNMap(full_map_path);
    if (!loadedScene->map)
    {
        Debug_Error("map %s: %s", map_path, gNMapLoadError);
        Scene_Free(loadedScene);
        return NULL;
    }

    return loadedScene;
}

/* everything LoadnScene made: headers (actor lists, cameras), cutscenes, the map */
void Scene_Free(nScene* scene)
{
    if (!scene)
    {
        return;
    }
    if (scene->header)
    {
        for (int h = 0; h < scene->headerCount; h++)
        {
            free(scene->header[h].actors);
            free(scene->header[h].cameras);
            free(scene->header[h].startCs);
            for (int r = 0; r < scene->header[h].roomCount; r++)
            {
                free(scene->header[h].rooms[r].ids);
            }
            free(scene->header[h].rooms);
        }
        free(scene->header);
    }
    if (scene->cutscenes)
    {
        for (int c = 0; c < scene->cutsceneCount; c++)
        {
            free(scene->cutscenes[c].camPoints);
            free(scene->cutscenes[c].csCmd);
            free(scene->cutscenes[c].cuePoints);
        }
        free(scene->cutscenes);
    }
    free(scene->exits);
    free(scene->surfaceExits);
    FreeNMap(scene->map);
    free(scene);
    if (loadedScene == scene)
    {
        loadedScene = NULL;
    }
}

const SceneExit* Scene_GetTriangleExit(const nScene* scene, const CollisionHeader* colHeader, int triIndex)
{
    if (!scene || !colHeader || triIndex < 0 || triIndex >= (int)colHeader->triangleCount)
    {
        return NULL;
    }
    u16 surface = colHeader->triangles[triIndex].mat_idx;
    if (surface >= scene->surfaceExitCount)
    {
        return NULL;
    }
    u8 exit = scene->surfaceExits[surface];
    if (exit == 0 || exit > scene->exitCount)
    {
        return NULL;
    }
    return &scene->exits[exit - 1];
}

/* ---- the scene's segments and colors (scene.h) ---- */

static nTex* sSceneSegments[GFX_SEGMENT_COUNT];
static nColor sSceneColors[OBJECT_STAGE_COLORS];
static u8 sSceneColorMask;

void Scene_SetSegment(u8 segment, nTex* tex)
{
    if (segment >= GFX_SEGMENT_FIRST && segment < GFX_SEGMENT_FIRST + GFX_SEGMENT_COUNT)
    {
        if (tex)
        {
            Platform_Tex_EnsureUploaded(tex);
        }
        sSceneSegments[segment - GFX_SEGMENT_FIRST] = tex;
    }
}

void Scene_SetColor(u8 stage, nColor color)
{
    if (stage < OBJECT_STAGE_COLORS)
    {
        sSceneColors[stage] = color;
        sSceneColorMask |= (u8)(1 << stage);
    }
}

void Scene_ClearColor(u8 stage)
{
    if (stage < OBJECT_STAGE_COLORS)
    {
        sSceneColorMask &= (u8)~(1 << stage);
    }
}

void Scene_ClearChanges(void)
{
    memset(sSceneSegments, 0, sizeof(sSceneSegments));
    sSceneColorMask = 0;
}

nMaterialSlot* Scene_FindMaterial(const char* name)
{
    if (loadedScene == NULL || loadedScene->map == NULL || loadedScene->map->roomNmb == NULL)
    {
        return NULL;
    }
    nMaterialSlot* m = Nmb_FindMaterial(loadedScene->map->roomNmb, (int)loadedScene->map->roomCount, name);
    if (m == NULL)
    {
        Debug_Error("Scene_FindMaterial: the scene has no material '%s'", name ? name : "");
    }
    return m;
}

nTex* Scene_GetMaterialExtra(const char* material, u8 index)
{
    return Material_GetExtra(Scene_FindMaterial(material), index);
}

nTex* Scene_GetMaterialTexture(const char* material, u8 slot)
{
    return Material_GetTexture(Scene_FindMaterial(material), slot);
}

void Scene_Load(PlayState* play, s16 SceneId)
{
    Scene_ClearChanges(); // nothing of the last scene's points into this one
    loadedScene = LoadnScene(gSceneTable[SceneId].filepath);
    play->scene.loadedScene = loadedScene;
}

void Scene_Update(PlayState* play)
{

#ifdef __WII_BUILD__
    Debug_Text(10, 32, 255, 0, 0, "WII BUILD");
#endif
}

void Scene_Draw(PlayState* play)
{
    Vec3f pos = (Vec3f){ 0, 0, 0 };
    Vec3s rot = (Vec3s){ 0, 0, 0 };
    Vec3f scale = (Vec3f){ 1.0f, 1.0f, 1.0f };

    Platform_SetMtx(pos, rot, scale);

    if (loadedScene == NULL)
    {
        return;
    }
    // the scene's segments and colors go along with its draws (scene.h)
    Gfx_ClearSegments();
    for (int i = 0; i < GFX_SEGMENT_COUNT; i++)
    {
        if (sSceneSegments[i])
        {
            Gfx_SetSegment((u8)(GFX_SEGMENT_FIRST + i), sSceneSegments[i]);
        }
    }
    Object_SetTevStageColors(sSceneColors, sSceneColorMask);

    nMap* map = loadedScene->map;
    if (map)
    {
        for (u32 room = 0; room < map->roomCount; room++)
        {
            Nmb* nmb = map->roomNmb[room];

            if (!nmb)
            {
                continue;
            }
            for (int m = 0; m < nmb->meshCount; m++)
            {
                nMesh* mesh = nmb->mesh[m];
                if (!mesh)
                {
                    continue;
                }
                Mesh_Draw(mesh);
            }
        }
    }

    // the actors start from nothing
    Gfx_ClearSegments();
    Object_ClearTevStageColors();
}

const char* gNMapLoadError = "";

nMap* LoadNMap(const char* filepath)
{
    gNMapLoadError = "";
    FILE* file = fopen(filepath, "rb");
    Debug_Log("loading nmap!");

    if (!file)
    {
        gNMapLoadError = "the file could not be opened";
        Debug_Log("LoadNMap: Could not open file");
        Debug_Log("%s", filepath);
        return NULL;
    }

    nMap* map = ENGINE_ALLOC(sizeof(nMap));

    if (!map)
    {
        fclose(file);
        return NULL;
    }

    memset(map, 0, sizeof(nMap));

    char sig[4];

    if (!ReadExact(file, sig, 1, 4) ||
        memcmp(sig, "NMAP", 4) != 0)
    {
        gNMapLoadError = "it is not an .nmap file (no NMAP at its start)";
        Debug_Log("LoadNMap: Invalid NMAP signature");
        goto fail;
    }

    map->header.roomCount = ReadU32(file);
    map->header.triangleCount = ReadU32(file);
    map->header.surfaceCount = ReadU32(file);
    map->header.collisionOffset = ReadU32(file);
    map->header.surfaceOffset = ReadU32(file);
    map->header.meshTableOffset = ReadU32(file);

    map->roomCount = map->header.roomCount;

    // Collision triangles
    if (map->header.triangleCount > 0)
    {
        if (fseek(file, map->header.collisionOffset, SEEK_SET) != 0)
            goto fail;

        map->triangles = ENGINE_ALLOC(
            map->header.triangleCount * sizeof(CollisionTriangle));

        if (!map->triangles)
            goto fail;

        for (int i = 0; i < map->header.triangleCount; i++)
        {
            CollisionTriangle* tri = &map->triangles[i];

            tri->mat_idx = ReadU16(file);

            for (int j = 0; j < 3; j++)
                tri->p0[j] = ReadS32(file);

            for (int j = 0; j < 3; j++)
                tri->p1[j] = ReadS32(file);

            for (int j = 0; j < 3; j++)
                tri->p2[j] = ReadS32(file);

            for (int j = 0; j < 3; j++)
                tri->normal[j] = ReadS32(file);
        }
    }

    // Collision surfaces
    if (map->header.surfaceCount > 0)
    {
        if (fseek(file, map->header.surfaceOffset, SEEK_SET) != 0)
        {
            goto fail;
        }

        map->surfaces = ENGINE_ALLOC(
            map->header.surfaceCount * sizeof(CollisionSurface));

        if (!map->surfaces)
        {
            goto fail;
        }

        if (fread(
                map->surfaces,
                sizeof(CollisionSurface),
                map->header.surfaceCount,
                file) != map->header.surfaceCount)
        {
            goto fail;
        }
    }

    // NMB room table
    if (fseek(file, map->header.meshTableOffset, SEEK_SET) != 0)
    {
        goto fail;
    }

    u16 roomNmbCount = ReadU16(file);

    Debug_Log("NMAP room count: %u", map->roomCount);
    Debug_Log("NMAP NMB count: %u", roomNmbCount);

    if (roomNmbCount != map->roomCount)
    {
        gNMapLoadError = "its room list does not match its header (export it again)";
        Debug_Log("LoadNMap: Room count mismatch");
        goto fail;
    }

    if (roomNmbCount > 0)
    {
        map->roomNmb = ENGINE_ALLOC(
            roomNmbCount * sizeof(Nmb*));

        if (!map->roomNmb)
        {
            goto fail;
        }

        memset(map->roomNmb, 0, roomNmbCount * sizeof(Nmb*));
    }

    for (u32 i = 0; i < roomNmbCount; i++)
    {
        map->roomNmb[i] = loadfile(file);

        if (!map->roomNmb[i])
        {
            gNMapLoadError = "a room has no mesh in it: in Blender, put the room's meshes under its Room empty and export again";
            Debug_Log("LoadNMap: Failed to load room NMB");
            goto fail;
        }

        Nmb_UploadToGPU(map->roomNmb[i]);

        Debug_Log("Room NMB loaded");
    }

    fclose(file);

    // Material overrides from the editor (room.nmap -> room.nmat), if the file exists.
    if (roomNmbCount > 0)
    {
        char nmatPath[512];
        NMat_PathFor(filepath, nmatPath, sizeof(nmatPath));
        NMat_ApplyFile(nmatPath, map->roomNmb, roomNmbCount);
    }

    return map;

fail:
    if (gNMapLoadError[0] == '\0')
        gNMapLoadError = "the file is cut short or broken (export it again)";
    fclose(file);

    // Free any resources already allocated before returning NULL.
    if (map->roomNmb)
    {
        Nmb_FreeSet(map->roomNmb, map->roomCount); // (the ones not read are NULL)
        ENGINE_FREE(map->roomNmb);
    }

    if (map->triangles)
    {
        ENGINE_FREE(map->triangles);
    }

    if (map->surfaces)
    {
        ENGINE_FREE(map->surfaces);
    }

    ENGINE_FREE(map);

    return NULL;
}

void FreeNMap(nMap* map)
{
    if (!map)
    {
        return;
    }

    // 1. The rooms: GPU data, textures (they share them) and memory.
    //    The editor keeps them: its panels may still point into the old map.
    if (map->roomNmb)
    {
#ifndef __EDITOR__
        Nmb_FreeSet(map->roomNmb, map->roomCount);
#endif
        ENGINE_FREE(map->roomNmb);
    }

    // the collision triangles, if any
    if (map->triangles)
    {
        ENGINE_FREE(map->triangles);
    }

    // the surfaces, if any
    if (map->surfaces)
    {
        ENGINE_FREE(map->surfaces);
    }

    // 4. Til slutt: Frigi selve nMap-strukturen
    ENGINE_FREE(map);
}

void Scene_Init(PlayState* play)
{
    play->lights.ambientColor.x = loadedScene->header[play->scene.curHeader].env->amb[0] / 255.0f;
    play->lights.ambientColor.y = loadedScene->header[play->scene.curHeader].env->amb[1] / 255.0f;
    play->lights.ambientColor.z = loadedScene->header[play->scene.curHeader].env->amb[2] / 255.0f;

    play->lights.keyColor.x = loadedScene->header[play->scene.curHeader].env->key[0] / 255.0f;
    play->lights.keyColor.y = loadedScene->header[play->scene.curHeader].env->key[1] / 255.0f;
    play->lights.keyColor.z = loadedScene->header[play->scene.curHeader].env->key[2] / 255.0f;

    play->lights.fillColor.x = loadedScene->header[play->scene.curHeader].env->fill[0] / 255.0f;
    play->lights.fillColor.y = loadedScene->header[play->scene.curHeader].env->fill[1] / 255.0f;
    play->lights.fillColor.z = loadedScene->header[play->scene.curHeader].env->fill[2] / 255.0f;

    Debug_Log("%f", play->lights.ambientColor.x);
    Debug_Log("%f", play->lights.ambientColor.y);
    Debug_Log("%f", play->lights.ambientColor.z);
}