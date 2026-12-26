/* Templates: an actor or camera saved to assets/templates/<name>.ntemplate and
 * placed again as a copy. See editor_templates.hpp. */
#include "editor_templates.hpp"
#include "editor_inspector.hpp"
#include "editor_selection.hpp"
#include "editor_undo.hpp"
#include "imgui.h"
#include <nlohmann/json.hpp>
#include <raymath.h>
#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#define this _this
extern "C"
{
#include "actor.h"
}
#undef this

namespace fs = std::filesystem;
using json = nlohmann::json;

bool Editor_RaycastCollision(const CollisionHeader* header, Ray ray, Vector3* hitPoint); // main.cpp

static const char* kTemplateDir = NENGINE_GAME_DIR "/assets/templates"; // the game project's
static const char* kActorDir = NENGINE_GAME_DIR "/actors";
static const char* kPayload = "NE_TEMPLATE";

/* ---- actor table: enum name and C name of each id ---- */

struct ActorTableEntry
{
    const char* cName; // "EnFlame" (NULL for unset ids)
    const char* enumName; // "ACTOR_FLAME"
};

#define DEFINE_ACTOR(_name, enumValue, _allocType, _debugName) { #_name, #enumValue },
#define DEFINE_ACTOR_INTERNAL(_name, enumValue, _allocType, _debugName) { #_name, #enumValue },
#define DEFINE_ACTOR_UNSET(enumValue) { NULL, #enumValue },
static const ActorTableEntry sActorTable[] = {
#include "tables/actor_table.h"
};
#undef DEFINE_ACTOR
#undef DEFINE_ACTOR_INTERNAL
#undef DEFINE_ACTOR_UNSET

static const int kActorTableCount = (int)(sizeof(sActorTable) / sizeof(sActorTable[0]));

static int ActorIdFromEnumName(const std::string& name)
{
    for (int i = 0; i < kActorTableCount; i++)
        if (name == sActorTable[i].enumName)
            return i;
    return -1;
}

static const char* ActorLabel(int id)
{
    if (id < 0 || id >= ACTOR_ID_MAX)
        return "?";
    return actorNames[id];
}

/* ---- the template files ---- */

enum TemplateKind
{
    TEMPLATE_ACTOR,
    TEMPLATE_CAMERA,
};

struct Template
{
    std::string name; // file name without extension
    std::string path;
    TemplateKind kind = TEMPLATE_ACTOR;
    int actorId = -1;
    std::string actorEnum;
    u32 param[2] = { 0, 0 };
    Vector3 rot = { 0, 0, 0 };
    Vector3 scale = { 1, 1, 1 };
    bool allHeaders = true;
    bool headers[16] = {};
    float fov = 60.0f;
    int camMode = 0;
    float height = 0.0f; // camera: above the ground
};

static std::vector<Template> sTemplates;
static bool sLoaded = false;
static char sFilter[64] = "";

static json Vec3Json(Vector3 v) { return json::array({ v.x, v.y, v.z }); }

static Vector3 JsonVec3(const json& j, Vector3 def)
{
    if (!j.is_array() || j.size() != 3)
        return def;
    return (Vector3){ j[0].get<float>(), j[1].get<float>(), j[2].get<float>() };
}

static void Templates_Reload()
{
    sTemplates.clear();
    sLoaded = true;

    std::error_code ec;
    if (!fs::is_directory(kTemplateDir, ec))
        return;

    for (const auto& entry : fs::directory_iterator(kTemplateDir, ec))
    {
        if (entry.path().extension() != ".ntemplate")
            continue;

        std::ifstream in(entry.path());
        json j = json::parse(in, nullptr, false);
        if (j.is_discarded() || !j.is_object())
            continue;

        Template t;
        t.name = entry.path().stem().string();
        t.path = entry.path().string();
        t.kind = j.value("kind", std::string("actor")) == "camera" ? TEMPLATE_CAMERA : TEMPLATE_ACTOR;
        t.rot = JsonVec3(j.value("rot", json()), t.rot);

        if (t.kind == TEMPLATE_ACTOR)
        {
            t.actorEnum = j.value("actor", std::string());
            t.actorId = ActorIdFromEnumName(t.actorEnum);
            if (j.contains("params") && j["params"].is_array() && j["params"].size() == 2)
            {
                t.param[0] = j["params"][0].get<u32>();
                t.param[1] = j["params"][1].get<u32>();
            }
            t.scale = JsonVec3(j.value("scale", json()), t.scale);
            t.allHeaders = j.value("allHeaders", true);
            if (j.contains("headers") && j["headers"].is_array())
                for (size_t i = 0; i < j["headers"].size() && i < 16; i++)
                    t.headers[i] = j["headers"][i].get<bool>();
        }
        else
        {
            t.fov = j.value("fov", 60.0f);
            t.camMode = j.value("mode", 0);
            t.height = j.value("height", 0.0f);
        }
        sTemplates.push_back(t);
    }

    std::sort(sTemplates.begin(), sTemplates.end(),
              [](const Template& a, const Template& b) { return a.name < b.name; });
}

static SelectableRef* FindRef(Inspector* inspector, SelectionType type, int index)
{
    for (int i = 0; i < inspector->selectableCount; i++)
        if (inspector->selectables[i].type == type && inspector->selectables[i].index == index)
            return &inspector->selectables[i];
    return NULL;
}

/* height of `pos` above the ground under it (0 if there is no ground) */
static float HeightAboveGround(Inspector* inspector, Vector3 pos)
{
    Ray ray = { pos, (Vector3){ 0, -1, 0 } };
    Vector3 hit;
    if (Editor_RaycastCollision(inspector->colCtx.colHeader, ray, &hit))
        return pos.y - hit.y;
    return 0.0f;
}

static bool SaveTemplate(Inspector* inspector, SelectionType type, int index, const char* name, std::string* error)
{
    json j;
    if (type == SELECTION_ACTOR && index >= 0 && index < inspector->actorInfo.count)
    {
        const EngineActorSpawn* a = &inspector->actorInfo.actorSpawn[index];
        j["kind"] = "actor";
        j["actor"] = (a->actorId >= 0 && a->actorId < kActorTableCount) ? sActorTable[a->actorId].enumName : "";
        j["params"] = json::array({ a->param[0], a->param[1] });
        j["rot"] = Vec3Json(a->rot);
        j["scale"] = Vec3Json(a->scale);
        j["allHeaders"] = a->visibleInAllHeaders;
        json h = json::array();
        for (int i = 0; i < 16; i++)
            h.push_back(a->visibleInHeader[i]);
        j["headers"] = h;
    }
    else if (type == SELECTION_CAMERA && index >= 0 && index < inspector->camCtx.camCount)
    {
        const Cam* c = &inspector->camCtx.camera[index];
        j["kind"] = "camera";
        j["rot"] = Vec3Json(c->rot);
        j["fov"] = c->fov;
        j["mode"] = (int)c->mode;
        j["height"] = HeightAboveGround(inspector, c->pos);
    }
    else
    {
        *error = "Only actors and cameras can be templates.";
        return false;
    }

    std::error_code ec;
    fs::create_directories(kTemplateDir, ec);
    std::string path = std::string(kTemplateDir) + "/" + name + ".ntemplate";
    std::ofstream out(path);
    if (!out)
    {
        *error = "Could not write " + path;
        return false;
    }
    out << j.dump(4) << "\n";
    out.close();
    Templates_Reload();
    return true;
}

/* ---- placing ---- */

static void PlaceTemplate(Inspector* inspector, const Template& t, Vector3 ground)
{
    if (t.kind == TEMPLATE_ACTOR)
    {
        if (t.actorId < 0 || inspector->actorInfo.count >= 512)
            return;
        Engine_ActorSpawn(inspector);
        int i = inspector->actorInfo.count - 1;
        EngineActorSpawn* a = &inspector->actorInfo.actorSpawn[i];
        a->actorId = t.actorId;
        a->pos = ground;
        a->rot = t.rot;
        a->scale = t.scale;
        a->param[0] = t.param[0];
        a->param[1] = t.param[1];
        a->camId = -1;
        a->visibleInAllHeaders = t.allHeaders;
        memcpy(a->visibleInHeader, t.headers, sizeof(a->visibleInHeader));

        if (SelectableRef* ref = FindRef(inspector, SELECTION_ACTOR, i))
            snprintf(ref->name, sizeof(ref->name), "%s", t.name.c_str());
        Editor_RespawnActor(inspector, i);
        Undo_RecordCreate(inspector, SELECTION_ACTOR, i);
        gSelected = (EditorSelection){ SELECTION_ACTOR, i };
    }
    else
    {
        if (inspector->camCtx.camCount >= 128)
            return;
        Engine_CameraSpawn(inspector);
        int i = inspector->camCtx.camCount - 1;
        Cam* c = &inspector->camCtx.camera[i];
        c->pos = (Vector3){ ground.x, ground.y + t.height, ground.z };
        c->rot = t.rot;
        c->fov = t.fov;
        c->mode = (u8)t.camMode;

        if (SelectableRef* ref = FindRef(inspector, SELECTION_CAMERA, i))
            snprintf(ref->name, sizeof(ref->name), "%s", t.name.c_str());
        Undo_RecordCreate(inspector, SELECTION_CAMERA, i);
        gSelected = (EditorSelection){ SELECTION_CAMERA, i };
    }
}

/* where a ray from the mouse (or the view's middle) meets the ground, else a
 * point in front of the camera */
static Vector3 GroundAt(Inspector* inspector, Vector2 screen)
{
    Ray ray = GetMouseRay(screen, inspector->camera);
    Vector3 hit;
    if (Editor_RaycastCollision(inspector->colCtx.colHeader, ray, &hit))
        return hit;
    return Vector3Add(ray.position, Vector3Scale(ray.direction, 30.0f));
}

static const Template* FindTemplate(const char* name)
{
    for (const Template& t : sTemplates)
        if (t.name == name)
            return &t;
    return NULL;
}

/* ---- the save popup ---- */

static bool sSaveRequest = false;
static SelectionType sSaveType = SELECTION_NONE;
static int sSaveIndex = -1;
static char sSaveName[64] = "";
static std::string sSaveError;

void Templates_BeginSave(Inspector* inspector, SelectionType type, int index)
{
    sSaveRequest = true;
    sSaveType = type;
    sSaveIndex = index;
    sSaveError.clear();

    const SelectableRef* ref = FindRef(inspector, type, index);
    snprintf(sSaveName, sizeof(sSaveName), "%s", ref ? ref->name : "Template");
}

static bool ValidName(const char* name)
{
    if (!name[0] || name[0] == '.')
        return false;
    for (const char* p = name; *p; p++)
        if (*p == '/' || *p == '\\' || *p == ':')
            return false;
    return true;
}

static void DrawSavePopup(Inspector* inspector)
{
    if (sSaveRequest)
    {
        ImGui::OpenPopup("Save as Template");
        sSaveRequest = false;
    }

    if (!ImGui::BeginPopupModal("Save as Template", NULL, ImGuiWindowFlags_AlwaysAutoResize))
        return;

    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    bool enter = ImGui::InputText("Name", sSaveName, sizeof(sSaveName), ImGuiInputTextFlags_EnterReturnsTrue);

    bool exists = false;
    if (!sLoaded)
        Templates_Reload();
    for (const Template& t : sTemplates)
        if (t.name == sSaveName)
            exists = true;
    if (exists)
        ImGui::TextColored(ImVec4(1, 0.8f, 0.3f, 1), "A template with this name exists: it will be replaced.");
    if (!sSaveError.empty())
        ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "%s", sSaveError.c_str());

    bool ok = ValidName(sSaveName);
    ImGui::BeginDisabled(!ok);
    if (ImGui::Button("Save") || (enter && ok))
    {
        if (SaveTemplate(inspector, sSaveType, sSaveIndex, sSaveName, &sSaveError))
            ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void Templates_MenuItems(Inspector* inspector, SelectionType type, int index)
{
    if (type != SELECTION_ACTOR && type != SELECTION_CAMERA)
        return;
    if (ImGui::MenuItem("Save as Template..."))
        Templates_BeginSave(inspector, type, index);
    if (type == SELECTION_ACTOR && index >= 0 && index < inspector->actorInfo.count)
    {
        int id = inspector->actorInfo.actorSpawn[index].actorId;
        int line = 0;
        bool found = ActorCode_Path(id, &line)[0] != '\0';
        if (ImGui::MenuItem("Open Actor Code", NULL, false, found))
            ActorCode_Open(id);
    }
}

/* ---- the panel ---- */

static std::string sDeleteName;

static void Shell(const std::string& cmd)
{
    std::string bg = cmd + " >/dev/null 2>&1 &";
    if (system(bg.c_str()) != 0)
        fprintf(stderr, "templates: failed: %s\n", cmd.c_str());
}

static std::string Quote(const std::string& s)
{
    std::string out = "'";
    for (char c : s)
    {
        if (c == '\'')
            out += "'\\''";
        else
            out += c;
    }
    return out + "'";
}

static void DrawCard(Inspector* inspector, const Template& t)
{
    ImGui::PushID(t.name.c_str());

    char label[256];
    if (t.kind == TEMPLATE_ACTOR)
        snprintf(label, sizeof(label), "%s##card", t.name.c_str());
    else
        snprintf(label, sizeof(label), "[cam] %s##card", t.name.c_str());

    ImGui::Selectable(label, false, ImGuiSelectableFlags_AllowDoubleClick);
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    {
        ImVec2 size = ImGui::GetIO().DisplaySize;
        PlaceTemplate(inspector, t, GroundAt(inspector, (Vector2){ size.x * 0.5f, size.y * 0.5f }));
    }

    if (ImGui::BeginDragDropSource())
    {
        char name[128];
        snprintf(name, sizeof(name), "%s", t.name.c_str());
        ImGui::SetDragDropPayload(kPayload, name, sizeof(name));
        ImGui::Text("%s", t.name.c_str());
        ImGui::TextDisabled("drop in the viewport");
        ImGui::EndDragDropSource();
    }

    if (ImGui::BeginPopupContextItem("##tmplMenu"))
    {
        ImGui::TextDisabled("%s", t.name.c_str());
        ImGui::Separator();
        if (ImGui::MenuItem("Place"))
        {
            ImVec2 size = ImGui::GetIO().DisplaySize;
            PlaceTemplate(inspector, t, GroundAt(inspector, (Vector2){ size.x * 0.5f, size.y * 0.5f }));
        }
        if (t.kind == TEMPLATE_ACTOR)
        {
            int line = 0;
            bool found = ActorCode_Path(t.actorId, &line)[0] != '\0';
            if (ImGui::MenuItem("Open Actor Code", NULL, false, found))
                ActorCode_Open(t.actorId);
        }
        if (ImGui::MenuItem("Show in Finder"))
        {
            std::error_code ec;
            Shell("open -R " + Quote(fs::absolute(t.path, ec).string()));
        }
        if (ImGui::MenuItem("Delete..."))
            sDeleteName = t.name;
        ImGui::EndPopup();
    }

    // second line: what it is
    if (t.kind == TEMPLATE_ACTOR)
    {
        if (t.actorId < 0)
            ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "   unknown actor %s", t.actorEnum.c_str());
        else
            ImGui::TextDisabled("   %s  params 0x%X 0x%X", ActorLabel(t.actorId), t.param[0], t.param[1]);
    }
    else
    {
        ImGui::TextDisabled("   fov %.0f  height %.1f", t.fov, t.height);
    }
    ImGui::PopID();
}

static void DrawDeletePopup()
{
    if (!sDeleteName.empty() && !ImGui::IsPopupOpen("Delete Template"))
        ImGui::OpenPopup("Delete Template");

    if (!ImGui::BeginPopupModal("Delete Template", NULL, ImGuiWindowFlags_AlwaysAutoResize))
        return;

    ImGui::Text("Delete the template \"%s\"?", sDeleteName.c_str());
    ImGui::TextDisabled("Objects placed from it stay in the scene.");
    if (ImGui::Button("Delete"))
    {
        if (const Template* t = FindTemplate(sDeleteName.c_str()))
        {
            std::error_code ec;
            fs::remove(t->path, ec);
        }
        sDeleteName.clear();
        Templates_Reload();
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
    {
        sDeleteName.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

/* a template dragged out of the panel: marker on the ground, placed on release
 * over the viewport (no ImGui window under the mouse) */
static void HandleViewportDrop(Inspector* inspector)
{
    const ImGuiPayload* payload = ImGui::GetDragDropPayload();
    if (payload == NULL || !payload->IsDataType(kPayload))
        return;

    bool overWindow = ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow |
                                             ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    if (overWindow)
        return;

    Vector2 mouse = GetMousePosition();
    Vector3 ground = GroundAt(inspector, mouse);

    Vector2 screen = GetWorldToScreen(ground, inspector->camera);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddCircle(ImVec2(screen.x, screen.y), 10.0f, IM_COL32(255, 200, 60, 255), 24, 2.0f);
    dl->AddLine(ImVec2(screen.x - 14, screen.y), ImVec2(screen.x + 14, screen.y), IM_COL32(255, 200, 60, 255));
    dl->AddLine(ImVec2(screen.x, screen.y - 14), ImVec2(screen.x, screen.y + 14), IM_COL32(255, 200, 60, 255));

    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
    {
        if (const Template* t = FindTemplate((const char*)payload->Data))
            PlaceTemplate(inspector, *t, ground);
    }
}

void Templates_DrawPanel(Inspector* inspector)
{
    if (!sLoaded)
        Templates_Reload();

    {
        ImGui::SetNextItemWidth(-60);
        ImGui::InputTextWithHint("##filter", "filter", sFilter, sizeof(sFilter));
        ImGui::SameLine();
        if (ImGui::Button("Reload"))
            Templates_Reload();
        ImGui::Separator();

        if (sTemplates.empty())
        {
            ImGui::TextWrapped("No templates yet. Right-click an actor or camera and pick \"Save as Template...\".");
        }

        std::string filter = sFilter;
        std::transform(filter.begin(), filter.end(), filter.begin(), ::tolower);
        for (const Template& t : sTemplates)
        {
            if (!filter.empty())
            {
                std::string hay = t.name + " " + (t.kind == TEMPLATE_ACTOR ? ActorLabel(t.actorId) : "camera");
                std::transform(hay.begin(), hay.end(), hay.begin(), ::tolower);
                if (hay.find(filter) == std::string::npos)
                    continue;
            }
            DrawCard(inspector, t);
        }
        if (!sTemplates.empty())
            ImGui::TextDisabled("Drag into the viewport, or double-click.");
    }
}

void Templates_Draw(Inspector* inspector)
{
    DrawSavePopup(inspector);
    DrawDeletePopup();
    HandleViewportDrop(inspector);
}

/* ---- actor code ---- */

const char* ActorCode_Path(int actorId, int* line)
{
    static int sCachedId = -2;
    static std::string sCachedPath;
    static int sCachedLine = 0;

    if (line)
        *line = 0;
    if (actorId < 0 || actorId >= kActorTableCount || sActorTable[actorId].cName == NULL)
        return "";

    if (actorId != sCachedId)
    {
        sCachedId = actorId;
        sCachedPath.clear();
        sCachedLine = 0;

        std::string needle = std::string(sActorTable[actorId].cName) + "_Init(";
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(kActorDir, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        {
            if (!it->is_regular_file(ec) || it->path().extension() != ".c")
                continue;
            std::ifstream in(it->path());
            std::string text;
            int n = 0;
            while (std::getline(in, text))
            {
                n++;
                size_t at = text.find(needle);
                if (at == std::string::npos)
                    continue;
                // the definition, not the "void X_Init(...);" declaration
                size_t end = text.find_last_not_of(" \t\r");
                if (end != std::string::npos && text[end] == ';')
                    continue;
                sCachedPath = fs::absolute(it->path(), ec).lexically_normal().string();
                sCachedLine = n;
                break;
            }
            if (!sCachedPath.empty())
                break;
        }
    }

    if (line)
        *line = sCachedLine;
    return sCachedPath.c_str();
}

bool ActorCode_Open(int actorId)
{
    int line = 0;
    std::string path = ActorCode_Path(actorId, &line);
    if (path.empty())
        return false;

    std::error_code ec;
    std::string root = fs::absolute("..", ec).lexically_normal().string();
    std::string where = Quote(path + ":" + std::to_string(line));

    const char* appCli = "/Applications/Visual Studio Code.app/Contents/Resources/app/bin/code";
    if (fs::exists(appCli, ec))
        Shell(Quote(appCli) + " " + Quote(root) + " -g " + where);
    else if (system("command -v code >/dev/null 2>&1") == 0)
        Shell("code " + Quote(root) + " -g " + where);
    else
        Shell("open " + Quote(path));
    return true;
}
