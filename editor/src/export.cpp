#include "editor_rooms.hpp"
#include <algorithm>
#include "editor_inspector.hpp"
#include "editor_light.hpp"
#include "editor_scene.hpp"
#include <stdio.h>
#include <nfd.h>

#include <string.h>
#include "raylib.h"
#include "raymath.h"

#define this _this
extern "C"
{
#include "nmat.h"
}
#undef this

static bool WriteSceneExportBinary(Inspector* inspector, const char* exportPath)
{
    if (!inspector || !exportPath || exportPath[0] == '\0')
    {
        return false;
    }

    TraceLog(LOG_INFO, "Exporting the scene to: %s", exportPath);

    // the folder the .nscene goes to
    char targetDir[1024];
    GetDirectoryFromPath(exportPath, targetDir, sizeof(targetDir));

    // the .nmap's file name from inspector->mapPath
    const char* originalMapFilename = GetFilenameFromPath(inspector->mapPath);

    // where the .nmap goes
    char targetMapPath[1024];
    snprintf(targetMapPath, sizeof(targetMapPath), "%s%s", targetDir, originalMapFilename);

    // copy only if source and target are different files
    if (strcmp(inspector->mapPath, targetMapPath) != 0)
    {
        FILE* src = fopen(inspector->mapPath, "rb");
        if (src == NULL)
        {
            TraceLog(LOG_ERROR, "Could not open the source .nmap: %s", inspector->mapPath);
            return false;
        }

        FILE* dest = fopen(targetMapPath, "wb");
        if (dest == NULL)
        {
            TraceLog(LOG_ERROR, "Could not create the .nmap at: %s", targetMapPath);
            fclose(src);
            return false;
        }

        char buffer[4096];
        size_t bytes;
        while ((bytes = fread(buffer, 1, sizeof(buffer), src)) > 0)
        {
            fwrite(buffer, 1, bytes, dest);
        }

        fclose(src);
        fclose(dest);
        TraceLog(LOG_INFO, "Copied the .nmap to: %s", originalMapFilename);
    }
    else
    {
        TraceLog(LOG_INFO, "The .nmap is in the folder already: not copied");
    }

    // 4b. Copy the material file (room.nmat) along with the map, if it exists.
    {
        char srcNmat[1024];
        char dstNmat[1024];
        NMat_PathFor(inspector->mapPath, srcNmat, sizeof(srcNmat));
        NMat_PathFor(targetMapPath, dstNmat, sizeof(dstNmat));

        FILE* src = (strcmp(srcNmat, dstNmat) != 0) ? fopen(srcNmat, "rb") : NULL;
        if (src != NULL)
        {
            FILE* dest = fopen(dstNmat, "wb");
            if (dest != NULL)
            {
                char buffer[4096];
                size_t bytes;
                while ((bytes = fread(buffer, 1, sizeof(buffer), src)) > 0)
                {
                    fwrite(buffer, 1, bytes, dest);
                }
                fclose(dest);
                TraceLog(LOG_INFO, "Copied materials: %s", dstNmat);
            }
            else
            {
                TraceLog(LOG_ERROR, "Could not create .nmat at: %s", dstNmat);
            }
            fclose(src);
        }
    }

    // write the .nscene
    FILE* file = fopen(exportPath, "wb");
    if (file == NULL)
    {
        TraceLog(LOG_ERROR, "Could not open the .nscene for writing: %s", exportPath);
        return false;
    }

    const unsigned char magic[4] = { 'n', 's', 'c', 'n' };
    fwrite(magic, 1, sizeof(magic), file);

    u16 version = 10; // 10: rooms at the end; 9: color grading in each env; 8: each header's music at the end; 2: sky, horizon and fog in each env; 3: exits at the end; 4: bloom in each env; 5: start cutscenes at the end; 6: light directions in each env; 7: cue points at the end

    fwrite(&version, sizeof(u16), 1, file);

    fwrite(&inspector->headerCount, sizeof(u16), 1, file);

    for (int h = 0; h < inspector->headerCount; h++)
    {
        u16 actorCount = 0;
        u16 cameraCount = 0;
        u16 lightCount = 0;

        char sceneHeaderMagic[5];
        snprintf(sceneHeaderMagic, sizeof(sceneHeaderMagic), "hdr%d", h);
        fwrite(sceneHeaderMagic, 1, 4, file);

        for (int a = 0; a < inspector->actorInfo.count; a++)
        {
            EngineActorSpawn* actor =
                &inspector->actorInfo.actorSpawn[a];

            if (actor->visibleInAllHeaders || actor->visibleInHeader[h])
            {
                actorCount++;
            }
        }

        for (int a = 0; a < inspector->lightInfo.count; a++)
        {
            EngineLight* light = &inspector->lightInfo.lights[a];
            if (light->visibleInAllHeaders || light->visibleInHeader[h])
            {
                lightCount++;
            }
        }

        fwrite(&actorCount, sizeof(u16), 1, file);

        for (int a = 0; a < inspector->actorInfo.count; a++)
        {
            EngineActorSpawn* actor =
                &inspector->actorInfo.actorSpawn[a];

            if (actor->visibleInAllHeaders ||
                actor->visibleInHeader[h])
            {
                u16 actorIndex = (u16)a;
                fwrite(&actorIndex, sizeof(u16), 1, file);
                fwrite(&actor->actorId, sizeof(u16), 1, file);
                fwrite(&actor->pos, sizeof(Vector3), 1, file);
                // The editor shows Y turned the other way (main.cpp, actor_preview.cpp,
                // like the cameras below): the game gets what the editor shows.
                // (s32) first: 180 degrees is 32768, one past s16, and wraps to -32768.
                Vec3s rot = {
                    (s16)(s32)(actor->rot.x * (32768.0f / 180.0f)),
                    (s16)(s32)(actor->rot.y * -(32768.0f / 180.0f)),
                    (s16)(s32)(actor->rot.z * (32768.0f / 180.0f))
                };
                fwrite(&rot, sizeof(Vec3s), 1, file);
                fwrite(&actor->scale, sizeof(Vector3), 1, file);
                fwrite(&actor->param[0], sizeof(u32), 1, file);
                fwrite(&actor->param[1], sizeof(u32), 1, file);
            }
        }

        fwrite(&lightCount, sizeof(u16), 1, file);

        for (int i = 0; i < 16; i++)
        {
            Environment* env = &inspector->header[h].environment[i];

            for (int c = 0; c < 3; c++)
            {
                u8 val = (u8)(env->lightInfo.ambient[c] * 255);
                Debug_Log("amb %d", val);
                fwrite(&val, sizeof(u8), 1, file);
            }
            for (int c = 0; c < 3; c++)
            {
                u8 val = (u8)(env->lightInfo.key.color[c] * 255);
                Debug_Log("key %d", val);
                fwrite(&val, sizeof(u8), 1, file);
            }
            for (int c = 0; c < 3; c++)
            {
                u8 val = (u8)(env->lightInfo.fill.color[c] * 255);
                Debug_Log("fill %d", val);
                fwrite(&val, sizeof(u8), 1, file);
            }

            // version 2: the sky dome's colors and the fog (HeaderEnv, scene.h)
            const float* rgb[3] = { env->sky, env->horizon, env->fog.color };
            for (int k = 0; k < 3; k++)
            {
                for (int c = 0; c < 3; c++)
                {
                    float f = rgb[k][c] < 0.0f ? 0.0f : (rgb[k][c] > 1.0f ? 1.0f : rgb[k][c]);
                    u8 val = (u8)(f * 255.0f + 0.5f);
                    fwrite(&val, sizeof(u8), 1, file);
                }
            }
            u8 fogOn = env->fogOn ? 1 : 0;
            fwrite(&fogOn, sizeof(u8), 1, file);
            fwrite(&env->fog.start, sizeof(float), 1, file);
            fwrite(&env->fog.end, sizeof(float), 1, file);

            // version 4: bloom (HeaderEnv: on, threshold 0..255, intensity 0..200)
            auto toU8 = [](float v, float scale, float max) {
                float f = v * scale;
                f = f < 0.0f ? 0.0f : (f > max ? max : f);
                return (u8)(f + 0.5f);
            };
            u8 bloom[3] = { (u8)(env->bloomOn ? 1 : 0), toU8(env->bloomThreshold, 255.0f, 255.0f),
                            toU8(env->bloomIntensity, 100.0f, 200.0f) };
            fwrite(bloom, sizeof(u8), 3, file);

            // version 6: the two lights' directions (degrees) and strengths
            s16 dirs[4] = { (s16)lroundf(env->lightInfo.key.dir.x), (s16)lroundf(env->lightInfo.key.dir.y),
                            (s16)lroundf(env->lightInfo.fill.dir.x), (s16)lroundf(env->lightInfo.fill.dir.y) };
            fwrite(dirs, sizeof(s16), 4, file);
            fwrite(&env->lightInfo.key.strength, sizeof(float), 1, file);
            fwrite(&env->lightInfo.fill.strength, sizeof(float), 1, file);

            // version 9: color grading (HeaderEnv: on, tint 0..255, contrast, saturation, brightness 0..200)
            u8 grade[7] = { (u8)(env->gradeOn ? 1 : 0), toU8(env->gradeTint[0], 255.0f, 255.0f),
                            toU8(env->gradeTint[1], 255.0f, 255.0f), toU8(env->gradeTint[2], 255.0f, 255.0f),
                            toU8(env->gradeContrast, 100.0f, 200.0f), toU8(env->gradeSaturation, 100.0f, 200.0f),
                            toU8(env->gradeBrightness, 100.0f, 200.0f) };
            fwrite(grade, sizeof(u8), 7, file);
        }

        for (int i = 0; i < inspector->camCtx.camCount; i++)
        {
            cameraCount++;
        }

        fwrite(&cameraCount, sizeof(u16), 1, file);
        for (int i = 0; i < inspector->camCtx.camCount; i++)
        {
            Cam* cam = &inspector->camCtx.camera[i];
            u16 camIndex = (u16)i;
            fwrite(&camIndex, sizeof(u16), 1, file);
            fwrite(&cam->pos, sizeof(Vector3), 1, file);

            Vector3 forward = Vector3RotateByQuaternion(
                { 0.0f, 0.0f, 1.0f },
                QuaternionFromEuler(
                    DEG2RAD * cam->rot.x,
                    DEG2RAD * -cam->rot.y,
                    DEG2RAD * cam->rot.z));

            Vector3 at = Vector3Add(cam->pos, forward);
            fwrite(&at, sizeof(Vector3), 1, file);
            fwrite(&cam->mode, sizeof(u8), 1, file);
        }
    }

    u8 cutsceneCount = (u8)inspector->cutsceneCount;
    fwrite(&cutsceneCount, sizeof(u8), 1, file);

    for (u16 i = 0; i < cutsceneCount; i++)
    {
        CutsceneData* cutscene = &inspector->cutscenes[i];
        fwrite(&i, sizeof(u16), 1, file);
        fwrite(&cutscene->frameDuration, sizeof(s16), 1, file);
        fwrite(&cutscene->camPointsCount, sizeof(u16), 1, file);
        for (int p = 0; p < cutscene->camPointsCount; p++)
        {
            CutsceneCamPoint* cp = &cutscene->camPoints[p];
            fwrite(&cp->frame, sizeof(s16), 1, file);
            fwrite(&cp->eye, sizeof(Vec3f), 1, file);
            fwrite(&cp->at, sizeof(Vec3f), 1, file);
            fwrite(&cp->mode, sizeof(u8), 1, file);
            fwrite(&cp->fov, sizeof(f32), 1, file);
        }

        fwrite(&cutscene->cmdCount, sizeof(s16), 1, file);
        for (int c = 0; c < cutscene->cmdCount; c++)
        {
            CutsceneCommands* cmd = &cutscene->csCmd[c];

            fwrite(&cmd->id, sizeof(s16), 1, file);
            fwrite(&cmd->frameStart, sizeof(u16), 1, file);
            fwrite(&cmd->frameEnd, sizeof(u16), 1, file);
            fwrite(&cmd->commands[0], sizeof(s16), 1, file);
            fwrite(&cmd->commands[1], sizeof(s16), 1, file);
            fwrite(&cmd->commands[2], sizeof(s16), 1, file);
        }
    }

    // version 3: the exits, then each collision surface's exit (SceneExit, scene.h)
    Inspector_EnsureSurfaceData(inspector);
    u8 exitCount = (u8)inspector->exitCount;
    fwrite(&exitCount, sizeof(u8), 1, file);
    for (int i = 0; i < exitCount; i++)
    {
        const EditorExit* ex = &inspector->exits[i];
        s16 scene = (s16)ex->scene;
        u8 header = (u8)ex->header, spawn = (u8)ex->spawn, fade = (u8)ex->fade;
        fwrite(&scene, sizeof(s16), 1, file);
        fwrite(&header, sizeof(u8), 1, file);
        fwrite(&spawn, sizeof(u8), 1, file);
        fwrite(&fade, sizeof(u8), 1, file);
    }
    u16 surfaceCount = (u16)inspector->surfaceDataCount;
    fwrite(&surfaceCount, sizeof(u16), 1, file);
    for (int s = 0; s < surfaceCount; s++)
    {
        u8 exit = inspector->surfaceData[s].exit;
        fwrite(&exit, sizeof(u8), 1, file);
    }

    // version 5: each cutscene's flags, then each header's start cutscenes (StartCutscene, scene.h)
    for (int c = 0; c < (u8)inspector->cutsceneCount; c++)
    {
        fwrite(&inspector->cutscenes[c].flags, sizeof(u8), 1, file);
    }
    for (int h = 0; h < inspector->headerCount; h++)
    {
        const EditorSceneHeader* hd = &inspector->header[h];
        u8 count = 0;
        for (int i = 0; i < hd->startCsCount; i++)
            if (hd->startCs[i].cutscene >= 0 && hd->startCs[i].cutscene < inspector->cutsceneCount)
                count++;
        fwrite(&count, sizeof(u8), 1, file);
        for (int i = 0; i < hd->startCsCount; i++)
        {
            const EditorStartCs* sc = &hd->startCs[i];
            if (sc->cutscene < 0 || sc->cutscene >= inspector->cutsceneCount)
                continue; // a removed cutscene
            u8 spawn = sc->spawn < 0 ? 0xFF : (u8)sc->spawn;
            u8 cs = (u8)sc->cutscene;
            u16 flag = sc->onceFlag < 0 ? 0xFFFF : (u16)sc->onceFlag;
            fwrite(&spawn, sizeof(u8), 1, file);
            fwrite(&cs, sizeof(u8), 1, file);
            fwrite(&flag, sizeof(u16), 1, file);
        }
    }

    // version 7: each cutscene's cue points (CutsceneCuePoint, cutscene.h)
    for (int c = 0; c < (u8)inspector->cutsceneCount; c++)
    {
        CutsceneData* cutscene = &inspector->cutscenes[c];
        Cutscene_SortCuePoints(cutscene);
        u16 count = cutscene->cuePoints ? cutscene->cuePointsCount : 0;
        fwrite(&count, sizeof(u16), 1, file);
        for (int i = 0; i < count; i++)
        {
            const CutsceneCuePoint* p = &cutscene->cuePoints[i];
            fwrite(&p->frame, sizeof(s16), 1, file);
            fwrite(&p->channel, sizeof(u8), 1, file);
            fwrite(&p->mode, sizeof(u8), 1, file);
            fwrite(&p->value, sizeof(u16), 1, file);
            fwrite(&p->pos, sizeof(Vec3f), 1, file);
            fwrite(&p->rot, sizeof(Vec3s), 1, file);
        }
    }

    // version 8: each header's music (MusicMode, then the song's name)
    for (int h = 0; h < inspector->headerCount; h++)
    {
        const EditorSceneHeader* hd = &inspector->header[h];
        u8 mode = (u8)hd->musicMode;
        u8 len = (u8)strnlen(hd->music, sizeof(hd->music) - 1);
        fwrite(&mode, sizeof(u8), 1, file);
        fwrite(&len, sizeof(u8), 1, file);
        fwrite(hd->music, 1, len, file);
    }

    /* version 10: rooms (scene.h): for each header, each of its actors' room
     * (s8, in the order above; -1 = all rooms), then its rooms' object lists
     * (u8 rooms; each: u8 count, its s16 object ids) */
    int roomCount = inspector->currentMap ? (int)inspector->currentMap->roomCount : 0;
    if (roomCount > ROOM_MAX)
        roomCount = ROOM_MAX;
    for (int h = 0; h < inspector->headerCount; h++)
    {
        for (int a = 0; a < inspector->actorInfo.count; a++)
        {
            EngineActorSpawn* actor = &inspector->actorInfo.actorSpawn[a];
            if (actor->visibleInAllHeaders || actor->visibleInHeader[h])
            {
                s8 room = (s8)Rooms_ActorRoom(inspector, a);
                fwrite(&room, 1, 1, file);
            }
        }
        u8 rooms = (u8)roomCount;
        fwrite(&rooms, 1, 1, file);
        for (int r = 0; r < roomCount; r++)
        {
            std::vector<s16> objects = Rooms_Objects(inspector, h, r);
            u8 count = (u8)std::min<size_t>(objects.size(), 255);
            fwrite(&count, 1, 1, file);
            fwrite(objects.data(), sizeof(s16), count, file);
        }
    }

    fclose(file);
    TraceLog(LOG_INFO, "Scene exported med referanse til %s!", originalMapFilename);
    return true;
}

void Inspector_ExportScene(Inspector* inspector)
{
    if (!inspector)
    {
        return;
    }

    if (!inspector->isSceneSelected || inspector->mapPath[0] == '\0')
    {
        TraceLog(LOG_WARNING, "No scene selected to export");
        return;
    }

    // exported before: to the same path
    if (inspector->exportPath[0] != '\0')
    {
        snprintf(inspector->exportPath, sizeof(inspector->exportPath), "%s", inspector->exportPath);
        WriteSceneExportBinary(inspector, inspector->exportPath);
        return;
    }

    nfdchar_t* path = NULL;

    nfdfilteritem_t filter = {
        "Nengine Scene",
        "nscene"
    };

    nfdresult_t result = NFD_SaveDialog(
        &path,
        &filter,
        1,
        NULL,
        "scene.nscene");

    if (result == NFD_OKAY)
    {
        snprintf(inspector->exportPath, sizeof(inspector->exportPath), "%s", path);
        WriteSceneExportBinary(inspector, inspector->exportPath);
        NFD_FreePath(path);
    }
    else if (result == NFD_CANCEL)
    {
        TraceLog(LOG_INFO, "Export cancelled");
    }
    else if (result == NFD_ERROR)
    {
        TraceLog(LOG_ERROR, "NFD error: %s", NFD_GetError());
    }
}