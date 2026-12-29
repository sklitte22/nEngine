/*
 * PC dev tools: an ImGui window inside the real game. See pc_devtools.h.
 *
 * Keys (when no text field has the keyboard):
 *   F1  show / hide the tools      F2  pause / run      F3  one frame (while paused)
 *   Left click in the game (tools open): select the actor under the mouse.
 *   Free camera: hold the right mouse button, move the mouse to look, WASD/QE to fly, Shift = fast.
 */
#include "imgui.h"
#include "rlImGui.h"
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstddef>
#include <dlfcn.h>
#include <string>

#define this _this
extern "C"
{
#include "pc_devtools.h"
#include "play.h"
#include "actor.h"
#include "collision.h"
#include "hud_layout.h"
#include "audio.h"
#include "music.h"
#include "save.h"
#include "cs_func.h"
}
#undef this

extern "C" u8 gInputBlocked; // controller.c

static bool sOpen = false;
static bool sLayoutOk = true; // C and C++ agree on PlayState's layout
static bool sPaused = false;
static bool sStep = false;
static float sTimeScale = 1.0f; // multiplies play->deltaTime (Play_SetFrameTime sets it each frame)
static bool sShowCollision = false;
static bool sShowActors = true;
static bool sShowColliders = false;
static float sPickRadius = 25.0f; // world units around actor pos + sPickHeight
static float sPickHeight = 20.0f;
static Actor* sSel = nullptr;

// Free camera
static bool sFreeCam = false;
static bool sCamOverridden = false; // mainCam holds the free camera since the last update
static Vec3f sGameEye, sGameAt;     // the game's own camera, given back before each Game_Update
static Vector3 sFlyPos;
static float sFlyYaw = 0.0f, sFlyPitch = 0.0f; // degrees
static float sFlySpeed = 300.0f;               // units per second

/* ------------------------------------------------------------------------- */

static const char* ActorName(s16 id)
{
    static char buf[64];
    if (id < 0 || id >= ACTOR_ID_MAX)
        return "?";
    // The table stringifies "Player" with its quotes: drop them.
    const char* n = actorNames[id];
    size_t len = strlen(n);
    if (len >= 2 && n[0] == '"' && n[len - 1] == '"')
    {
        snprintf(buf, sizeof(buf), "%.*s", (int)(len - 2), n + 1);
        return buf;
    }
    return n;
}

static u32 InstanceSize(const Actor* a)
{
    if (a->id < 0 || a->id >= ACTOR_ID_MAX || !gActorTable[a->id].profile)
        return sizeof(Actor);
    return gActorTable[a->id].profile->instanceSize;
}

static bool ActorAlive(PlayState* play, const Actor* a)
{
    for (int i = 0; i < play->actorList.count; i++)
        if (play->actorList.actors[i] == a)
            return a != nullptr;
    return false;
}

static float AngleToDeg(s16 a)
{
    return (float)a * (360.0f / 65536.0f);
}
static s16 DegToAngle(float d)
{
    return (s16)(s32)lroundf(fmodf(d, 360.0f) * (65536.0f / 360.0f));
}

static bool DragAngle3(const char* label, Vec3s* r)
{
    float d[3] = { AngleToDeg(r->x), AngleToDeg(r->y), AngleToDeg(r->z) };
    if (ImGui::DragFloat3(label, d, 0.5f, 0.0f, 0.0f, "%.1f deg"))
    {
        r->x = DegToAngle(d[0]);
        r->y = DegToAngle(d[1]);
        r->z = DegToAngle(d[2]);
        return true;
    }
    return false;
}

/* The camera the game draws with (pc_main.c): same eye/at/up and fov. */
static Camera3D GameCamera(PlayState* play)
{
    nCamera* c = &play->mainCam;
    Camera3D cam = {};
    cam.position = Vector3{ c->eye.x, c->eye.y, c->eye.z };
    cam.target = Vector3{ c->at.x, c->at.y, c->at.z };
    cam.up = Vector3{ c->up.x, c->up.y, c->up.z };
    if (Vector3Length(cam.up) < 0.001f)
        cam.up = Vector3{ 0, 1, 0 };
    cam.fovy = (c->fov > 1.0f && c->fov < 179.0f) ? c->fov : 60.0f;
    cam.projection = CAMERA_PERSPECTIVE;
    return cam;
}

static Vector3 PickCenter(const Actor* a)
{
    return Vector3{ a->world.pos.x, a->world.pos.y + sPickHeight, a->world.pos.z };
}

/* ------------------------------------------------------------------------- */

extern "C" void DevTools_Init(void)
{
    rlImGuiSetup(true);
    ImGui::GetIO().IniFilename = nullptr;         // no imgui.ini next to the game
    const char* env = getenv("NENGINE_DEVTOOLS"); // NENGINE_DEVTOOLS=1: start with the tools open
    sOpen = env && env[0] == '1';

    // A header that compiles differently in C++ (a macro, bool, packing) would make
    // the tools read and write the wrong bytes: check against the C build.
    sLayoutOk = DevTools_CPlayStateSize() == sizeof(PlayState) &&
                DevTools_CPlayStateLastOffset() == offsetof(PlayState, hud) &&
                DevTools_CActorSize() == sizeof(Actor);
    if (!sLayoutOk)
        TraceLog(LOG_ERROR, "DevTools: PlayState is %u bytes in C but %zu in C++ - Play tab disabled",
                 DevTools_CPlayStateSize(), sizeof(PlayState));
}

extern "C" void DevTools_Shutdown(void)
{
    rlImGuiShutdown();
}

extern "C" int DevTools_BeginUpdate(PlayState* play)
{
    ImGuiIO& io = ImGui::GetIO();
    bool typing = io.WantTextInput;

    if (!typing)
    {
        if (IsKeyPressed(KEY_F1))
            sOpen = !sOpen;
        if (IsKeyPressed(KEY_F2))
            sPaused = !sPaused;
        if (IsKeyPressed(KEY_F3) && sPaused)
            sStep = true;
    }

    // Keys meant for the tools (or the free camera) do not reach the game.
    gInputBlocked = (sOpen && io.WantCaptureKeyboard) || (sFreeCam && IsMouseButtonDown(MOUSE_BUTTON_RIGHT));

    if (sSel && !ActorAlive(play, sSel))
        sSel = nullptr;

    // The game keeps its own camera under the free camera.
    if (sCamOverridden)
    {
        play->mainCam.eye = sGameEye;
        play->mainCam.at = sGameAt;
        sCamOverridden = false;
    }

    play->deltaTime *= sTimeScale;

    if (!sPaused)
        return 1;
    if (sStep)
    {
        sStep = false;
        return 1;
    }
    return 0;
}

static void UpdateFreeCam(PlayState* play)
{
    if (!sFreeCam)
        return;

    nCamera* c = &play->mainCam;
    sGameEye = c->eye;
    sGameAt = c->at;
    sCamOverridden = true;

    ImGuiIO& io = ImGui::GetIO();
    if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) && !io.WantCaptureMouse)
    {
        Vector2 d = GetMouseDelta();
        sFlyYaw -= d.x * 0.2f;
        sFlyPitch = std::clamp(sFlyPitch - d.y * 0.2f, -89.0f, 89.0f);

        float yaw = sFlyYaw * DEG2RAD, pitch = sFlyPitch * DEG2RAD;
        Vector3 fwd = { cosf(pitch) * sinf(yaw), sinf(pitch), cosf(pitch) * cosf(yaw) };
        Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, Vector3{ 0, 1, 0 }));
        float step = sFlySpeed * GetFrameTime() * (IsKeyDown(KEY_LEFT_SHIFT) ? 4.0f : 1.0f);
        if (IsKeyDown(KEY_W))
            sFlyPos = Vector3Add(sFlyPos, Vector3Scale(fwd, step));
        if (IsKeyDown(KEY_S))
            sFlyPos = Vector3Subtract(sFlyPos, Vector3Scale(fwd, step));
        if (IsKeyDown(KEY_D))
            sFlyPos = Vector3Add(sFlyPos, Vector3Scale(right, step));
        if (IsKeyDown(KEY_A))
            sFlyPos = Vector3Subtract(sFlyPos, Vector3Scale(right, step));
        if (IsKeyDown(KEY_E))
            sFlyPos.y += step;
        if (IsKeyDown(KEY_Q))
            sFlyPos.y -= step;
    }

    float yaw = sFlyYaw * DEG2RAD, pitch = sFlyPitch * DEG2RAD;
    Vector3 fwd = { cosf(pitch) * sinf(yaw), sinf(pitch), cosf(pitch) * cosf(yaw) };
    c->eye = Vec3f{ sFlyPos.x, sFlyPos.y, sFlyPos.z };
    c->at = Vec3f{ sFlyPos.x + fwd.x * 100.0f, sFlyPos.y + fwd.y * 100.0f, sFlyPos.z + fwd.z * 100.0f };
}

static void StartFreeCam(PlayState* play)
{
    nCamera* c = &play->mainCam;
    sFlyPos = Vector3{ c->eye.x, c->eye.y, c->eye.z };
    Vector3 d = Vector3Normalize(Vector3{ c->at.x - c->eye.x, c->at.y - c->eye.y, c->at.z - c->eye.z });
    sFlyYaw = atan2f(d.x, d.z) * RAD2DEG;
    sFlyPitch = asinf(std::clamp(d.y, -1.0f, 1.0f)) * RAD2DEG;
}

static void PickActor(PlayState* play)
{
    if (!sOpen || ImGui::GetIO().WantCaptureMouse || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        return;

    Ray ray = GetMouseRay(GetMousePosition(), GameCamera(play));
    Actor* best = nullptr;
    float bestDist = 1e30f;
    for (int i = 0; i < play->actorList.count; i++)
    {
        Actor* a = play->actorList.actors[i];
        if (!a)
            continue;
        RayCollision hit = GetRayCollisionSphere(ray, PickCenter(a), sPickRadius);
        if (hit.hit && hit.distance < bestDist)
        {
            best = a;
            bestDist = hit.distance;
        }
    }
    sSel = best; // clicking empty space clears the selection
}

extern "C" void DevTools_EndUpdate(PlayState* play)
{
    UpdateFreeCam(play);
    PickActor(play);
}

static bool sShowSizeRef = false;

/* Sizes beside the actor the camera follows (else the selected one), to check
 * a scene's scale: a standard door (60 wide, 100 high) and a human-sized
 * character (radius 14, 40 high). */
static void DrawSizeReference(PlayState* play)
{
    Actor* player = play->mainCam.target; // any actor: the engine knows no player
    if (!player || !ActorAlive(play, player))
        player = sSel;
    if (!player)
        return;
    float yaw = player->shape.rot.y * (PI / 32768.0f);
    Vector3 right = { cosf(yaw), 0.0f, -sinf(yaw) };
    Vector3 base = { player->world.pos.x, player->world.pos.y, player->world.pos.z };

    // The door: a box 60 x 100 x 6 standing on the floor, its face toward the character's side.
    Vector3 door = Vector3Add(base, Vector3Scale(right, 70.0f));
    rlPushMatrix();
    rlTranslatef(door.x, door.y + 50.0f, door.z);
    rlRotatef(yaw * RAD2DEG, 0, 1, 0);
    DrawCubeWires(Vector3{ 0, 0, 0 }, 60.0f, 100.0f, 6.0f, ORANGE);
    rlPopMatrix();

    // A character: a cylinder 40 high on the other side.
    Vector3 character = Vector3Add(base, Vector3Scale(right, -40.0f));
    DrawCylinderWires(character, 14.0f, 14.0f, 40.0f, 10, GREEN);

    // A ruler at the player: a tick every 10 units, a long one every 50, up to 100.
    for (int h = 0; h <= 100; h += 10)
    {
        float l = (h % 50 == 0) ? 12.0f : 5.0f;
        Vector3 p = Vector3Add(base, Vector3{ 0, (float)h, 0 });
        DrawLine3D(Vector3Subtract(p, Vector3Scale(right, l)), Vector3Add(p, Vector3Scale(right, l)), YELLOW);
    }
    DrawLine3D(base, Vector3Add(base, Vector3{ 0, 100, 0 }), YELLOW);
}

extern "C" void DevTools_Draw3D(PlayState* play)
{
    if (sShowSizeRef)
        DrawSizeReference(play);

    if (sShowCollision)
        DrawCollisionTriangle3D(play->collision.colHeader, 0xFF);

    // the actors' colliders this frame (collider.h), drawn as
    // see-through filled cylinders, hitbox red, hurtbox blue,
    // solid white; one with several roles gets each color on top of the other.
    if (sShowColliders)
    {
        const ColliderContext* cc = &play->colliders;
        rlDrawRenderBatchActive();
        rlDisableDepthMask(); // see-through: they do not hide each other
        rlDisableBackfaceCulling();
        for (int i = 0; i < cc->count; i++)
        {
            const ActorCollider* c = cc->list[i];
            Vector3 base = { c->pos.x, c->pos.y, c->pos.z };
            unsigned char alpha = c->contactCount > 0 ? 110 : 60; // brighter while touching or hitting
            if (c->quadCount > 0) // a blade's sweep instead of a cylinder
            {
                for (int q = 0; q < c->quadCount; q++)
                {
                    Vector3 v[4];
                    for (int k = 0; k < 4; k++)
                        v[k] = Vector3{ c->quads[q][k].x, c->quads[q][k].y, c->quads[q][k].z };
                    DrawTriangle3D(v[0], v[1], v[2], Color{ 255, 0, 0, alpha });
                    DrawTriangle3D(v[0], v[2], v[3], Color{ 255, 0, 0, alpha });
                }
                continue;
            }
            if (c->flags & COLLIDER_SOLID)
                DrawCylinder(base, c->radius, c->radius, c->height, 16, Color{ 255, 255, 255, alpha });
            if (c->flags & COLLIDER_HURTBOX)
                DrawCylinder(base, c->radius, c->radius, c->height, 16, Color{ 0, 0, 255, alpha });
            if (c->flags & COLLIDER_HITBOX)
                DrawCylinder(base, c->radius, c->radius, c->height, 16, Color{ 255, 0, 0, alpha });
        }
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
        rlEnableDepthMask();
    }

    if (!sOpen || !sShowActors)
        return;

    for (int i = 0; i < play->actorList.count; i++)
    {
        Actor* a = play->actorList.actors[i];
        if (!a)
            continue;
        bool sel = a == sSel;
        DrawSphereWires(PickCenter(a), sPickRadius, 6, 8, sel ? YELLOW : Fade(SKYBLUE, 0.6f));
        if (sel)
        {
            Vector3 p = { a->world.pos.x, a->world.pos.y, a->world.pos.z };
            float L = sPickRadius * 2.0f;
            DrawLine3D(p, Vector3Add(p, Vector3{ L, 0, 0 }), RED);
            DrawLine3D(p, Vector3Add(p, Vector3{ 0, L, 0 }), GREEN);
            DrawLine3D(p, Vector3Add(p, Vector3{ 0, 0, L }), BLUE);
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Window                                                                    */
/* ------------------------------------------------------------------------- */

static void DrawField(PlayState* play, u8* base, const DevField& f, const char* label)
{
    void* p = base + f.offset;
    ImGui::PushID(f.name);
    switch (f.type)
    {
        case DF_U8:
            ImGui::DragScalar(label, ImGuiDataType_U8, p, 0.2f);
            break;
        case DF_S8:
            ImGui::DragScalar(label, ImGuiDataType_S8, p, 0.2f);
            break;
        case DF_U16:
            ImGui::DragScalar(label, ImGuiDataType_U16, p, 0.5f);
            break;
        case DF_S16:
            ImGui::DragScalar(label, ImGuiDataType_S16, p, 0.5f);
            break;
        case DF_U32:
            ImGui::DragScalar(label, ImGuiDataType_U32, p, 1.0f);
            break;
        case DF_S32:
            ImGui::DragScalar(label, ImGuiDataType_S32, p, 1.0f);
            break;
        case DF_F32:
            ImGui::DragFloat(label, (float*)p, 0.1f);
            break;
        case DF_BOOL:
            ImGui::Checkbox(label, (bool*)p);
            break;
        case DF_ANGLE:
        {
            float d = AngleToDeg(*(s16*)p);
            if (ImGui::DragFloat(label, &d, 0.5f, 0.0f, 0.0f, "%.1f deg"))
                *(s16*)p = DegToAngle(d);
            break;
        }
        case DF_VEC3F:
            ImGui::DragFloat3(label, (float*)p, 0.1f);
            break;
        case DF_VEC3S:
            ImGui::DragScalarN(label, ImGuiDataType_S16, p, 3, 0.5f);
            break;
        case DF_STR:
        {
            const char* s = *(const char**)p;
            ImGui::LabelText(label, "%s", s ? s : "(null)");
            break;
        }
        case DF_PTR:
        {
            void* v = *(void**)p;
            Actor* asActor = ActorAlive(play, (Actor*)v) ? (Actor*)v : nullptr;
            if (asActor)
            {
                ImGui::LabelText(label, "%s (%p)", ActorName(asActor->id), v);
                ImGui::SameLine();
                if (ImGui::SmallButton("select"))
                    sSel = asActor;
            }
            else
            {
                // a function (an actionFunc): its name, if it is not static
                Dl_info info;
                if (v != nullptr && dladdr(v, &info) && info.dli_sname && info.dli_saddr == v)
                    ImGui::LabelText(label, "%s", info.dli_sname);
                else
                    ImGui::LabelText(label, "%p", v);
            }
            break;
        }
        default:
            break;
    }
    ImGui::PopID();
}


/* Fields in groups: "collider.radius" goes under a "collider" node (closed at
 * first), one node per nested struct. Returns the index after the group. */
static u16 DrawFieldGroup(PlayState* play, u8* base, const DevField* f, u16 i, u16 n, const char* prefix, size_t plen)
{
    while (i < n && strncmp(f[i].name, prefix, plen) == 0)
    {
        const char* rest = f[i].name + plen;
        const char* dot = strchr(rest, '.');
        if (dot == nullptr)
        {
            DrawField(play, base, f[i], rest);
            i++;
            continue;
        }
        const char* group = f[i].name; // "collider." is the prefix of its fields
        size_t glen = (size_t)(dot - group) + 1;
        if (ImGui::TreeNode(group, "%.*s", (int)(dot - rest), rest))
        {
            i = DrawFieldGroup(play, base, f, i, n, group, glen);
            ImGui::TreePop();
        }
        else
        {
            while (i < n && strncmp(f[i].name, group, glen) == 0)
                i++;
        }
    }
    return i;
}

static void DrawRawBytes(u8* base, u32 from, u32 to)
{
    if (to <= from)
    {
        ImGui::TextDisabled("(no data after Actor)");
        return;
    }
    ImGui::TextDisabled("No field list for this actor (gen_actor_fields.py did not find its struct). Raw bytes:");
    u32 end = std::min(to, from + 512u);
    char line[128];
    for (u32 o = from; o < end; o += 16)
    {
        int n = snprintf(line, sizeof(line), "+%03X ", o);
        for (u32 i = o; i < o + 16 && i < end; i++)
            n += snprintf(line + n, sizeof(line) - n, "%02X ", base[i]);
        ImGui::TextUnformatted(line);
    }
    if (end < to)
        ImGui::TextDisabled("... %u more bytes", to - end);
}

/* ------------------------------------------------------------------------- */
/* Cutscenes                                                                 */
/* ------------------------------------------------------------------------- */

static const char* kCsCmdNames[CS_CMD_MAX] = { "None", "(removed)", "Fade In", "Fade Out", "Dialog",
                                              "(removed)", "Grayscale", "Set Flag", "Event", "Run Function" };

static void TabCutscenes(PlayState* play)
{
    CutscenePlayer* ctx = &play->cutscene;
    nScene* scene = play->scene.loadedScene;
    bool playing = Cutscene_IsPlaying(play);

    // now
    if (playing)
    {
        CutsceneData* cs = ctx->cutscene;
        ImGui::Text("Playing: %d %s", ctx->index, cs->name);
        float dur = (float)(cs->frameDuration > 0 ? cs->frameDuration : 1);
        char over[64];
        snprintf(over, sizeof(over), "frame %.0f / %d", ctx->frame, cs->frameDuration);
        ImGui::ProgressBar(ctx->frame / dur, ImVec2(-1, 0), over);
        float f = ctx->frame;
        if (ImGui::SliderFloat("Frame", &f, 0.0f, dur, "%.0f"))
            ctx->frame = f; // the commands and the camera follow at the next update
        ImGui::SetItemTooltip("Jump in the cutscene. Set Flag / Event commands are done once, when first reached.");

        if (ImGui::Button("Skip (START)"))
            Cutscene_Skip(play);
        ImGui::SetItemTooltip("To the end: every Set Flag and Event not done yet is done");
        ImGui::SameLine();
        if (ImGui::Button("Restart"))
        {
            u8 index = ctx->index;
            Cutscene_Stop(play);
            Cutscene_Play(play, index);
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop"))
            Cutscene_Stop(play);
        ImGui::SetItemTooltip("Just stop: what has not happened yet does not happen");
        if (cs->flags & CS_FLAG_NO_SKIP)
            ImGui::TextDisabled("(marked Can't skip: START does nothing, the button still skips)");
    }
    else
    {
        ImGui::TextDisabled("No cutscene playing.");
    }

    // speed
    float speed = ctx->speed > 0.0f ? ctx->speed : 1.0f;
    static const float kSpeeds[] = { 0.1f, 0.25f, 0.5f, 1.0f, 2.0f };
    ImGui::Text("Speed");
    for (int i = 0; i < 5; i++)
    {
        ImGui::SameLine();
        char label[16];
        snprintf(label, sizeof(label), "%gx", kSpeeds[i]);
        if (ImGui::RadioButton(label, fabsf(speed - kSpeeds[i]) < 0.001f))
            ctx->speed = kSpeeds[i];
    }
    ImGui::TextDisabled("Pause / step a frame: F2 / F3 (the whole game)");

    // the commands at this frame
    if (playing && ImGui::CollapsingHeader("Commands", ImGuiTreeNodeFlags_DefaultOpen))
    {
        CutsceneData* cs = ctx->cutscene;
        if (ImGui::BeginTable("cmds", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
        {
            ImGui::TableSetupColumn("Command");
            ImGui::TableSetupColumn("Frames");
            ImGui::TableSetupColumn("Args");
            ImGui::TableSetupColumn("Now");
            ImGui::TableHeadersRow();
            for (int i = 0; cs->csCmd && i < cs->cmdCount; i++)
            {
                const CutsceneCommands* cmd = &cs->csCmd[i];
                bool once = cmd->id == CS_CMD_SET_FLAG || cmd->id == CS_CMD_EVENT ||
                            (cmd->id == CS_CMD_RUN_FUNC && cmd->commands[1] != CS_FUNC_EVERY_FRAME);
                bool active = ctx->frame >= cmd->frameStart && ctx->frame <= cmd->frameEnd;
                bool fired = i < CS_MAX_COMMANDS && ((ctx->fired[i >> 3] >> (i & 7)) & 1);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                const char* name = (cmd->id >= 0 && cmd->id < CS_CMD_MAX) ? kCsCmdNames[cmd->id] : "?";
                if (active && !once)
                    ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "%s", name);
                else
                    ImGui::TextUnformatted(name);
                ImGui::TableNextColumn();
                if (once)
                    ImGui::Text("%u", cmd->frameStart);
                else
                    ImGui::Text("%u-%u", cmd->frameStart, cmd->frameEnd);
                ImGui::TableNextColumn();
                if (cmd->id == CS_CMD_RUN_FUNC)
                {
                    const char* fn = CsFunc_Name(cmd->commands[0]);
                    ImGui::Text("%s(%d)", fn ? fn : "(missing)", cmd->commands[2]);
                }
                else
                    ImGui::Text("%d %d %d", cmd->commands[0], cmd->commands[1], cmd->commands[2]);
                ImGui::TableNextColumn();
                if (once)
                    ImGui::TextUnformatted(fired ? "done" : "-");
                else
                    ImGui::TextUnformatted(active ? "on" : "");
            }
            ImGui::EndTable();
        }
    }

    // the scene's cutscenes
    if (ImGui::CollapsingHeader("This scene's cutscenes", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (scene == NULL || scene->cutsceneCount == 0)
            ImGui::TextDisabled("(none)");
        for (int c = 0; scene && c < scene->cutsceneCount; c++)
        {
            ImGui::PushID(c);
            if (ImGui::SmallButton("Play"))
            {
                Cutscene_Stop(play);
                Cutscene_Play(play, (u8)c);
            }
            ImGui::SameLine();
            ImGui::Text("%d %s  (%d frames, %d commands)", c, scene->cutscenes[c].name, scene->cutscenes[c].frameDuration,
                        scene->cutscenes[c].cmdCount);
            ImGui::PopID();
        }

        if (scene && scene->header && play->scene.curHeader < scene->headerCount)
        {
            const SceneHeader* hd = &scene->header[play->scene.curHeader];
            ImGui::SeparatorText("Start cutscenes (this header)");
            ImGui::TextDisabled("came in by spawn: %s", play->transition.nextEntrance == SPAWN_NONE ? "none" : "");
            if (play->transition.nextEntrance != SPAWN_NONE)
            {
                ImGui::SameLine();
                ImGui::Text("%d", play->transition.nextEntrance);
            }
            if (hd->startCsCount == 0)
                ImGui::TextDisabled("(none)");
            for (int i = 0; i < hd->startCsCount; i++)
            {
                const StartCutscene* sc = &hd->startCs[i];
                char spawn[16];
                if (sc->spawn == START_CS_ANY_SPAWN)
                    snprintf(spawn, sizeof(spawn), "any");
                else
                    snprintf(spawn, sizeof(spawn), "%d", sc->spawn);
                if (sc->onceFlag == EVENT_FLAG_NONE)
                    ImGui::Text("spawn %s -> cutscene %d", spawn, sc->cutscene);
                else
                    ImGui::Text("spawn %s -> cutscene %d, once (flag %d: %s)", spawn, sc->cutscene, sc->onceFlag,
                                Flags_GetEvent(sc->onceFlag) ? "set, seen" : "not set");
            }
        }
    }

    // event flags
    if (ImGui::CollapsingHeader("Event flags"))
    {
        static int sFlag = 0;
        ImGui::SetNextItemWidth(100);
        ImGui::InputInt("##flag", &sFlag);
        sFlag = sFlag < 0 ? 0 : (sFlag >= EVENT_FLAG_COUNT ? EVENT_FLAG_COUNT - 1 : sFlag);
        ImGui::SameLine();
        if (ImGui::Button("Set"))
            Flags_SetEvent((u16)sFlag);
        ImGui::SameLine();
        if (ImGui::Button("Clear"))
            Flags_ClearEvent((u16)sFlag);
        ImGui::SameLine();
        if (ImGui::Button("Clear all"))
            memset(gSave.eventFlags, 0, sizeof(gSave.eventFlags));
        ImGui::TextDisabled("Set now:");
        int shown = 0;
        for (int f = 0; f < EVENT_FLAG_COUNT; f++)
        {
            if (!Flags_GetEvent((u16)f))
                continue;
            if (shown++ % 10 != 0)
                ImGui::SameLine();
            ImGui::PushID(f);
            char label[16];
            snprintf(label, sizeof(label), "%d", f);
            if (ImGui::SmallButton(label))
                Flags_ClearEvent((u16)f);
            ImGui::SetItemTooltip("Click: clear it");
            ImGui::PopID();
        }
        if (shown == 0)
            ImGui::TextDisabled("(none)");
    }
}

/* ------------------------------------------------------------------------- */
/* Save                                                                      */
/* ------------------------------------------------------------------------- */

static void TabSave(PlayState* play)
{
    static char sMsg[160] = "";
    ImGui::TextDisabled("Files: %s", Save_GetPath(0));
    ImGui::TextDisabled("Now: scene %d, header %d, came in by spawn %s", play->sceneId, play->scene.curHeader,
                        play->transition.nextEntrance == SPAWN_NONE ? "none" : "");
    if (play->transition.nextEntrance != SPAWN_NONE)
    {
        ImGui::SameLine();
        ImGui::TextDisabled("%d", play->transition.nextEntrance);
    }

    if (ImGui::BeginTable("slots", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
    {
        ImGui::TableSetupColumn("Slot");
        ImGui::TableSetupColumn("Holds");
        ImGui::TableSetupColumn("");
        ImGui::TableHeadersRow();
        for (u8 slot = 0; slot < SAVE_SLOT_COUNT; slot++)
        {
            SaveSlotInfo info;
            Save_GetInfo(slot, &info);
            ImGui::PushID(slot);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%u", (unsigned)slot);
            ImGui::TableNextColumn();
            if (!info.exists)
                ImGui::TextDisabled("empty");
            else if (info.broken)
                ImGui::TextColored(ImVec4(1, 0.4f, 0.3f, 1), "broken");
            else if (info.spawn == SPAWN_NONE)
                ImGui::Text("scene %d, header %d, %u B game data", info.scene, info.header, (unsigned)info.gameSize);
            else
                ImGui::Text("scene %d, header %d, spawn %d, %u B game data", info.scene, info.header, info.spawn,
                            (unsigned)info.gameSize);
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("Save here"))
                snprintf(sMsg, sizeof(sMsg), Save_Write(play, slot) ? "Saved in slot %u." : "Slot %u: could not write.",
                         (unsigned)slot);
            ImGui::SameLine();
            ImGui::BeginDisabled(!info.exists || info.broken);
            if (ImGui::SmallButton("Load"))
                snprintf(sMsg, sizeof(sMsg), Save_Read(slot) ? "Slot %u loaded (flags and game data)." : "Slot %u: could not read.",
                         (unsigned)slot);
            ImGui::SetItemTooltip("Flags and game data only: you stay where you are");
            ImGui::SameLine();
            if (ImGui::SmallButton("Continue"))
            {
                if (Save_Read(slot))
                {
                    Save_Continue(play);
                    snprintf(sMsg, sizeof(sMsg), "Slot %u: going to where it was saved.", (unsigned)slot);
                }
            }
            ImGui::SetItemTooltip("Load it and go to its scene, header and spawn");
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(!info.exists);
            if (ImGui::SmallButton("Delete"))
                snprintf(sMsg, sizeof(sMsg), Save_Delete(slot) ? "Slot %u deleted." : "Slot %u: could not delete.", (unsigned)slot);
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    if (ImGui::Button("New game (clear flags and game data)"))
    {
        Save_New();
        snprintf(sMsg, sizeof(sMsg), "Flags and game data cleared (the files are not touched).");
    }
    if (sMsg[0])
        ImGui::TextWrapped("%s", sMsg);
    ImGui::TextDisabled("Event flags: the Cutscenes tab.");
}

static void DrawSelectedActor(PlayState* play)
{
    Actor* a = sSel;
    ImGui::SeparatorText(ActorName(a->id));
    ImGui::TextDisabled("id %d   %u bytes   %p", a->id, InstanceSize(a), (void*)a);

    ImGui::DragFloat3("Pos", &a->world.pos.x, 1.0f);
    DragAngle3("Rot", &a->world.rot);
    ImGui::DragFloat3("Scale", &a->scale.x, 0.001f, 0.0f, 0.0f, "%.4f");
    ImGui::DragFloat3("Velocity", &a->velocity.x, 0.1f);
    ImGui::DragFloat("Speed", &a->speed, 0.1f);
    ImGui::DragFloat("Gravity", &a->gravity, 0.05f);
    ImGui::DragFloat("Terminal velocity", &a->terminalVelocity, 0.1f);
    ImGui::InputScalar("Param 0", ImGuiDataType_U32, &a->param[0], nullptr, nullptr, "%08X", ImGuiInputTextFlags_CharsHexadecimal);
    ImGui::InputScalar("Param 1", ImGuiDataType_U32, &a->param[1], nullptr, nullptr, "%08X", ImGuiInputTextFlags_CharsHexadecimal);

    if (ImGui::TreeNode("Home / shape"))
    {
        ImGui::DragFloat3("Home pos", &a->home.pos.x, 1.0f);
        DragAngle3("Home rot", &a->home.rot);
        DragAngle3("Shape rot", &a->shape.rot);
        ImGui::DragFloat("Y offset", &a->shape.yOffset, 0.1f);
        ImGui::DragFloat("Shadow scale", &a->shape.shadowScale, 0.01f);
        ImGui::DragScalar("Shadow alpha", ImGuiDataType_U8, &a->shape.shadowAlpha, 0.5f);
        ImGui::TreePop();
    }

    if (ImGui::Button("Back to home"))
    {
        a->world = a->home;
        a->velocity = Vec3f{ 0, 0, 0 };
    }
    ImGui::SameLine();
    if (ImGui::Button("Look at it"))
    {
        if (!sFreeCam)
        {
            sFreeCam = true;
            StartFreeCam(play);
        }
        Vector3 c = PickCenter(a);
        float yaw = sFlyYaw * DEG2RAD, pitch = sFlyPitch * DEG2RAD;
        Vector3 fwd = { cosf(pitch) * sinf(yaw), sinf(pitch), cosf(pitch) * cosf(yaw) };
        sFlyPos = Vector3Subtract(c, Vector3Scale(fwd, 250.0f));
    }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.15f, 0.15f, 1.0f));
    bool destroy = ImGui::Button("Destroy");
    ImGui::PopStyleColor();

    ImGui::SeparatorText("Fields");
    u8* base = (u8*)a;
    const DevActorFields* fields = DevTools_FieldsFor(a->id);
    if (fields)
    {
        DrawFieldGroup(play, base, fields->fields, 0, fields->count, "", 0);
    }
    else
    {
        DrawRawBytes(base, (u32)sizeof(Actor), InstanceSize(a));
    }

    if (destroy)
    {
        Actor_Destroy(play, a);
        sSel = nullptr;
    }
}

static void TabActors(PlayState* play)
{
    static int spawnId = 0;
    ImGui::SetNextItemWidth(150);
    ImGui::Combo("##spawn", &spawnId, [](void*, int i)
                 { return ActorName((s16)i); },
                 nullptr,
                 ACTOR_ID_MAX);
    ImGui::SameLine();
    if (ImGui::Button("Spawn at camera target"))
    {
        Vec3f pos = sFreeCam ? Vec3f{ sFlyPos.x, sFlyPos.y, sFlyPos.z } : play->mainCam.at;
        if (sFreeCam)
        {
            float yaw = sFlyYaw * DEG2RAD, pitch = sFlyPitch * DEG2RAD;
            pos.x += cosf(pitch) * sinf(yaw) * 200.0f;
            pos.y += sinf(pitch) * 200.0f;
            pos.z += cosf(pitch) * cosf(yaw) * 200.0f;
        }
        Actor* a = Actor_Spawn(play, (s16)spawnId, &pos, 0, 0, 0, 0, 0);
        if (a)
            sSel = a;
    }

    ImGui::BeginChild("actorList", ImVec2(0, 150), ImGuiChildFlags_Borders);
    for (int i = 0; i < play->actorList.count; i++)
    {
        Actor* a = play->actorList.actors[i];
        if (!a)
            continue;
        char label[96];
        snprintf(label, sizeof(label), "%2d  %s  (%.0f, %.0f, %.0f)###%p", i, ActorName(a->id), a->world.pos.x, a->world.pos.y, a->world.pos.z, (void*)a);
        if (ImGui::Selectable(label, a == sSel))
            sSel = a;
    }
    ImGui::EndChild();
    ImGui::TextDisabled("%d / %d actors.  Click an actor in the game to select it.", play->actorList.count, MAX_ACTOR_COUNT);

    if (sSel)
        DrawSelectedActor(play);
}

static void TabCamera(PlayState* play)
{
    nCamera* c = &play->mainCam;
    ImGui::DragFloat("FOV", &c->fov, 0.2f, 5.0f, 170.0f, "%.1f");
    ImGui::DragFloat("Near", &c->near, 0.05f, 0.01f, 1000.0f, "%.2f");
    ImGui::DragFloat("Far", &c->far, 50.0f, 10.0f, 1000000.0f, "%.0f");
    ImGui::TextDisabled("Camera modes may set fov every frame (camera.c).");
    ImGui::Text("Eye %.1f %.1f %.1f", c->eye.x, c->eye.y, c->eye.z);
    ImGui::Text("At  %.1f %.1f %.1f", c->at.x, c->at.y, c->at.z);

    ImGui::Separator();
    if (ImGui::Checkbox("Free camera", &sFreeCam) && sFreeCam)
        StartFreeCam(play);
    ImGui::SameLine();
    ImGui::TextDisabled("(right mouse + WASD/QE, Shift fast)");
    ImGui::DragFloat("Fly speed", &sFlySpeed, 5.0f, 10.0f, 10000.0f, "%.0f");
}

static void TabView(PlayState* play)
{
    ImGui::Checkbox("Collision", &sShowCollision);
    if (!play->collision.colHeader)
    {
        ImGui::SameLine();
        ImGui::TextDisabled("(no collision loaded)");
    }
    else
    {
        ImGui::SameLine();
        ImGui::TextDisabled("%d triangles", play->collision.colHeader->triangleCount);
    }
    ImGui::Checkbox("Actor markers", &sShowActors);
    ImGui::Checkbox("Colliders", &sShowColliders);
    ImGui::SameLine();
    ImGui::TextDisabled("hitbox red, hurtbox blue, solid white; brighter while touching");
    ImGui::DragFloat("Pick radius", &sPickRadius, 0.5f, 1.0f, 1000.0f, "%.0f");
    ImGui::DragFloat("Pick height", &sPickHeight, 0.5f, -1000.0f, 1000.0f, "%.0f");
    ImGui::Checkbox("Size reference", &sShowSizeRef);
    ImGui::SameLine();
    ImGui::TextDisabled("at the camera's target (else the selected actor):");
    ImGui::TextDisabled("door 60x100 (orange), character 40 high (green), ruler 0-100 (yellow)");
}

static void TabHud(PlayState* play)
{
    HudContext* ctx = &play->hud;
    int all = ctx->alpha;
    if (ImGui::SliderInt("Whole HUD alpha", &all, 0, 255))
        ctx->alpha = (u8)all;

    for (int l = 0; l < HUD_MAX_LAYOUTS; l++)
    {
        HudLayout* lay = &ctx->layouts[l];
        if (!lay->loaded)
            continue;
        ImGui::PushID(l);
        if (ImGui::TreeNodeEx(lay->name, ImGuiTreeNodeFlags_DefaultOpen))
        {
            bool vis = lay->visible;
            if (ImGui::Checkbox("Visible", &vis))
                lay->visible = vis;
            int la = lay->alpha;
            if (ImGui::SliderInt("Alpha", &la, 0, 255))
                lay->alpha = (u8)la;
            for (int i = 0; i < lay->count; i++)
            {
                HudItem* it = &lay->elements[i];
                ImGui::PushID(i);
                bool v = it->visible;
                if (ImGui::Checkbox("##v", &v))
                    it->visible = v;
                ImGui::SameLine();
                if (ImGui::TreeNode(it->name))
                {
                    ImGui::DragFloat2("Offset", &it->x, 0.5f);
                    if (it->type != HUD_ITEM_TEXT)
                        ImGui::DragFloat("Scale", &it->scale, 0.01f, 0.01f, 64.0f);
                    else
                    {
                        ImGui::DragFloat("Text size", &it->textScale, 0.02f, 0.1f, 20.0f);
                        ImGui::InputText("Text", it->text, sizeof(it->text));
                    }
                    float col[4] = { it->color.r / 255.0f, it->color.g / 255.0f, it->color.b / 255.0f, it->color.a / 255.0f };
                    if (ImGui::ColorEdit4("Color", col))
                        it->color = nColor{ (u8)(col[0] * 255.0f + 0.5f), (u8)(col[1] * 255.0f + 0.5f), (u8)(col[2] * 255.0f + 0.5f), (u8)(col[3] * 255.0f + 0.5f) };
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
}

/* ------------------------------------------------------------------------- */
/* Play: every member of PlayState (play.h)                                  */
/* ------------------------------------------------------------------------- */

static bool EditColor(const char* label, nColor* c)
{
    float f[4] = { c->r / 255.0f, c->g / 255.0f, c->b / 255.0f, c->a / 255.0f };
    if (!ImGui::ColorEdit4(label, f))
        return false;
    *c = nColor{ (u8)(f[0] * 255.0f + 0.5f), (u8)(f[1] * 255.0f + 0.5f), (u8)(f[2] * 255.0f + 0.5f),
                 (u8)(f[3] * 255.0f + 0.5f) };
    return true;
}

static void ShowButtons(const char* label, u16 b)
{
    static const char* kNames[16] = { "0", "1", "2", "3", "4", "5", "6", "UP", "DOWN", "LEFT", "RIGHT", "11", "12", "13", "14", "15" };
    char text[160];
    int n = snprintf(text, sizeof(text), "%04X ", b);
    for (int i = 0; i < 16 && n < (int)sizeof(text) - 8; i++)
        if (b & (1 << i))
            n += snprintf(text + n, sizeof(text) - n, " %s", kNames[i]);
    ImGui::LabelText(label, "%s", text);
}

static void ShowInputs(const char* label, ControllerInputs* in)
{
    if (ImGui::TreeNode(label))
    {
        ShowButtons("button", in->button);
        ImGui::LabelText("stick", "%d, %d", in->stick_x, in->stick_y);
        ImGui::TreePop();
    }
}

static void TabPlay(PlayState* play)
{
    if (!sLayoutOk)
    {
        ImGui::TextColored(ImVec4(1, 0.4f, 0.3f, 1), "PlayState differs between C (%u bytes) and C++ (%zu bytes).",
                           DevTools_CPlayStateSize(), sizeof(PlayState));
        ImGui::TextWrapped("A header compiles differently in C++, so the fields would be read from the wrong place. "
                           "Find the struct that differs and fix it.");
        return;
    }
    ImGui::TextDisabled("PlayState %p  (%zu bytes)", (void*)play, sizeof(PlayState));

    if (ImGui::TreeNode("game"))
    {
        EditColor("backgroundColor", &play->game.backgroundColor);
        ImGui::DragFloat("updateTimer", &play->game.updateTimer, 0.01f);
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("mainCam"))
    {
        nCamera* c = &play->mainCam;
        ImGui::DragScalar("id", ImGuiDataType_U8, &c->id, 0.2f);
        ImGui::DragFloat3("eye", &c->eye.x, 1.0f);
        ImGui::DragFloat3("at", &c->at.x, 1.0f);
        ImGui::DragFloat3("up", &c->up.x, 0.01f);
        ImGui::DragFloat("fov", &c->fov, 0.2f, 5.0f, 170.0f);
        ImGui::DragFloat("near", &c->near, 0.05f, 0.01f, 1000.0f);
        ImGui::DragFloat("far", &c->far, 50.0f, 10.0f, 1000000.0f);
        // the game's camera modes (tables/camera_table.h)
        const char* modeName = Camera_ModeName(c->mode);
        if (ImGui::BeginCombo("mode", modeName ? modeName : "(not in camera_table.h)"))
        {
            for (int m = 0; m < Camera_ModeCount(); m++)
            {
                if (ImGui::Selectable(Camera_ModeName(m), m == c->mode))
                    c->mode = (u8)m;
            }
            ImGui::EndCombo();
        }
        if (c->target && ActorAlive(play, c->target))
        {
            ImGui::LabelText("target", "%s (%p)", ActorName(c->target->id), (void*)c->target);
            ImGui::SameLine();
            if (ImGui::SmallButton("select"))
                sSel = c->target;
        }
        else
        {
            ImGui::LabelText("target", "%p", (void*)c->target);
        }
        if (sFreeCam)
            ImGui::TextDisabled("Free camera is on: eye/at are the free camera's.");
        ImGui::TreePop();
    }

    ImGui::DragScalar("camId", ImGuiDataType_U8, &play->camId, 0.2f);
    ImGui::LabelText("sceneId", "%u", play->sceneId);

    if (ImGui::TreeNode("scene"))
    {
        ImGui::LabelText("loadedScene", "%p", (void*)play->scene.loadedScene);
        ImGui::LabelText("curHeader", "%u", play->scene.curHeader);
        ImGui::LabelText("curRoom", "%u", play->scene.curRoom);
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("collision"))
    {
        SceneCollision* col = &play->collision;
        if (col->colHeader)
            ImGui::LabelText("colHeader", "%d triangles, %d surfaces", col->colHeader->triangleCount,
                             col->colHeader->surfaceCount);
        else
            ImGui::LabelText("colHeader", "(none)");
        ImGui::LabelText("minBounds", "%.0f %.0f %.0f", col->minBounds.x, col->minBounds.y, col->minBounds.z);
        ImGui::LabelText("maxBounds", "%.0f %.0f %.0f", col->maxBounds.x, col->maxBounds.y, col->maxBounds.z);
        ImGui::LabelText("subdivAmount", "%d %d %d", col->subdivAmount.x, col->subdivAmount.y, col->subdivAmount.z);
        ImGui::LabelText("nodes", "%u / %u", col->nodeCount, col->nodeMax);
        ImGui::DragScalar("debugGroundTests", ImGuiDataType_U8, &col->debugGroundTests, 0.2f);
        ImGui::LabelText("activeDebugCount", "%u", col->activeDebugCount);
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("actorList"))
    {
        ImGui::LabelText("count", "%u / %d", play->actorList.count, MAX_ACTOR_COUNT);
        for (int i = 0; i < play->actorList.count; i++)
        {
            Actor* a = play->actorList.actors[i];
            if (!a)
                continue;
            char label[96];
            snprintf(label, sizeof(label), "[%d] %s##pl%p", i, ActorName(a->id), (void*)a);
            if (ImGui::Selectable(label, a == sSel))
                sSel = a;
        }
        ImGui::TextDisabled("Edit the selected one in the Actors tab.");
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("input"))
    {
        Input* in = &play->input;
        ShowInputs("cur", &in->cur);
        ShowInputs("press", &in->press);
        ShowInputs("rel", &in->rel);
        ShowInputs("prev", &in->prev);
        ImGui::DragScalar("deadzone.analogue", ImGuiDataType_S8, &in->deadzone.analogue, 0.2f);
        ImGui::DragScalar("deadzone.c_stick", ImGuiDataType_S8, &in->deadzone.c_stick, 0.2f);
        ImGui::TreePop();
    }

    ImGui::LabelText("deltaTime", "%.4f  (set each frame; use Speed at the top)", play->deltaTime);
    ImGui::LabelText("fps", "%.1f", play->fps);

    if (ImGui::TreeNode("viewMatrix"))
    {
        for (int r = 0; r < 4; r++)
            ImGui::Text("%9.3f %9.3f %9.3f %9.3f", play->viewMatrix.m[r][0], play->viewMatrix.m[r][1],
                        play->viewMatrix.m[r][2], play->viewMatrix.m[r][3]);
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("lights"))
    {
        LightingContext* l = &play->lights;
        ImGui::ColorEdit3("ambientColor", &l->ambientColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
        ImGui::ColorEdit3("keyColor", &l->keyColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
        ImGui::ColorEdit3("fillColor", &l->fillColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
        for (int i = 0; i < MAX_LIGHTS; i++)
        {
            nLight* L = &l->lights[i];
            char label[32];
            snprintf(label, sizeof(label), "lights[%d]%s", i, L->enabled ? "" : " (off)");
            if (ImGui::TreeNode(label))
            {
                ImGui::Checkbox("enabled", &L->enabled);
                ImGui::DragScalar("type", ImGuiDataType_U8, &L->type, 0.1f);
                ImGui::DragFloat3("position", &L->position.x, 1.0f);
                ImGui::DragFloat("pitch", &L->pitch, 0.5f);
                ImGui::DragFloat("yaw", &L->yaw, 0.5f);
                EditColor("color", &L->color);
                ImGui::DragFloat("intensity", &L->intensity, 0.01f);
                ImGui::DragFloat("range", &L->range, 1.0f);
                ImGui::TreePop();
            }
        }
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("fade"))
    {
        EditColor("color", &play->fade.color);
        ImGui::DragScalar("state", ImGuiDataType_U8, &play->fade.state, 0.1f);
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("cutscene"))
    {
        CutscenePlayer* cs = &play->cutscene;
        static const char* kStates[] = { "NONE", "PLAY", "PAUSE", "SKIP" };
        ImGui::LabelText("cutscene", "%p", (void*)cs->cutscene);
        if (cs->cutscene)
            ImGui::LabelText("length", "%d frames, %u cam points, %d cmds", cs->cutscene->frameDuration,
                             cs->cutscene->camPointsCount, cs->cutscene->cmdCount);
        ImGui::DragFloat("frame", &cs->frame, 0.5f);
        ImGui::LabelText("state", "%s", cs->state < CUTSCENE_STATE_MAX ? kStates[cs->state] : "?");
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("message"))
    {
        MessageContext* m = &play->message;
        ImGui::LabelText("textId", "0x%04X", m->textId);
        ImGui::LabelText("state", "%d", m->state);
        ImGui::LabelText("cursor", "%d (page from %d)", m->cursorOffset, m->pageStartOffset);
        ImGui::DragScalar("textSpeed", ImGuiDataType_U8, &m->textSpeed, 0.1f);
        ImGui::LabelText("choice", "%s %u", m->hasChoice ? "yes" : "no", m->choiceIndex);
        static int openId = 1;
        ImGui::SetNextItemWidth(100);
        ImGui::InputInt("##msgId", &openId, 1, 16, ImGuiInputTextFlags_CharsHexadecimal);
        ImGui::SameLine();
        if (ImGui::Button("Message_Open"))
            Message_Open(play, (u16)openId);
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("hud"))
    {
        ImGui::TextDisabled("See the HUD tab.");
        ImGui::LabelText("alpha", "%u", play->hud.alpha);
        ImGui::TreePop();
    }
}

/* ---- Audio: pick a song from the music table, Play / Stop ---------------- */
static void TabAudio(void)
{
    static int sSel = -1;
    int count = Music_Count();
    const char* cur = Music_Current();
    if (sSel < 0 || sSel >= count)
        sSel = cur ? Music_Find(cur) : 0;
    if (count == 0)
    {
        ImGui::TextDisabled("No songs: the editor's Tools > Music (Import...).");
        return;
    }

    ImGui::Text("Playing: %s", cur ? (Music_Title(Music_Find(cur)) ? Music_Title(Music_Find(cur)) : cur) : "-");
    if (ImGui::BeginListBox("##songs", ImVec2(-FLT_MIN, 12 * ImGui::GetTextLineHeightWithSpacing())))
    {
        for (int i = 0; i < count; i++)
        {
            const char* title = Music_Title(i) ? Music_Title(i) : Music_File(i);
            bool playing = cur && strcmp(cur, Music_File(i)) == 0;
            char label[96];
            snprintf(label, sizeof(label), "%s%s", playing ? "> " : "  ", title);
            if (ImGui::Selectable(label, i == sSel, ImGuiSelectableFlags_AllowDoubleClick))
            {
                sSel = i;
                if (ImGui::IsMouseDoubleClicked(0))
                    Music_Restart(Music_File(i));
            }
            if (i == sSel && ImGui::IsWindowAppearing())
                ImGui::SetScrollHereY();
        }
        ImGui::EndListBox();
    }
    if (ImGui::Button("Play", ImVec2(80, 0)))
        Music_Restart(Music_File(sSel));
    ImGui::SameLine();
    if (ImGui::Button("Stop", ImVec2(80, 0)))
        Music_Stop(0);
    ImGui::SameLine();
    ImGui::TextDisabled("(double click: play)");

    AudioStats st;
    Audio_GetStats(&st);
    if (st.streamUnderruns)
        ImGui::TextColored(ImVec4(1, 0.5f, 0, 1), "the song's reading fell behind: %u frames of silence", st.streamUnderruns);
    if (!st.output && st.outputError[0])
        ImGui::TextColored(ImVec4(1, 0.3f, 0.3f, 1), "no sound: %s", st.outputError);
}

extern "C" void DevTools_DrawUI(PlayState* play)
{
    rlImGuiBegin();

    if (sOpen)
    {
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(430, 620), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Dev Tools  (F1)", &sOpen))
        {
            if (ImGui::Button(sPaused ? "Run (F2)" : "Pause (F2)"))
                sPaused = !sPaused;
            ImGui::SameLine();
            ImGui::BeginDisabled(!sPaused);
            if (ImGui::Button("Step (F3)"))
                sStep = true;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::Text("%d fps", GetFPS());
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90);
            ImGui::DragFloat("Speed", &sTimeScale, 0.01f, 0.0f, 8.0f, "%.2fx");
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
                sTimeScale = 1.0f;

            if (ImGui::BeginTabBar("tabs"))
            {
                if (ImGui::BeginTabItem("Actors"))
                {
                    TabActors(play);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Camera"))
                {
                    TabCamera(play);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("View"))
                {
                    TabView(play);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("HUD"))
                {
                    TabHud(play);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Play"))
                {
                    TabPlay(play);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Save"))
                {
                    TabSave(play);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Cutscenes"))
                {
                    TabCutscenes(play);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Audio"))
                {
                    TabAudio();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
        }
        ImGui::End();
    }
    else if (sPaused)
    {
        ImGui::GetForegroundDrawList()->AddText(ImVec2(12, 12), IM_COL32(255, 220, 60, 255), "PAUSED (F2)");
    }

    rlImGuiEnd();
}
