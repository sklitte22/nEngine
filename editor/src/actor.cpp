#include "editor_rooms.hpp"
#include <algorithm>
#include "editor_status.hpp"
#include "editor_templates.hpp"
#include "editor_material.hpp"
#include "editor_selection.hpp"
#include "editor_inspector.hpp"
#include <cstdio>
#include <cstring>
#include "gfx.h"

#define this _this
extern "C"
{
#include "matrix.h"
#include "object.h"
#include "actor.h"
#include "play.h"
}
#undef this

void Editor_RespawnActor(Inspector* inspector, int index)
{
    if (inspector == NULL ||
        inspector->editorPlayState == NULL ||
        index < 0 ||
        index >= inspector->actorInfo.count)
    {
        return;
    }

    EngineActorSpawn* spawn =
        &inspector->actorInfo.actorSpawn[index];

    PlayState* play = inspector->editorPlayState;

    Actor* oldActor = inspector->runtimeActors[index];

    if (oldActor != NULL)
    {
        Actor_Destroy(play, oldActor);
        inspector->runtimeActors[index] = NULL;
    }

    ActorEntry* entry =
        &gActorTable[spawn->actorId];

    ActorProfile* profile = entry->profile;

    if (profile == NULL)
    {
        TraceLog(LOG_ERROR,
                 "Actor %d has no ActorProfile",
                 spawn->actorId);
        return;
    }

    // load the object the profile needs (OBJECT_NONE: no model)
    Object_Load(profile->objectId);

    if (profile->objectId != OBJECT_NONE && Object_set(profile->objectId) == NULL)
    {
        bool known = profile->objectId >= 0 && profile->objectId < OBJECT_ID_MAX;
        Status_Set(STATUS_WARNING, std::string("Actor ") + (entry->name ? entry->name : "?") +
                                       " is not shown: its object " +
                                       (known ? gObjectTable[profile->objectId].name : "?") +
                                       " could not be loaded (assets/" +
                                       (known ? gObjectTable[profile->objectId].filepath : "?") +
                                       "). Export its model, or use OBJECT_NONE.");
        return;
    }

    Vec3f pos = {
        spawn->pos.x,
        spawn->pos.y,
        spawn->pos.z
    };

    const float degreesToAngle = 32768.0f / 180.0f;

    Actor* actor = Actor_Spawn(
        play,
        (s16)spawn->actorId,
        &pos,
        (s16)(spawn->rot.x * degreesToAngle),
        (s16)(spawn->rot.y * -degreesToAngle), // as the editor shows it (export.cpp)
        (s16)(spawn->rot.z * degreesToAngle),
        spawn->param[0],
        spawn->param[1]);

    inspector->runtimeActors[index] = actor;

    if (actor != NULL)
    {
        actor->scale = (Vec3f){
            spawn->scale.x,
            spawn->scale.y,
            spawn->scale.z
        };
    }
}

void Editor_SpawnActors(Inspector* inspector)
{
    PlayState* play = inspector->editorPlayState;

    play->actorList.count = 0;

    for (int i = 0; i < inspector->actorInfo.count; i++)
    {
        EngineActorSpawn* spawn =
            &inspector->actorInfo.actorSpawn[i];

        ActorProfile* profile = gActorTable[spawn->actorId].profile;

        if (profile != NULL)
        {
            Object_Load(profile->objectId);
        }

        Vec3f pos = {
            spawn->pos.x,
            spawn->pos.y,
            spawn->pos.z
        };

        const float degreesToAngle = 32768.0f / 180.0f;

        Actor* actor = Actor_Spawn(
            play,
            spawn->actorId,
            &pos,
            (s16)(spawn->rot.x * degreesToAngle),
            (s16)(spawn->rot.y * -degreesToAngle), // as the editor shows it (export.cpp)
            (s16)(spawn->rot.z * degreesToAngle),
            spawn->param[0],
            spawn->param[1]);

        inspector->runtimeActors[i] = actor;

        if (actor != NULL)
        {
            actor->scale = (Vec3f){
                spawn->scale.x,
                spawn->scale.y,
                spawn->scale.z
            };
        }
    }
}

void Engine_ActorSpawn(Inspector* inspector)
{
    int slots = (int)(sizeof(inspector->actorInfo.actorSpawn) / sizeof(inspector->actorInfo.actorSpawn[0]));
    if (inspector->actorInfo.count < slots) // (MAX_ACTOR is the game's 1024: the scene has 512)
    {
        int i = inspector->actorInfo.count;
        EngineActorSpawn* actor = &inspector->actorInfo.actorSpawn[i];
        actor->room = ROOM_AUTO; // the room it stands in (rooms.cpp)
        actor->pos = (Vector3){ 0, 0, 0 };
        actor->rot = (Vector3){ 0, 0, 0 };
        actor->scale = (Vector3){ 1, 1, 1 };
        actor->selectedMode = 0;
        actor->visibleInAllHeaders = true;
        inspector->actorInfo.count++;

        Select_Register(inspector,
                        SELECTION_ACTOR,
                        i,
                        (Vector3*)&actor->pos,
                        (Vector3*)&actor->rot,
                        (Vector3*)&actor->scale,
                        10.0f,
                        &actor->selectedMode);
    }
}

/* The actor's named params: one widget each, packed into param[0]/param[1].
 * Saved with the scene (they are the params); the actor is respawned after an edit. */
/* How full PARAM_1 and PARAM_2 are: 32 cells each, a colour per prop
 * (hover a cell for its prop). Props that do not fit are counted in red. */
static void DrawParamBoxes(const ActorProfile* profile)
{
    static const ImU32 kColors[] = {
        IM_COL32(86, 156, 214, 255), IM_COL32(220, 160, 80, 255), IM_COL32(120, 200, 120, 255),
        IM_COL32(200, 110, 190, 255), IM_COL32(90, 200, 200, 255), IM_COL32(220, 210, 100, 255),
    };
    const int kColorCount = (int)(sizeof(kColors) / sizeof(kColors[0]));

    for (int box = 0; box < 2; box++)
    {
        int owner[32];
        for (int b = 0; b < 32; b++)
            owner[b] = -1;
        int used = 0, missing = 0, count = 0;
        for (u32 i = 0; i < profile->propCount; i++)
        {
            if (profile->props[i].param != box)
                continue;
            count++;
            u8 shift = 0, bits = 0;
            if (ActorProp_Layout(profile, i, &shift, &bits))
            {
                for (int b = shift; b < shift + bits && b < 32; b++)
                    owner[b] = (int)i;
                used += bits;
            }
            else
            {
                u32 steps = ActorProp_Steps(&profile->props[i]);
                int need = 0;
                while (need < 32 && ((u64)1 << need) < steps)
                    need++;
                missing += need;
            }
        }

        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("PARAM_%d", box + 1);
        ImGui::SameLine(70.0f);

        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        float textW = 120.0f;
        float w = std::max(64.0f, ImGui::GetContentRegionAvail().x - textW);
        float h = ImGui::GetFrameHeight() * 0.6f;
        p0.y += (ImGui::GetFrameHeight() - h) * 0.5f;
        float cell = w / 32.0f;
        ImGui::InvisibleButton("##paramBox", ImVec2(w, ImGui::GetFrameHeight()));
        bool hovered = ImGui::IsItemHovered();
        int hoverBit = hovered ? (int)((ImGui::GetIO().MousePos.x - p0.x) / cell) : -1;

        for (int b = 0; b < 32; b++)
        {
            ImVec2 a(p0.x + b * cell, p0.y);
            ImVec2 c(p0.x + (b + 1) * cell - 1.0f, p0.y + h);
            ImU32 col = owner[b] >= 0 ? kColors[owner[b] % kColorCount] : IM_COL32(60, 60, 66, 255);
            if (owner[b] >= 0 && hoverBit >= 0 && hoverBit < 32 && owner[hoverBit] == owner[b])
                col = IM_COL32(255, 255, 255, 255);
            dl->AddRectFilled(a, c, col);
        }

        if (hovered)
        {
            if (hoverBit >= 0 && hoverBit < 32 && owner[hoverBit] >= 0)
            {
                const ActorProp* prop = &profile->props[owner[hoverBit]];
                u8 shift = 0, bits = 0;
                ActorProp_Layout(profile, (u32)owner[hoverBit], &shift, &bits);
                ImGui::SetTooltip("%s: %d bits (%u values)", prop->name, bits, ActorProp_Steps(prop));
            }
            else
            {
                ImGui::SetTooltip("free (%d of 32 bits)", 32 - used);
            }
        }

        ImGui::SameLine();
        if (missing > 0)
            ImGui::TextColored(ImVec4(1, 0.4f, 0.3f, 1), "%d/32, %d more needed", used, missing);
        else if (count == 0)
            ImGui::TextDisabled("empty");
        else
            ImGui::TextDisabled("%d/32 bits", used);
    }
}

static void DrawActorProps(Inspector* inspector, int index, const ActorProfile* profile, u32 param[2])
{
    ImGui::SeparatorText("Properties");
    DrawParamBoxes(profile);
    bool respawn = false;
    for (u32 i = 0; i < profile->propCount; i++)
    {
        const ActorProp* prop = &profile->props[i];
        u8 shift = 0, bits = 0;
        bool fits = ActorProp_Layout(profile, i, &shift, &bits);
        f32 value = ActorProp_Read(profile, i, param);
        bool changed = false;
        ImGui::PushID((int)i);
        if (!fits)
            ImGui::BeginDisabled();
        switch (prop->type)
        {
            case ACTOR_PROP_TYPE_BOOL:
            {
                bool b = value != 0.0f;
                if (ImGui::Checkbox(prop->name, &b))
                {
                    value = b ? 1.0f : 0.0f;
                    changed = true;
                    respawn = true;
                }
                break;
            }
            case ACTOR_PROP_TYPE_ENUM:
            {
                // "Red|Green|Blue" -> "Red\0Green\0Blue\0\0" for ImGui::Combo
                char items[512];
                size_t n = 0;
                const char* src = prop->options ? prop->options : "";
                for (; *src && n < sizeof(items) - 2; src++)
                    items[n++] = (*src == '|') ? '\0' : *src;
                items[n++] = '\0';
                items[n] = '\0';
                int cur = (int)value;
                if (ImGui::Combo(prop->name, &cur, items))
                {
                    value = (f32)cur;
                    changed = true;
                    respawn = true;
                }
                break;
            }
            case ACTOR_PROP_TYPE_INT:
            {
                int v = (int)(value < 0 ? value - 0.5f : value + 0.5f);
                if (ImGui::DragInt(prop->name, &v, 0.2f, (int)prop->min, (int)prop->max))
                {
                    value = (f32)v;
                    changed = true;
                }
                break;
            }
            case ACTOR_PROP_TYPE_FLOAT:
                if (ImGui::DragFloat(prop->name, &value, prop->step * 0.5f, prop->min, prop->max, "%.2f"))
                    changed = true;
                break;
            default:
                break;
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
            respawn = true;
        if (!fits)
        {
            ImGui::EndDisabled();
            ImGui::TextColored(ImVec4(1, 0.4f, 0.3f, 1), "PARAM_%d is full: \"%s\" does not fit (always %g). Use PARAM_%d or a smaller range.",
                               prop->param + 1, prop->name, prop->def, prop->param == 0 ? 2 : 1);
        }
        if (changed)
            ActorProp_Write(profile, i, param, value);
        ImGui::PopID();
    }

    if (ImGui::Button("Defaults"))
    {
        ActorProp_SetDefaults(profile, param);
        respawn = true;
    }
    if (respawn)
        Editor_RespawnActor(inspector, index);
}

void Selected_CurrentActor(Inspector* inspector)
{
    SelectableRef* currentSelection =
        Select_GetSelectedRef(inspector);

    if (currentSelection == NULL)
        return;

    EngineActorSpawn* actor =
        &inspector->actorInfo.actorSpawn[currentSelection->index];

    ImGui::Text(
        "Actor (Index: %d)",
        currentSelection->index);

    ImGui::Separator();

    ImGui::InputText(
        "Name",
        currentSelection->name,
        sizeof(currentSelection->name));

    if (ImGui::Button("Open Actor Code"))
        ActorCode_Open(actor->actorId);
    ImGui::SameLine();
    if (ImGui::Button("Save as Template..."))
        Templates_BeginSave(inspector, SELECTION_ACTOR, currentSelection->index);

    ImGui::InputInt("CamId", &actor->camId);

    int selectedActor = actor->actorId;

    if (ImGui::Combo(
            "Actor Type",
            &selectedActor,
            actorNames,
            ACTOR_ID_MAX))
    {
        actor->actorId = (ActorId)selectedActor;
        // a new type: its named params start at their defaults
        ActorProp_SetDefaults(gActorTable[actor->actorId].profile, actor->param);

        Editor_RespawnActor(
            inspector,
            currentSelection->index);
    }

    Rooms_DrawActorRoom(inspector, currentSelection->index);

    // named params (ACTOR_PROPS in the actor's profile), packed into the two params
    const ActorProfile* profile = gActorTable[actor->actorId].profile;
    bool hasProps = profile != NULL && profile->props != NULL && profile->propCount > 0;
    if (hasProps)
        DrawActorProps(inspector, currentSelection->index, profile, actor->param);

    // the two params, as hex: what the actor's code reads (param[0], param[1])
    bool showRaw = !hasProps || ImGui::TreeNode("Raw params (hex)");
    for (int p = 0; showRaw && p < 2; p++)
    {
        static char sBuf[2][20];
        static int sBufActor[2] = { -1, -1 };
        static bool sActive[2] = { false, false }; // typing in it (last frame)
        char label[16];
        snprintf(label, sizeof(label), "Param %d", p);
        bool editing = sActive[p] && sBufActor[p] == currentSelection->index;
        if (!editing)
        {
            snprintf(sBuf[p], sizeof(sBuf[p]), "0x%04X", actor->param[p]);
            sBufActor[p] = currentSelection->index;
        }
        if (ImGui::InputText(label, sBuf[p], sizeof(sBuf[p]), ImGuiInputTextFlags_AutoSelectAll))
        {
            char* end = NULL;
            unsigned long v = strtoul(sBuf[p], &end, 16); // "0x1F", "1f": hex either way
            if (end != sBuf[p])
                actor->param[p] = (u32)v;
        }
        sActive[p] = ImGui::IsItemActive();
        if (ImGui::IsItemDeactivatedAfterEdit())
            Editor_RespawnActor(inspector, currentSelection->index); // the look may depend on them
        ImGui::SetItemTooltip("Hex, like 0x0000. The actor reads it as it likes.");
    }
    if (hasProps && showRaw)
        ImGui::TreePop();

    int previewObject = ActorPreview_ObjectId(actor->actorId);
    if (previewObject >= 0 && previewObject < OBJECT_ID_MAX)
    {
        if (ImGui::Button("Edit materials"))
        {
            MaterialEditor_OpenObject(previewObject);
        }
    }

    ActorPreview_DrawInspector(actor->actorId);

    ImGui::Separator();

    ImGui::Text("Synlighet i Headers (1-16):");

    ImGui::Checkbox(
        "Show in All Headers",
        &actor->visibleInAllHeaders);

    if (!actor->visibleInAllHeaders)
    {
        for (int h = 0; h < 16; h++)
        {
            char label[32];
            snprintf(label, sizeof(label), "H%d", h + 1);

            ImGui::Checkbox(
                label,
                &actor->visibleInHeader[h]);

            if (h % 4 != 3 && h < 15)
                ImGui::SameLine();
        }
    }
}

void Actor_Init(Inspector* inspector)
{
}

void Actor_DrawEditor(Inspector* inspector)
{
    if (inspector == NULL)
    {
        return;
    }

    for (int i = 0; i < inspector->actorInfo.count; i++)
    {
        EngineActorSpawn* actor = &inspector->actorInfo.actorSpawn[i];
        int idx = actor->objectIdx;

        // bounded by the object table itself
        if (idx < 0 || idx >= OBJECT_ID_MAX)
        {
            continue;
        }

        // load the object if it is not loaded yet
        nObject* obj = Object_set(idx);

        if (obj == NULL)
        {
            Object_Load(idx);
            obj = Object_set(idx);
        }

        if (obj == NULL)
        {
            printf("Actor %d: object %d could not be loaded\n", i, idx);
            continue;
        }

        Vector3 aPos = actor->pos;
        Vector3 aRot = actor->rot;
        Vector3 aScale = actor->scale;

        const float degreesToAngle = 32768.0f / 180.0f;

        Platform_SetMtx(
            (Vec3f){ aPos.x, aPos.y, aPos.z },
            (Vec3s){
                (s16)(aRot.x * degreesToAngle),
                (s16)(aRot.y * degreesToAngle),
                (s16)(aRot.z * degreesToAngle) },
            (Vec3f){ aScale.x, aScale.y, aScale.z });

        if (obj->nmb == NULL)
        {
            printf("Actor %d: object %d has no NMB\n", i, idx);
            continue;
        }

        for (int n = 0; n < obj->nmbCount; n++)
        {
            Nmb* nmb = obj->nmb[n];

            if (nmb == NULL)
            {
                continue;
            }

            for (int m = 0; m < nmb->meshCount; m++)
            {
                nMesh* mesh = nmb->mesh[m];

                if (mesh == NULL)
                {
                    continue;
                }

                Mesh_Draw(mesh);
            }
        }
    }
}

nObject* LoadNOBJContainer(const char* filepath, int* outObjectCount)
{
    FILE* file = fopen(filepath, "rb");

    if (!file)
    {
        TraceLog(LOG_ERROR, "Could not open .nobj container: %s", filepath);
        *outObjectCount = 0;
        return NULL;
    }

    uint32_t magic, asset_count;
    fread(&magic, sizeof(uint32_t), 1, file);
    fread(&asset_count, sizeof(uint32_t), 1, file);

    if (magic != 0x4A424F4E) // "NOBJ"
    {
        TraceLog(LOG_ERROR, "Ugyldig .nobj-magisk kode: %s", filepath);
        fclose(file);
        *outObjectCount = 0;
        return NULL;
    }

    typedef struct
    {
        char name[64];
        uint32_t offset;
        uint32_t size;
    } NOBJEntry;

    NOBJEntry* entries = (NOBJEntry*)MemAlloc(asset_count * sizeof(NOBJEntry));
    for (u32 i = 0; i < asset_count; i++)
    {
        fread(entries[i].name, 1, 64, file);
        fread(&entries[i].offset, sizeof(uint32_t), 1, file);
        fread(&entries[i].size, sizeof(uint32_t), 1, file);
    }

    // one nObject owns all the NMBs in the container
    nObject* objArray = (nObject*)MemAlloc(sizeof(nObject));
    objArray[0] = (nObject){ 0 };

    snprintf(objArray[0].name, sizeof(objArray[0].name), "%s", GetFileNameWithoutExt(filepath));

    objArray[0].nmbCount = (int)asset_count;
    objArray[0].nmb = (Nmb**)MemAlloc(objArray[0].nmbCount * sizeof(Nmb*));

    for (u32 i = 0; i < asset_count; i++)
    {
        fseek(file, entries[i].offset, SEEK_SET);
        objArray[0].nmb[i] = loadfile(file);
    }

    *outObjectCount = 1;
    MemFree(entries);
    fclose(file);

    return objArray;
}

void ScanObjectFolder(Inspector* inspector)
{
    FilePathList files = LoadDirectoryFiles(Engine_GetAssetPath("objects"));
    inspector->availableObjectCount = 0;

    for (unsigned int i = 0; i < files.count; i++)
    {
        if (DirectoryExists(files.paths[i]))
        {
            FilePathList subFiles = LoadDirectoryFiles(files.paths[i]);
            for (unsigned int j = 0; j < subFiles.count; j++)
            {
                if (IsFileExtension(subFiles.paths[j], ".nobj"))
                {
                    int loadedObjectCount = 0;
                    nObject* loadedObjects = LoadNOBJContainer(subFiles.paths[j], &loadedObjectCount);

                    if (loadedObjects)
                    {
                        for (int k = 0; k < loadedObjectCount; k++)
                        {
                            if (inspector->availableObjectCount < 256)
                            {
                                int idx = inspector->availableObjectCount;
                                inspector->availableObjects[idx] = loadedObjects[k];

                                int count = inspector->availableObjects[idx].nmbCount;

                                for (int n = 0; n < count; n++)
                                {
                                    if (inspector->availableObjects[idx].nmb[n] != NULL)
                                    {
                                        Nmb_UploadToGPU(inspector->availableObjects[idx].nmb[n]);
                                    }
                                }

                                inspector->availableObjectCount++;
                            }
                        }
                        MemFree(loadedObjects);
                    }
                }
            }
            UnloadDirectoryFiles(subFiles);
        }
    }
    UnloadDirectoryFiles(files);
}
/* Removes actor `index`: its live instance, and shifts the ones after it down. */
void Engine_ActorDelete(Inspector* inspector, int index)
{
    ActorInfo* info = &inspector->actorInfo;
    if (index < 0 || index >= info->count)
        return;

    if (inspector->runtimeActors[index] != NULL && inspector->editorPlayState != NULL)
    {
        Actor_Destroy(inspector->editorPlayState, inspector->runtimeActors[index]);
    }

    int after = info->count - index - 1;
    if (after > 0)
    {
        memmove(&info->actorSpawn[index], &info->actorSpawn[index + 1], sizeof(info->actorSpawn[0]) * (size_t)after);
        memmove(&inspector->runtimeActors[index], &inspector->runtimeActors[index + 1], sizeof(Actor*) * (size_t)after);
    }
    info->count--;
    memset(&info->actorSpawn[info->count], 0, sizeof(info->actorSpawn[0]));
    inspector->runtimeActors[info->count] = NULL;
}
