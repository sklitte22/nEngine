#include "editor_ui_state.hpp"
#include "editor_inspector.hpp"
#include "editor_layout.hpp"
#include "editor_selection.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "raylib.h"

#include <fstream>
#include <sstream>

using json = nlohmann::json;

extern "C" bool MacWindow_IsFullscreen(void* handle);
extern "C" void MacWindow_SetFullscreen(void* handle, bool on);

/* ---------------------------------------------------------------- the window */

// the last size and place while it was a plain window (not full screen or
// maximized): what it comes back to when it leaves full screen
static int sX = -1, sY = -1, sW = 0, sH = 0;
static bool sMax = false, sFull = false;
static int sWantFullIn = -1; // frames until full screen is put back (the window must be up first)

static bool IsFull()
{
    return IsWindowFullscreen() || MacWindow_IsFullscreen(GetWindowHandle());
}

static void Track()
{
    sFull = IsFull();
    sMax = !sFull && IsWindowMaximized();
    if (!sFull && !sMax)
    {
        Vector2 p = GetWindowPosition();
        sX = (int)p.x;
        sY = (int)p.y;
        sW = GetScreenWidth();
        sH = GetScreenHeight();
    }
}

void UiState_SaveWindow(const std::string& path)
{
    Track();
    if (sW <= 0 || sH <= 0)
        return;
    json j = { { "x", sX }, { "y", sY }, { "w", sW }, { "h", sH }, { "max", sMax }, { "full", sFull } };
    std::ofstream(path) << j.dump() << "\n";
}

// a place on some monitor (a monitor unplugged since: not there)
static bool OnAMonitor(int x, int y)
{
    for (int m = 0; m < GetMonitorCount(); m++)
    {
        Vector2 p = GetMonitorPosition(m);
        int w = GetMonitorWidth(m), h = GetMonitorHeight(m);
        if (x + 40 >= p.x && x + 40 < p.x + w && y + 10 >= p.y && y + 10 < p.y + h)
            return true;
    }
    return false;
}

void UiState_LoadWindow(const std::string& path)
{
    json j;
    try
    {
        std::ifstream in(path);
        if (!in)
            return;
        j = json::parse(in);
    }
    catch (...)
    {
        return;
    }
    int w = j.value("w", 0), h = j.value("h", 0), x = j.value("x", -1), y = j.value("y", -1);
    if (w >= 400 && h >= 300)
        SetWindowSize(w, h);
    if (OnAMonitor(x, y))
        SetWindowPosition(x, y);
    if (j.value("max", false))
        MaximizeWindow();
    if (j.value("full", false))
        sWantFullIn = 3;
    Track();
}

/* ---------------------------------------------------------------- open headers */

// every window's open/closed tree nodes and headers (ImGui keeps them in the
// window's storage, not in imgui.ini): name -> [[id, 0/1], ...]
static json sKnown = json::object();   // the last saved, for windows not opened this time
static json sPending = json::object(); // still to put back (the window is not up yet)

static void ApplyPending()
{
    if (sPending.empty())
        return;
    for (auto it = sPending.begin(); it != sPending.end();)
    {
        ImGuiWindow* window = ImGui::FindWindowByName(it.key().c_str());
        if (window == nullptr)
        {
            ++it;
            continue;
        }
        for (const json& pair : it.value())
        {
            if (pair.is_array() && pair.size() == 2 && pair[0].is_number_unsigned() && pair[1].is_number_integer())
                window->StateStorage.SetInt(pair[0].get<ImGuiID>(), pair[1].get<int>());
        }
        it = sPending.erase(it);
    }
}

void UiState_Update()
{
    ApplyPending();
    if (sWantFullIn > 0 && --sWantFullIn == 0)
    {
        sWantFullIn = -1;
        MacWindow_SetFullscreen(GetWindowHandle(), true);
    }
    Track();
}

static json OpenStates()
{
    json all = sKnown;
    for (auto it = sPending.begin(); it != sPending.end(); ++it)
        all[it.key()] = it.value(); // never came up this time: keep what it had
    ImGuiContext& g = *GImGui;
    for (ImGuiWindow* window : g.Windows)
    {
        json pairs = json::array();
        for (const ImGuiStoragePair& p : window->StateStorage.Data)
        {
            if (p.val_i == 0 || p.val_i == 1) // open/closed flags (not the storage's other kinds)
                pairs.push_back({ p.key, p.val_i });
        }
        if (!pairs.empty())
            all[window->Name] = pairs;
        else
            all.erase(window->Name);
    }
    return all;
}

/* ---------------------------------------------------------------- the session */

void UiState_Save(json& j, Inspector* inspector)
{
    j["ui"] = OpenStates();
    j["bottomTab"] = gBottomTab;
    j["cutscene"] = inspector->curCutscene;
    int cp = -1; // the selected camera point, by its place (its id is new each load)
    if (inspector->curCutscene >= 0 && inspector->curCutscene < inspector->cutsceneCount)
    {
        const CutsceneData* c = &inspector->cutscenes[inspector->curCutscene];
        for (int i = 0; i < (int)c->camPointsCount; i++)
            if (c->camPoints[i].id == inspector->selectedCamPoint && inspector->selectedCamPoint > 0)
                cp = i;
    }
    j["camPoint"] = cp;
    j["selType"] = (int)gSelected.type;
    j["selIndex"] = gSelected.index;
}

void UiState_Apply(const json& j, Inspector* inspector)
{
    if (j.contains("ui") && j["ui"].is_object())
    {
        sKnown = j["ui"];
        sPending = j["ui"];
        ApplyPending(); // those up already; the rest when they come up
    }
    if (j.contains("bottomTab") && j["bottomTab"].is_number_integer())
        gBottomTabRequest = j["bottomTab"];
    int cs = j.value("cutscene", -1);
    if (cs >= 0 && cs < inspector->cutsceneCount)
    {
        inspector->curCutscene = cs;
        int cp = j.value("camPoint", -1);
        const CutsceneData* c = &inspector->cutscenes[cs];
        if (cp >= 0 && cp < (int)c->camPointsCount && c->camPoints[cp].id > 0)
            inspector->selectedCamPoint = c->camPoints[cp].id;
    }
    int type = j.value("selType", 0);
    int index = j.value("selIndex", -1);
    if (type > SELECTION_NONE && type <= SELECTION_CAMERA && index >= 0)
    {
        gSelected.type = (SelectionType)type;
        gSelected.index = index;
        if (Select_GetSelectedRef(inspector) == nullptr)
        {
            gSelected.type = SELECTION_NONE; // not in this scene (any more)
            gSelected.index = -1;
        }
    }
}
