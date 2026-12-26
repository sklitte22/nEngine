#include "editor_input.hpp"
#include "editor_sound.hpp"
#include "editor_undo.hpp"
#include "editor_atlas.hpp"
#include "editor_hud.hpp"
#include "editor_inspector.hpp"
#include "editor_light.hpp"
#include "imgui.h"

#include <cstdio>
#include <cstring>
#include <vector>

enum UndoKind
{
    UNDO_DELETE,
    UNDO_MOVE,
    UNDO_CREATE, // the reverse of a delete: undo deletes, redo puts it back
};

struct UndoEntry
{
    UndoKind kind;
    SelectionType type;
    int index;
    char label[96];

    // UNDO_DELETE: everything needed to put the object back where it was.
    int selPos;               // its place in the Scene Objects list
    SelectableRef ref;        // name and radius
    EngineActorSpawn actor;
    EngineLight light;
    Cam cam;
    std::vector<int> camUsers; // actors whose CamId pointed at the deleted camera

    // UNDO_MOVE
    Vector3 from;
    Vector3 to;
};

static const size_t kMaxUndo = 100;
static std::vector<UndoEntry> sUndo;
static std::vector<UndoEntry> sRedo;
static const void* sHistoryMap = nullptr; // the map the history belongs to
static bool sReplaying = false;           // redo is deleting: do not record again

static void PushUndo(const UndoEntry& e, bool clearRedo)
{
    sUndo.push_back(e);
    if (sUndo.size() > kMaxUndo)
        sUndo.erase(sUndo.begin());
    if (clearRedo)
        sRedo.clear();
}

static const char* TypeName(SelectionType type)
{
    switch (type)
    {
        case SELECTION_ACTOR: return "actor";
        case SELECTION_LIGHT: return "light";
        case SELECTION_CAMERA: return "camera";
        default: return "object";
    }
}

static SelectableRef* FindRef(Inspector* inspector, SelectionType type, int index)
{
    for (int i = 0; i < inspector->selectableCount; i++)
        if (inspector->selectables[i].type == type && inspector->selectables[i].index == index)
            return &inspector->selectables[i];
    return nullptr;
}

static void RecordWhole(Inspector* inspector, SelectionType type, int index, UndoKind kind);

void Undo_RecordDelete(Inspector* inspector, SelectionType type, int index)
{
    RecordWhole(inspector, type, index, UNDO_DELETE);
}

void Undo_RecordCreate(Inspector* inspector, SelectionType type, int index)
{
    RecordWhole(inspector, type, index, UNDO_CREATE);
}

/* everything needed to put the object back (a delete) or take it away again (a create) */
static void RecordWhole(Inspector* inspector, SelectionType type, int index, UndoKind kind)
{
    if (sReplaying)
        return;

    UndoEntry e = {};
    e.kind = kind;
    e.type = type;
    e.index = index;
    e.selPos = inspector->selectableCount;

    for (int i = 0; i < inspector->selectableCount; i++)
    {
        if (inspector->selectables[i].type == type && inspector->selectables[i].index == index)
        {
            e.selPos = i;
            e.ref = inspector->selectables[i];
            break;
        }
    }

    switch (type)
    {
        case SELECTION_ACTOR:
            e.actor = inspector->actorInfo.actorSpawn[index];
            break;
        case SELECTION_LIGHT:
            e.light = inspector->lightInfo.lights[index];
            break;
        case SELECTION_CAMERA:
            e.cam = inspector->camCtx.camera[index];
            for (int a = 0; a < inspector->actorInfo.count; a++)
                if (inspector->actorInfo.actorSpawn[a].camId == index)
                    e.camUsers.push_back(a);
            break;
        default:
            return;
    }

    snprintf(e.label, sizeof(e.label), "%s %s", kind == UNDO_CREATE ? "Place" : "Delete",
             e.ref.name[0] ? e.ref.name : TypeName(type));
    PushUndo(e, true);
    sHistoryMap = inspector->currentMap;
}

void Undo_RecordMove(SelectionType type, int index, Vector3 from, Vector3 to)
{
    if (from.x == to.x && from.y == to.y && from.z == to.z)
        return;

    UndoEntry e = {};
    e.kind = UNDO_MOVE;
    e.type = type;
    e.index = index;
    e.from = from;
    e.to = to;
    snprintf(e.label, sizeof(e.label), "Move %s %d", TypeName(type), index);
    PushUndo(e, true);
}

/* Puts a deleted object back at its old index (the reverse of Select_DeleteObject). */
static bool RestoreDeleted(Inspector* inspector, const UndoEntry& e)
{
    int i = e.index;
    switch (e.type)
    {
        case SELECTION_ACTOR:
        {
            ActorInfo* info = &inspector->actorInfo;
            const int maxActors = (int)(sizeof(info->actorSpawn) / sizeof(info->actorSpawn[0]));
            if (info->count >= maxActors || i > info->count)
                return false;
            int after = info->count - i;
            if (after > 0)
            {
                memmove(&info->actorSpawn[i + 1], &info->actorSpawn[i], sizeof(info->actorSpawn[0]) * (size_t)after);
                memmove(&inspector->runtimeActors[i + 1], &inspector->runtimeActors[i], sizeof(inspector->runtimeActors[0]) * (size_t)after);
            }
            info->actorSpawn[i] = e.actor;
            inspector->runtimeActors[i] = nullptr;
            info->count++;
            break;
        }
        case SELECTION_LIGHT:
        {
            EngineLightInfo* info = &inspector->lightInfo;
            if (info->count >= MAX_LIGHT || i > info->count)
                return false;
            int after = info->count - i;
            if (after > 0)
                memmove(&info->lights[i + 1], &info->lights[i], sizeof(info->lights[0]) * (size_t)after);
            info->lights[i] = e.light;
            info->count++;
            break;
        }
        case SELECTION_CAMERA:
        {
            CameraCtx* ctx = &inspector->camCtx;
            const int maxCams = (int)(sizeof(ctx->camera) / sizeof(ctx->camera[0]));
            if (ctx->camCount >= maxCams || i > ctx->camCount)
                return false;
            int after = ctx->camCount - i;
            if (after > 0)
                memmove(&ctx->camera[i + 1], &ctx->camera[i], sizeof(ctx->camera[0]) * (size_t)after);
            ctx->camera[i] = e.cam;
            ctx->camCount++;

            // CamIds: the reverse of Engine_CameraDelete.
            for (int a = 0; a < inspector->actorInfo.count; a++)
            {
                int* camId = &inspector->actorInfo.actorSpawn[a].camId;
                if (*camId >= i)
                    (*camId)++;
            }
            for (int a : e.camUsers)
                if (a < inspector->actorInfo.count)
                    inspector->actorInfo.actorSpawn[a].camId = i;
            break;
        }
        default:
            return false;
    }

    Select_InsertRestored(inspector, e.selPos, e.ref);

    if (e.type == SELECTION_ACTOR)
        Editor_RespawnActor(inspector, i); // its live instance in the viewport

    gSelected = (EditorSelection){ e.type, i };
    return true;
}

static void SetPosition(Inspector* inspector, const UndoEntry& e, Vector3 pos)
{
    SelectableRef* ref = FindRef(inspector, e.type, e.index);
    if (ref && ref->posPtr)
    {
        *ref->posPtr = pos;
        gSelected = (EditorSelection){ e.type, e.index };
    }
}

void Undo_Undo(Inspector* inspector)
{
    if (sUndo.empty())
        return;

    UndoEntry e = sUndo.back();
    sUndo.pop_back();

    if (e.kind == UNDO_DELETE)
    {
        if (!RestoreDeleted(inspector, e))
            return; // full: keep nothing on either stack
    }
    else if (e.kind == UNDO_CREATE)
    {
        sReplaying = true;
        Select_DeleteObject(inspector, e.type, e.index);
        sReplaying = false;
    }
    else
    {
        SetPosition(inspector, e, e.from);
    }

    inspector->dragActorMode = false;
    sRedo.push_back(e);
}

void Undo_Redo(Inspector* inspector)
{
    if (sRedo.empty())
        return;

    UndoEntry e = sRedo.back();
    sRedo.pop_back();

    if (e.kind == UNDO_DELETE)
    {
        sReplaying = true;
        Select_DeleteObject(inspector, e.type, e.index);
        sReplaying = false;
    }
    else if (e.kind == UNDO_CREATE)
    {
        if (!RestoreDeleted(inspector, e))
            return;
    }
    else
    {
        SetPosition(inspector, e, e.to);
    }

    inspector->dragActorMode = false;
    PushUndo(e, false);
}

bool Undo_CanUndo(void) { return !sUndo.empty(); }
bool Undo_CanRedo(void) { return !sRedo.empty(); }
const char* Undo_UndoLabel(void) { return sUndo.empty() ? "" : sUndo.back().label; }
const char* Undo_RedoLabel(void) { return sRedo.empty() ? "" : sRedo.back().label; }

void Undo_Clear(void)
{
    sUndo.clear();
    sRedo.clear();
}

void Undo_Update(Inspector* inspector)
{
    // The history points at indices in one map's lists: a new map starts empty.
    if (inspector->currentMap != sHistoryMap)
    {
        Undo_Clear();
        sHistoryMap = inspector->currentMap;
    }

    // Text fields have their own undo.
    if (ImGui::GetIO().WantTextInput)
        return;

    if (SoundEditor_WantsKeys())
        return; // the Sound Editor has its own undo
    if (InputEditor_WantsKeys())
        return; // the Input window is listening for a key
    if (AtlasEditor_WantsKeys())
        return; // the Atlas Editor has its own undo
    if (HudEditor_WantsKeys())
        return; // the HUD Editor has its own undo

    bool cmd = IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER) ||
               IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    if (!cmd)
        return;

    if (IsKeyPressed(KEY_Z))
    {
        if (shift)
            Undo_Redo(inspector);
        else
            Undo_Undo(inspector);
    }
    else if (IsKeyPressed(KEY_Y))
    {
        Undo_Redo(inspector);
    }
}
