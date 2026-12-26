/* Editor preview of actors: draws an actor from its model instead of running
 * its draw code. Set per actor type (every EnFlame looks the same), saved in
 * the game's actor_preview.json (the game folder, beside project.json):
 *
 *   { "EnFlame": { "mode": "model", "object": "", "nmb": "", "hidden": ["nmb/mesh", ...] } }
 *
 *   mode:   "model" (default), "code" (the actor's own draw function) or "marker"
 *   object: object name from the object table ("" = the object of the ActorProfile)
 *   nmb:    the model in the .nobj to show ("" = all of them)
 *   hidden: meshes that are not drawn in the editor ("<nmb name>/<mesh name>")
 *
 * Only the editor reads this; the game always runs the draw code. */

#include "editor_inspector.hpp"
#include "editor_scene.hpp"
#include "editor_material.hpp"
#include "imgui.h"
#include <nlohmann/json.hpp>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>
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

enum
{
    PREVIEW_MODEL = 0,
    PREVIEW_CODE = 1,
    PREVIEW_MARKER = 2
};

struct ActorPreview
{
    int mode = PREVIEW_MODEL;
    std::string object; // "" = profile object
    std::string nmb;    // "" = all
    std::set<std::string> hidden;
};

static const std::string kPreviewFile = std::string(NENGINE_GAME_DIR) + "/actor_preview.json";
static const char* kOldPreviewFile = "actor_preview.json"; // where it was: the editor folder (read once)
static std::map<std::string, ActorPreview> sPreview; // by actor name
static bool sLoaded = false;

static const char* ActorName(int actorId)
{
    if (actorId < 0 || actorId >= ACTOR_ID_MAX)
        return "";
    return actorNames[actorId];
}

static void LoadPreviews()
{
    sLoaded = true;
    std::ifstream in(kPreviewFile);
    if (!in.is_open())
        in.open(kOldPreviewFile); // saved to the game folder at the next change
    if (!in.is_open())
        return;

    nlohmann::json root;
    try
    {
        in >> root;
    }
    catch (...)
    {
        printf("actor_preview.json: could not read\n");
        return;
    }

    for (auto it = root.begin(); it != root.end(); ++it)
    {
        const nlohmann::json& j = it.value();
        if (!j.is_object())
            continue;
        ActorPreview p;
        std::string mode = j.value("mode", "model");
        p.mode = (mode == "code") ? PREVIEW_CODE : (mode == "marker") ? PREVIEW_MARKER : PREVIEW_MODEL;
        p.object = j.value("object", "");
        p.nmb = j.value("nmb", "");
        if (j.contains("hidden") && j["hidden"].is_array())
            for (const auto& h : j["hidden"])
                if (h.is_string())
                    p.hidden.insert(h.get<std::string>());
        sPreview[it.key()] = p;
    }
}

static void SavePreviews()
{
    nlohmann::json root = nlohmann::json::object();
    for (const auto& kv : sPreview)
    {
        const ActorPreview& p = kv.second;
        nlohmann::json j;
        j["mode"] = (p.mode == PREVIEW_CODE) ? "code" : (p.mode == PREVIEW_MARKER) ? "marker" : "model";
        j["object"] = p.object;
        j["nmb"] = p.nmb;
        j["hidden"] = nlohmann::json::array();
        for (const std::string& h : p.hidden)
            j["hidden"].push_back(h);
        root[kv.first] = j;
    }

    std::ofstream out(kPreviewFile);
    if (out.is_open())
        out << root.dump(2) << "\n";
    else
        printf("actor_preview.json: could not write\n");
}

static ActorPreview& PreviewFor(int actorId)
{
    if (!sLoaded)
        LoadPreviews();
    return sPreview[ActorName(actorId)];
}

/* The object the preview uses: the one named in the preview, else the profile's. */
static int PreviewObjectId(int actorId, const ActorPreview& p)
{
    if (!p.object.empty())
    {
        for (int id = 0; id < OBJECT_ID_MAX; id++)
        {
            const char* name = gObjectTable[id].name;
            if (name && strcmp(name, p.object.c_str()) == 0 && gObjectTable[id].filepath && gObjectTable[id].filepath[0])
                return id;
        }
    }

    if (actorId < 0 || actorId >= ACTOR_ID_MAX)
        return -1;
    ActorProfile* profile = gActorTable[actorId].profile;
    return profile ? profile->objectId : -1;
}

/* The names of the models in a .nobj (its table of contents). The engine does
 * not keep them, so they are read from the file once. */
static const std::vector<std::string>& NmbNames(int objectId)
{
    static std::map<int, std::vector<std::string>> cache;
    auto it = cache.find(objectId);
    if (it != cache.end())
        return it->second;

    std::vector<std::string>& names = cache[objectId];
    if (objectId < 0 || objectId >= OBJECT_ID_MAX || !gObjectTable[objectId].filepath)
        return names;

    FILE* f = fopen(Engine_GetAssetPath(gObjectTable[objectId].filepath), "rb");
    if (!f)
        return names;
    u32 magic = 0, count = 0;
    if (fread(&magic, 4, 1, f) == 1 && fread(&count, 4, 1, f) == 1 && magic == 0x4A424F4E && count < 4096)
    {
        for (u32 i = 0; i < count; i++)
        {
            char name[64];
            u32 offsetSize[2];
            if (fread(name, 1, 64, f) != 64 || fread(offsetSize, 4, 2, f) != 2)
                break;
            name[63] = '\0';
            names.push_back(name);
        }
    }
    fclose(f);
    return names;
}

static std::string NmbName(int objectId, int n)
{
    const std::vector<std::string>& names = NmbNames(objectId);
    if (n >= 0 && n < (int)names.size() && !names[n].empty())
        return names[n];
    char buf[32];
    snprintf(buf, sizeof(buf), "nmb%d", n);
    return buf;
}

static nObject* LoadedObject(int objectId)
{
    if (objectId < 0 || objectId >= OBJECT_ID_MAX)
        return nullptr;
    nObject* obj = Object_set((s16)objectId);
    if (!obj && gObjectTable[objectId].filepath && gObjectTable[objectId].filepath[0])
    {
        Object_Load((s16)objectId);
        obj = Object_set((s16)objectId);
    }
    return obj;
}

/* Draws one actor from its model (the meshes that are not hidden). */
static void DrawModel(const EngineActorSpawn* spawn, const ActorPreview& p)
{
    int objectId = PreviewObjectId(spawn->actorId, p);
    nObject* obj = LoadedObject(objectId);
    if (!obj || !obj->nmb)
        return;

    // The same transform as the live actors (see the sync in main.cpp).
    const float degreesToAngle = 32768.0f / 180.0f;
    Platform_SetMtx(
        (Vec3f){ spawn->pos.x, spawn->pos.y, spawn->pos.z },
        (Vec3s){ (s16)(spawn->rot.x * degreesToAngle),
                 (s16)(spawn->rot.y * -degreesToAngle),
                 (s16)(spawn->rot.z * degreesToAngle) },
        (Vec3f){ spawn->scale.x, spawn->scale.y, spawn->scale.z });

    for (int n = 0; n < obj->nmbCount; n++)
    {
        Nmb* nmb = obj->nmb[n];
        if (!nmb)
            continue;
        std::string nmbName = NmbName(objectId, n);
        if (!p.nmb.empty() && p.nmb != nmbName)
            continue;

        for (int m = 0; m < nmb->meshCount; m++)
        {
            nMesh* mesh = nmb->mesh[m];
            if (!mesh)
                continue;
            if (!p.hidden.empty() && p.hidden.count(nmbName + "/" + mesh->name))
                continue;
            Mesh_Draw(mesh);
        }
    }
}

void ActorPreview_DrawAll(Inspector* inspector)
{
    if (!inspector)
        return;

    for (int i = 0; i < inspector->actorInfo.count; i++)
    {
        const EngineActorSpawn* spawn = &inspector->actorInfo.actorSpawn[i];
        const ActorPreview& p = PreviewFor(spawn->actorId);
        if (p.mode == PREVIEW_MARKER)
            continue;

        if (p.mode == PREVIEW_CODE)
        {
            Actor* actor = inspector->runtimeActors[i];
            if (actor && inspector->editorPlayState)
                Actor_Draw(inspector->editorPlayState, actor);
            continue;
        }

        DrawModel(spawn, p);
    }
}

int ActorPreview_ObjectId(int actorId)
{
    return PreviewObjectId(actorId, PreviewFor(actorId));
}

/* Inspector section for the selected actor: how its type is drawn in the editor. */
void ActorPreview_DrawInspector(int actorId)
{
    if (actorId < 0 || actorId >= ACTOR_ID_MAX)
        return;

    ActorPreview& p = PreviewFor(actorId);
    bool changed = false;

    ImGui::SeparatorText("Editor preview");
    ImGui::TextDisabled("For every %s (only in the editor)", ActorName(actorId));

    int mode = p.mode;
    changed |= ImGui::RadioButton("Model", &mode, PREVIEW_MODEL);
    ImGui::SameLine();
    changed |= ImGui::RadioButton("Draw code", &mode, PREVIEW_CODE);
    ImGui::SameLine();
    changed |= ImGui::RadioButton("Marker only", &mode, PREVIEW_MARKER);
    p.mode = mode;

    if (p.mode == PREVIEW_MODEL)
    {
        ActorProfile* profile = gActorTable[actorId].profile;
        int profileObject = profile ? profile->objectId : -1;
        int objectId = PreviewObjectId(actorId, p);

        char preview[128];
        if (p.object.empty())
            snprintf(preview, sizeof(preview), "From profile (%s)",
                     (profileObject >= 0 && profileObject < OBJECT_ID_MAX) ? gObjectTable[profileObject].name : "none");
        else
            snprintf(preview, sizeof(preview), "%s", p.object.c_str());

        if (ImGui::BeginCombo("Object##preview", preview))
        {
            if (ImGui::Selectable("From profile", p.object.empty()))
            {
                p.object.clear();
                p.nmb.clear();
                changed = true;
            }
            for (int id = 0; id < OBJECT_ID_MAX; id++)
            {
                const char* path = gObjectTable[id].filepath;
                if (!path || !path[0])
                    continue;
                if (ImGui::Selectable(gObjectTable[id].name, p.object == gObjectTable[id].name))
                {
                    p.object = gObjectTable[id].name;
                    p.nmb.clear();
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }

        nObject* obj = LoadedObject(objectId);
        if (!obj || !obj->nmb)
        {
            ImGui::TextDisabled("The object is not loaded.");
        }
        else
        {
            if (obj->nmbCount > 1)
            {
                const char* nmbPreview = p.nmb.empty() ? "All models" : p.nmb.c_str();
                if (ImGui::BeginCombo("Model##previewNmb", nmbPreview))
                {
                    if (ImGui::Selectable("All models", p.nmb.empty()))
                    {
                        p.nmb.clear();
                        changed = true;
                    }
                    for (int n = 0; n < obj->nmbCount; n++)
                    {
                        std::string name = NmbName(objectId, n);
                        if (ImGui::Selectable(name.c_str(), p.nmb == name))
                        {
                            p.nmb = name;
                            changed = true;
                        }
                    }
                    ImGui::EndCombo();
                }
            }

            // Mesh list: unchecked = hidden in the editor.
            static char filter[64] = "";
            ImGui::SetNextItemWidth(-100);
            ImGui::InputTextWithHint("##meshFilter", "Filter meshes", filter, sizeof(filter));
            ImGui::SameLine();
            bool showAll = ImGui::SmallButton("All");
            ImGui::SameLine();
            bool hideAll = ImGui::SmallButton("None");

            ImGui::BeginChild("##previewMeshes", ImVec2(0, 180), ImGuiChildFlags_Borders);
            for (int n = 0; n < obj->nmbCount; n++)
            {
                Nmb* nmb = obj->nmb[n];
                std::string nmbName = NmbName(objectId, n);
                if (!nmb || (!p.nmb.empty() && p.nmb != nmbName))
                    continue;
                if (obj->nmbCount > 1 && p.nmb.empty())
                    ImGui::TextDisabled("%s", nmbName.c_str());

                for (int m = 0; m < nmb->meshCount; m++)
                {
                    if (!nmb->mesh[m])
                        continue;
                    const char* meshName = nmb->mesh[m]->name;
                    std::string key = nmbName + "/" + meshName;

                    if (showAll)
                        changed |= p.hidden.erase(key) > 0;
                    if (hideAll && (!filter[0] || strstr(meshName, filter)))
                        changed |= p.hidden.insert(key).second;

                    if (filter[0] && !strstr(meshName, filter))
                        continue;

                    bool visible = p.hidden.count(key) == 0;
                    ImGui::PushID(key.c_str());
                    if (ImGui::Checkbox(meshName, &visible))
                    {
                        if (visible)
                            p.hidden.erase(key);
                        else
                            p.hidden.insert(key);
                        changed = true;
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
        }
    }
    else if (p.mode == PREVIEW_CODE)
    {
        ImGui::TextDisabled("Runs the actor's draw function, like the game.");
    }

    if (changed)
        SavePreviews();
}
