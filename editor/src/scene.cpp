#include "editor_rooms.hpp"
#include "editor_music.hpp"
#include "editor_material.hpp"
#include "editor_collision_view.hpp"
#include "editor_templates.hpp"
#include "editor_camera_code.hpp"
#include "scene_info.hpp"
#include "editor_Scene.hpp"
#include "editor_inspector.hpp"
#include "imgui.h"
#include <cstdio>
#include "editor_cam.hpp"
#include "raymath.h"
#include "editor_cutscenes.hpp"
#include <cstring>
#include <string>
#include <vector>
extern "C"
{
#include "sky.h"
#include "fog.h"
#include "postfx.h"
}

static void SyncEnvFields(Environment* env, Inspector* inspector)
{
    if (!env || !inspector)
    {
        return;
    }

    // keep env->ambient / key / fill in step with env->lightInfo
    env->ambient[0] = env->lightInfo.ambient[0];
    env->ambient[1] = env->lightInfo.ambient[1];
    env->ambient[2] = env->lightInfo.ambient[2];

    env->key[0] = env->lightInfo.key.color[0];
    env->key[1] = env->lightInfo.key.color[1];
    env->key[2] = env->lightInfo.key.color[2];

    env->fill[0] = env->lightInfo.fill.color[0];
    env->fill[1] = env->lightInfo.fill.color[1];
    env->fill[2] = env->lightInfo.fill.color[2];

    // the active env into inspector->lightInfo
    inspector->lightInfo = env->lightInfo;
}

void Scene_Envirement(Environment* env, Inspector* inspector)
{
    if (!env || !inspector)
    {
        return;
    }

    ImGui::SeparatorText("Light");
    ImGui::ColorEdit3("Ambient", env->lightInfo.ambient);
    ImGui::TextDisabled("Key: the main light. Fill: a softer one for the dark side.");
    ImGui::ColorEdit3("Key Color", env->lightInfo.key.color);
    ImGui::DragFloat("Key Strength", &env->lightInfo.key.strength, 0.01f, 0.0f, 8.0f, "%.2f");
    ImGui::DragFloat2("Key Pitch / Yaw", &env->lightInfo.key.dir.x, 0.5f, -360.0f, 360.0f, "%.0f deg");
    ImGui::SetItemTooltip("Where it shines from: pitch up/down, yaw around (degrees)");
    ImGui::ColorEdit3("Fill Color", env->lightInfo.fill.color);
    ImGui::DragFloat("Fill Strength", &env->lightInfo.fill.strength, 0.01f, 0.0f, 8.0f, "%.2f");
    ImGui::DragFloat2("Fill Pitch / Yaw", &env->lightInfo.fill.dir.x, 0.5f, -360.0f, 360.0f, "%.0f deg");

    ImGui::SeparatorText("Sky");
    ImGui::ColorEdit3("Sky", env->sky);
    ImGui::ColorEdit3("Horizon", env->horizon);
    ImGui::TextDisabled("drawn behind everything, where nothing else is");

    ImGui::SeparatorText("Fog");
    ImGui::Checkbox("Fog", &env->fogOn);
    ImGui::BeginDisabled(!env->fogOn);
    ImGui::ColorEdit3("Fog Color", env->fog.color);
    ImGui::SameLine();
    if (ImGui::SmallButton("= Horizon"))
    {
        memcpy(env->fog.color, env->horizon, sizeof(env->fog.color));
    }
    ImGui::DragFloat("Fog Start", &env->fog.start, 10.0f, 0.0f, 100000.0f, "%.0f");
    ImGui::DragFloat("Fog End", &env->fog.end, 10.0f, 0.0f, 100000.0f, "%.0f");
    if (env->fog.end < env->fog.start + 1.0f)
    {
        env->fog.end = env->fog.start + 1.0f;
    }
    ImGui::TextDisabled("units from the camera; the camera sees to 10000");
    ImGui::EndDisabled();

    ImGui::SeparatorText("Bloom");
    ImGui::Checkbox("Bloom", &env->bloomOn);
    ImGui::BeginDisabled(!env->bloomOn);
    ImGui::DragFloat("Bloom Threshold", &env->bloomThreshold, 0.005f, 0.0f, 1.0f, "%.2f");
    ImGui::SetItemTooltip("How bright a pixel must be to glow: 0 = everything, 1 = nothing");
    ImGui::DragFloat("Bloom Intensity", &env->bloomIntensity, 0.01f, 0.0f, 2.0f, "%.2f");
    ImGui::TextDisabled("costs some speed on Wii and 3DS: leave it off where it is not needed");
    ImGui::EndDisabled();

    ImGui::SeparatorText("Color Grading");
    if (ImGui::Checkbox("Color Grading", &env->gradeOn) && env->gradeOn && env->gradeContrast == 0.0f &&
        env->gradeSaturation == 0.0f && env->gradeBrightness == 0.0f)
    {
        // an env from before color grading: start from the neutral look, not black
        env->gradeTint[0] = env->gradeTint[1] = env->gradeTint[2] = 1.0f;
        env->gradeContrast = env->gradeSaturation = env->gradeBrightness = 1.0f;
    }
    ImGui::BeginDisabled(!env->gradeOn);
    ImGui::ColorEdit3("Tint", env->gradeTint);
    ImGui::SetItemTooltip("Multiplies every color: white = as it is");
    ImGui::DragFloat("Contrast", &env->gradeContrast, 0.005f, 0.0f, 2.0f, "%.2f");
    ImGui::SetItemTooltip("1 = as it is, below 1 flatter, above 1 harder");
    ImGui::DragFloat("Saturation", &env->gradeSaturation, 0.005f, 0.0f, 2.0f, "%.2f");
    ImGui::SetItemTooltip("1 = as it is, 0 = gray, 2 = twice the color");
    ImGui::DragFloat("Brightness", &env->gradeBrightness, 0.005f, 0.0f, 2.0f, "%.2f");
    if (ImGui::SmallButton("Reset grade"))
    {
        env->gradeTint[0] = env->gradeTint[1] = env->gradeTint[2] = 1.0f;
        env->gradeContrast = env->gradeSaturation = env->gradeBrightness = 1.0f;
    }
    ImGui::TextDisabled("no extra pass: drawn when the picture goes to the screen");
    ImGui::EndDisabled();

    ViewportSettings* vs = inspector->viewSettings;
    if (vs)
    {
        ImGui::SeparatorText("Editor view");
        ImGui::Checkbox("Show sky", &vs->showSky);
        ImGui::SameLine();
        ImGui::Checkbox("Show fog", &vs->showFog);
        ImGui::SameLine();
        ImGui::Checkbox("Show bloom", &vs->showBloom);
        ImGui::SameLine();
        ImGui::Checkbox("Show grade", &vs->showGrade);
    }
}

void Scene_QueueEnvPreview(Inspector* inspector, Vector3 eye, Vector3 target, float nearPlane, float farPlane, bool sky, bool fog)
{
    EditorSceneHeader* header = &inspector->header[inspector->curHeader];
    int e = header->curEnv;
    if (e < 0 || e >= 16)
    {
        e = 0;
    }
    const Environment* env = &header->environment[e];

    auto toColor = [](const float c[3]) {
        return (nColor){ (u8)(Clamp(c[0], 0.0f, 1.0f) * 255.0f), (u8)(Clamp(c[1], 0.0f, 1.0f) * 255.0f),
                         (u8)(Clamp(c[2], 0.0f, 1.0f) * 255.0f), 255 };
    };

    Vec3f eyeV = { eye.x, eye.y, eye.z };
    Vec3f atV = { target.x, target.y, target.z };
    if (sky)
    {
        Sky_Queue(eyeV, farPlane * 0.9f, toColor(env->sky), toColor(env->horizon));
    }
    Fog_Set(fog && env->fogOn, toColor(env->fog.color), env->fog.start, env->fog.end);
    Fog_SetCamera(eyeV, atV, nearPlane, farPlane);

    ViewportSettings* vs = inspector->viewSettings;
    bool bloom = vs && vs->showBloom && env->bloomOn;
    PostFx_EnvBloom(bloom, env->bloomThreshold, env->bloomIntensity);
    auto u8c = [](float v) { return (u8)(Clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    nColor tint = { u8c(env->gradeTint[0]), u8c(env->gradeTint[1]), u8c(env->gradeTint[2]), 255 };
    PostFx_EnvColorGrade(vs && vs->showGrade && env->gradeOn, tint, env->gradeContrast, env->gradeSaturation,
                         env->gradeBrightness);
}

void Scene_EndEnvPreview(void)
{
    Fog_Set(0, (nColor){ 0, 0, 0, 255 }, 0.0f, 1.0f);
}

static void Scene_DrawStartCutscenes(Inspector* inspector, int h);

void Scene_DrawHeaderUI(Inspector* inspector)
{
    if (inspector->curHeader > 14)
    {
        inspector->curHeader = 14;
        return;
    }
    // clamp curHeader before it is used
    if (inspector->curHeader < 0)
    {
        inspector->curHeader = 0;
    }
    else if (inspector->curHeader >= 16)
    {
        inspector->curHeader = 15;
    }
    int curHeaderIdx = inspector->curHeader;

    // clamp curEnv before it is used
    if (inspector->header[curHeaderIdx].curEnv < 0)
    {
        inspector->header[curHeaderIdx].curEnv = 0;
    }
    else if (inspector->header[curHeaderIdx].curEnv >= 16)
    {
        inspector->header[curHeaderIdx].curEnv = 15;
    }
    int curEnvIdx = inspector->header[curHeaderIdx].curEnv;

    if (inspector->headerCount < 1)
    {
        inspector->headerCount = 1;
    }
    else if (inspector->headerCount > 15)
    {
        inspector->headerCount = 15;
    }

    if (inspector->curHeader > inspector->headerCount - 1)
    {
        inspector->curHeader = inspector->headerCount - 1;
    }

    ImGui::InputText("Header name", inspector->headerNames[curHeaderIdx], sizeof(inspector->headerNames[curHeaderIdx]));
    ImGui::InputInt("Current Header", &inspector->curHeader);
    ImGui::InputInt("Number of Header Used", &inspector->headerCount);
    ImGui::InputText("Env name", inspector->header[curHeaderIdx].envNames[curEnvIdx], sizeof(inspector->header[curHeaderIdx].envNames[curEnvIdx]));
    ImGui::InputInt("Current Env", &inspector->header[curHeaderIdx].curEnv);
    Scene_Envirement(&inspector->header[curHeaderIdx].environment[curEnvIdx], inspector);

    if (ImGui::Button("Copy Env Settings"))
    {
        inspector->sceneHeaderCopy = &inspector->header[curHeaderIdx];
    }
    if (ImGui::Button("Paste Env Settings") && inspector->sceneHeaderCopy)
    {
        // the envs only: the header's start cutscenes stay
        EditorSceneHeader* hd = &inspector->header[curHeaderIdx];
        EditorSceneHeader keep = *hd;
        *hd = *inspector->sceneHeaderCopy;
        memcpy(hd->startCs, keep.startCs, sizeof(hd->startCs));
        hd->startCsCount = keep.startCsCount;
        hd->musicMode = keep.musicMode;
        memcpy(hd->music, keep.music, sizeof(hd->music));
    }

    MusicEditor_HeaderUI(&inspector->header[curHeaderIdx]);
    Scene_DrawStartCutscenes(inspector, curHeaderIdx);
}

/* The header's start cutscenes: which cutscene plays when the player comes in by a spawn. */
static void Scene_DrawStartCutscenes(Inspector* inspector, int h)
{
    EditorSceneHeader* hd = &inspector->header[h];
    ImGui::SeparatorText("Start cutscenes");
    ImGui::TextDisabled("Coming into this header by a spawn plays a cutscene.");
    ImGui::TextDisabled("The first row that fits plays. Once flag: only the first time.");

    int remove = -1;
    for (int i = 0; i < hd->startCsCount; i++)
    {
        EditorStartCs* sc = &hd->startCs[i];
        ImGui::PushID(i);

        // spawn: Any, or a number
        bool any = sc->spawn < 0;
        if (ImGui::Checkbox("Any spawn", &any))
            sc->spawn = any ? -1 : 0;
        if (!any)
        {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(70);
            if (ImGui::InputInt("Spawn", &sc->spawn))
                sc->spawn = sc->spawn < 0 ? 0 : (sc->spawn > 254 ? 254 : sc->spawn);
        }

        const char* preview = (sc->cutscene >= 0 && sc->cutscene < inspector->cutsceneCount)
                                  ? inspector->cutscenes[sc->cutscene].name
                                  : "(none)";
        char previewBuf[80];
        if (preview[0] == '\0')
        {
            snprintf(previewBuf, sizeof(previewBuf), "Cutscene %d", sc->cutscene);
            preview = previewBuf;
        }
        if (ImGui::BeginCombo("Cutscene", preview))
        {
            for (int c = 0; c < inspector->cutsceneCount; c++)
            {
                char label[96];
                snprintf(label, sizeof(label), "%d: %s", c, inspector->cutscenes[c].name);
                if (ImGui::Selectable(label, sc->cutscene == c))
                    sc->cutscene = c;
            }
            ImGui::EndCombo();
        }

        bool once = sc->onceFlag >= 0;
        if (ImGui::Checkbox("Once", &once))
            sc->onceFlag = once ? 0 : -1;
        ImGui::SetItemTooltip("Plays only while this event flag is not set; it is set when the cutscene starts.");
        if (once)
        {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(80);
            if (ImGui::InputInt("Flag", &sc->onceFlag))
                sc->onceFlag = sc->onceFlag < 0 ? 0 : (sc->onceFlag > 511 ? 511 : sc->onceFlag);
        }

        if (ImGui::SmallButton("Remove"))
            remove = i;
        ImGui::Separator();
        ImGui::PopID();
    }
    if (remove >= 0)
    {
        memmove(&hd->startCs[remove], &hd->startCs[remove + 1], sizeof(hd->startCs[0]) * (size_t)(hd->startCsCount - remove - 1));
        hd->startCsCount--;
    }

    ImGui::BeginDisabled(hd->startCsCount >= EDITOR_MAX_START_CS || inspector->cutsceneCount == 0);
    if (ImGui::Button("Add start cutscene"))
    {
        EditorStartCs* sc = &hd->startCs[hd->startCsCount++];
        sc->spawn = -1;
        sc->cutscene = 0;
        sc->onceFlag = -1;
    }
    ImGui::EndDisabled();
    if (inspector->cutsceneCount == 0)
        ImGui::TextDisabled("(make a cutscene first: the Cutscenes tab)");
}

void Scene_DrawRoomUI(Inspector* inspector)
{

    ImGui::Text("Room Count: %d", inspector->numRooms);

    ImGui::Checkbox("Draw All Rooms", &inspector->drawAllRooms);

    if (!inspector->drawAllRooms)
    {
        for (int i = 0; i < inspector->numRooms; i++)
        {
            char label[32];
            snprintf(label, sizeof(label), "room %d", i);
            ImGui::Checkbox(label, &inspector->showRooms[i]);
        }
    }

    ImGui::Separator();
    Rooms_DrawRoomsUI(inspector);
}

static void DragFloat3Colored(const char* label, float* values, float speed)
{
    ImGui::PushID(label);

    ImGui::Text("%s", label);
    ImGui::SameLine();

    const char* axes[] = { "X", "Y", "Z" };

    ImVec4 colors[] = {
        ImVec4(0.9f, 0.25f, 0.25f, 1.0f),
        ImVec4(0.35f, 0.8f, 0.35f, 1.0f),
        ImVec4(0.3f, 0.55f, 1.0f, 1.0f)
    };

    float width = 45.0f;

    for (int i = 0; i < 3; i++)
    {
        if (i > 0)
        {
            ImGui::SameLine();
        }

        ImGui::PushID(i);
        ImGui::PushItemWidth(width);

        ImGui::PushStyleColor(ImGuiCol_Text, colors[i]);
        ImGui::DragFloat(axes[i], &values[i], speed);
        ImGui::PopStyleColor();

        ImGui::PopItemWidth();
        ImGui::PopID();
    }

    ImGui::PopID();
}

void Scene_DrawObjectUI(Inspector* inspector)
{

    SelectableRef* currentSelection = Select_GetSelectedRef(inspector);

    if (currentSelection != NULL)
    {
        if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
        {
            DragFloat3Colored("Position", (float*)currentSelection->posPtr, 0.1f);
            DragFloat3Colored("Rotation", (float*)currentSelection->rotPtr, 0.1f);
            if (currentSelection->scalePtr)
            {
                DragFloat3Colored("Scale", (float*)currentSelection->scalePtr, 0.1f);
            }
            else
            {
                ImGui::Text("Camera has no scale!");
            }
        }
        ImGui::Separator();

        if (currentSelection->type == SELECTION_CAMERA)
        {
            if (ImGui::Button("Align View to Camera"))
            {
                Vector3 pos = *currentSelection->posPtr;
                Vector3 rot = *currentSelection->rotPtr;

                Quaternion q = QuaternionIdentity();

                Quaternion rotY = QuaternionFromAxisAngle(
                    (Vector3){ 0, 1, 0 },
                    -rot.y * DEG2RAD);

                Quaternion rotX = QuaternionFromAxisAngle(
                    (Vector3){ 1, 0, 0 },
                    rot.x * DEG2RAD);

                Quaternion rotZ = QuaternionFromAxisAngle(
                    (Vector3){ 0, 0, 1 },
                    rot.z * DEG2RAD);

                q = QuaternionMultiply(rotY, rotX);
                q = QuaternionMultiply(q, rotZ);

                Matrix rotationMatrix = QuaternionToMatrix(q);

                Vector3 forward = Vector3Transform(
                    (Vector3){ 0, 0, 1 },
                    rotationMatrix);

                inspector->viewSettings->camera.pos = pos;

                inspector->viewSettings->camera.rot.x =
                    asinf(Clamp(forward.y, -1.0f, 1.0f)) * RAD2DEG;

                inspector->viewSettings->camera.rot.y =
                    atan2f(forward.x, forward.z) * RAD2DEG;
            }

            if (ImGui::Button("Align Camera to View"))
            {
                Vector3 pos = inspector->viewSettings->camera.pos;
                Vector3 rot = inspector->viewSettings->camera.rot;

                Quaternion q = QuaternionIdentity();

                Quaternion rotY = QuaternionFromAxisAngle(
                    (Vector3){ 0, 1, 0 },
                    -rot.y * DEG2RAD);

                Quaternion rotX = QuaternionFromAxisAngle(
                    (Vector3){ 1, 0, 0 },
                    rot.x * DEG2RAD);

                Quaternion rotZ = QuaternionFromAxisAngle(
                    (Vector3){ 0, 0, 1 },
                    rot.z * DEG2RAD);

                q = QuaternionMultiply(rotY, rotX);
                q = QuaternionMultiply(q, rotZ);

                Matrix rotationMatrix = QuaternionToMatrix(q);

                Vector3 forward = Vector3Transform(
                    (Vector3){ 0, 0, 1 },
                    rotationMatrix);

                Vector3 up = Vector3Transform(
                    (Vector3){ 0, 1, 0 },
                    rotationMatrix);

                *currentSelection->posPtr = pos;

                *currentSelection->rotPtr = (Vector3){
                    asinf(Clamp(forward.y, -1.0f, 1.0f)) * RAD2DEG,
                    atan2f(forward.x, forward.z) * RAD2DEG,
                    0.0f
                };
            }
            Cam* cam = &inspector->camCtx.camera[currentSelection->index];

            CameraEditor_DrawMode(&cam->mode);
            if (ImGui::Button("Save as Template..."))
                Templates_BeginSave(inspector, SELECTION_CAMERA, currentSelection->index);
        }

        if (currentSelection->type == SELECTION_LIGHT)
        {
            Selected_CurrentLight(inspector);
        }
        if (currentSelection->type == SELECTION_ACTOR)
        {
            Selected_CurrentActor(inspector);
        }
        else if (currentSelection->type == SELECTION_MESH)
        {
            ImGui::Text("Mesh / Model (Index: %d)", currentSelection->index);
            ImGui::Separator();
            ImGui::DragFloat3("Position", (float*)currentSelection->posPtr, 0.1f);
        }
    }
    else
    {
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Nothing is selected.\nClick an object in the 3D-window.");
    }
}

/* The surfaces' names in a .nmap: offset at byte 52, then u32 count and per
 * surface u8 length + name (the Blender export). None in older files. */
static std::vector<std::string> ReadSurfaceNames(const char* path)
{
    std::vector<std::string> names;
    FILE* f = fopen(path, "rb");
    if (!f)
        return names;
    u32 offset = 0, count = 0;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    if (fseek(f, 52, SEEK_SET) == 0 && fread(&offset, 4, 1, f) == 1 && offset > 56 && (long)offset < size &&
        fseek(f, (long)offset, SEEK_SET) == 0 && fread(&count, 4, 1, f) == 1 && count < 0x10000)
    {
        for (u32 i = 0; i < count; i++)
        {
            u8 len = 0;
            char buf[256];
            if (fread(&len, 1, 1, f) != 1 || fread(buf, 1, len, f) != len)
            {
                names.clear();
                break;
            }
            names.emplace_back(buf, len);
        }
    }
    fclose(f);
    return names;
}

void Inspector_EnsureSurfaceData(Inspector* inspector)
{
    int count = inspector->collision.colHeader ? inspector->collision.colHeader->surfaceCount : 0;

    // the .nmap's names, read again when the file changes (a new export)
    static std::string sPath;
    static long sStamp = -1;
    static std::vector<std::string> sNames;
    long stamp = GetFileModTime(inspector->mapPath);
    bool namesChanged = false;
    if (sPath != inspector->mapPath || stamp != sStamp)
    {
        sPath = inspector->mapPath;
        sStamp = stamp;
        sNames = ReadSurfaceNames(inspector->mapPath);
        namesChanged = true;
    }
    bool named = (int)sNames.size() == count;

    if (inspector->surfaceData != NULL && inspector->surfaceDataCount == count && !namesChanged)
    {
        // a loaded project's settings may be from an older export: names must line up
        bool lined = true;
        for (int i = 0; named && i < count && lined; i++)
            lined = strcmp(inspector->surfaceData[i].name, sNames[i].c_str()) == 0;
        if (lined)
            return;
    }

    CollisionSurfaceData* data = (CollisionSurfaceData*)calloc(count > 0 ? count : 1, sizeof(CollisionSurfaceData));
    if (data == NULL)
        return;
    for (int i = 0; i < count; i++)
    {
        if (named)
            snprintf(data[i].name, sizeof(data[i].name), "%s", sNames[i].c_str());
        // the old settings: by name when both have names, else by number
        const CollisionSurfaceData* old = NULL;
        for (int j = 0; j < inspector->surfaceDataCount && inspector->surfaceData; j++)
        {
            const CollisionSurfaceData* o = &inspector->surfaceData[j];
            if (named && o->name[0] ? strcmp(o->name, data[i].name) == 0 : j == i)
            {
                old = o;
                break;
            }
        }
        if (old)
        {
            char name[64];
            memcpy(name, data[i].name, sizeof(name));
            data[i] = *old;
            memcpy(data[i].name, name, sizeof(name));
        }
    }
    free(inspector->surfaceData);
    inspector->surfaceData = data;
    inspector->surfaceDataCount = count;
}

static const char* kExitFades[] = { "Fade black", "Fade white", "Instant" };

static const char* ExitSceneName(int scene)
{
    if (scene < 0 || scene >= SCENE_ID_MAX || gSceneTable[scene].name == NULL || gSceneTable[scene].name[0] == '\0')
        return "?";
    return gSceneTable[scene].name;
}

static void ExitLabel(const Inspector* inspector, int exit, char* out, size_t size)
{
    if (exit <= 0 || exit > inspector->exitCount)
    {
        snprintf(out, size, exit <= 0 ? "None" : "%d (missing)", exit);
        return;
    }
    const EditorExit* e = &inspector->exits[exit - 1];
    snprintf(out, size, "%d: %s  h%d  spawn %d", exit, ExitSceneName(e->scene), e->header, e->spawn);
}

/* The scene's exits: where a surface with that Exit sends the player. */
static void CollisionExitList(Inspector* inspector)
{
    if (!ImGui::CollapsingHeader("Exits", ImGuiTreeNodeFlags_DefaultOpen))
        return;

    int removeAt = -1;
    for (int i = 0; i < inspector->exitCount; i++)
    {
        EditorExit* e = &inspector->exits[i];
        ImGui::PushID(i);
        ImGui::SeparatorText(TextFormat("Exit %d", i + 1));

        if (ImGui::BeginCombo("Scene", ExitSceneName(e->scene)))
        {
            for (int sc = 0; sc < SCENE_ID_MAX; sc++)
            {
                if (gSceneTable[sc].name == NULL || gSceneTable[sc].name[0] == '\0')
                    continue;
                if (ImGui::Selectable(gSceneTable[sc].name, sc == e->scene))
                    e->scene = sc;
            }
            ImGui::EndCombo();
        }
        ImGui::InputInt("Header", &e->header);
        ImGui::SetItemTooltip("Counted from 0: the scene's first header is 0, the second 1, and so on.");
        ImGui::InputInt("Spawn", &e->spawn);
        if (e->header < 0) e->header = 0;
        if (e->header > 15) e->header = 15;
        if (e->spawn < 0) e->spawn = 0;
        if (e->spawn > 254) e->spawn = 254;
        ImGui::Combo("Transition", &e->fade, kExitFades, IM_ARRAYSIZE(kExitFades));
        ImGui::SetItemTooltip("The spawn is a Player actor in the target scene's header, with param 0 = this number.");

        if (ImGui::SmallButton("Remove"))
            removeAt = i;
        ImGui::PopID();
    }

    if (removeAt >= 0)
    {
        // later exits move down one; surfaces follow (one that used it: none)
        for (int i = removeAt; i < inspector->exitCount - 1; i++)
            inspector->exits[i] = inspector->exits[i + 1];
        inspector->exitCount--;
        for (int s = 0; s < inspector->surfaceDataCount; s++)
        {
            u8* ex = &inspector->surfaceData[s].exit;
            if (*ex == removeAt + 1)
                *ex = 0;
            else if (*ex > removeAt + 1)
                (*ex)--;
        }
    }

    ImGui::BeginDisabled(inspector->exitCount >= MAX_EXITS);
    if (ImGui::Button("+ Add Exit"))
    {
        EditorExit* e = &inspector->exits[inspector->exitCount++];
        memset(e, 0, sizeof(*e));
    }
    ImGui::EndDisabled();
}

void CollisionData(Inspector* inspector)
{
    if (inspector->collision.colHeader == NULL)
    {
        return;
    }

    Inspector_EnsureSurfaceData(inspector);
    CollisionView_DrawSettings(inspector);
    CollisionExitList(inspector);

    int surfaceCount = inspector->surfaceDataCount;
    if (inspector->surfaceData == NULL || surfaceCount == 0)
    {
        return;
    }

    ImGui::SeparatorText("Surface");
    if (inspector->selectedSurface == 0xFF)
    {
        ImGui::TextDisabled("Click a collision surface in the viewport.");
        return;
    }

    if (inspector->selectedSurface >= surfaceCount)
    {
        return;
    }

    CollisionSurfaceData* surface =
        &inspector->surfaceData[inspector->selectedSurface];

    if (surface->name[0])
        ImGui::Text("Surface %d: %s", inspector->selectedSurface, surface->name);
    else
        ImGui::Text("Surface %d (export the map again to see its material)", inspector->selectedSurface);

    char label[96];
    ExitLabel(inspector, surface->exit, label, sizeof(label));
    if (ImGui::BeginCombo("Exit", label))
    {
        for (int e = 0; e <= inspector->exitCount; e++)
        {
            ExitLabel(inspector, e, label, sizeof(label));
            if (ImGui::Selectable(label, surface->exit == e))
                surface->exit = (u8)e;
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("The player standing on this surface leaves the scene through this exit.");

    ImGui::Checkbox("Ignore Camera Collision", &surface->ignoreCameraCollision);
    ImGui::Checkbox("Ignore Player Collision", &surface->ignorePlayerCollision);
    ImGui::Checkbox("Ignore Projectile Collision", &surface->ignoreProjectileCollision);
}

// A tab button: the open tab is drawn in the active colour with a
// line under it, so you see at once where you are.
static void Scene_TabButton(const char* label, int tab, int* selectedTab, const ImVec2& size)
{
    bool open = *selectedTab == tab;
    if (open)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    }
    if (ImGui::Button(label, size))
    {
        *selectedTab = tab;
    }
    if (open)
    {
        ImGui::PopStyleColor(3);
        ImVec2 a = ImGui::GetItemRectMin();
        ImVec2 b = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(a.x, b.y - 3.0f), b,
            ImGui::GetColorU32(ImGuiCol_CheckMark));
    }
}

void Scene_DrawUI(Inspector* inspector)
{
    int* selectedTab = &inspector->tab;
    const ImVec2 tabSize(120, 24);

    // Rad 1
    Scene_TabButton("Selectable Data", TAB_SELECTABLE, selectedTab, tabSize);
    ImGui::SameLine();
    Scene_TabButton("Scene Header", TAB_SCENE_HEADER, selectedTab, tabSize);

    // Rad 2
    Scene_TabButton("Collision", TAB_COLLISION, selectedTab, tabSize);

    // Rad 3
    Scene_TabButton("Material", TAB_MATERIAL, selectedTab, tabSize);
    ImGui::SameLine();
    Scene_TabButton("Cutscenes", TAB_CUTSCENES, selectedTab, tabSize);

    ImGui::Separator();

    // Innhold
    inspector->inCollisionMode = (*selectedTab == TAB_COLLISION);

    if (!inspector->inCollisionMode)
    {
        inspector->selectedSurface = 0xFF;
    }

    switch (*selectedTab)
    {
        case TAB_SELECTABLE:
            Scene_DrawObjectUI(inspector);
            break;

        case TAB_SCENE_HEADER:
            Scene_DrawHeaderUI(inspector);
            break;

        case TAB_COLLISION:
            CollisionData(inspector);
            break;

        case TAB_CUTSCENES:
            Scene_DrawCutsceneUI(inspector);
            break;

        case TAB_MATERIAL:
            MaterialEditor_DrawPanel(inspector);
            break;
    }
}
