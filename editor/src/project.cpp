/* The game project and its scenes. See editor_project.hpp. */
#include "editor_shell.hpp"
#include "editor_project.hpp"
#include "editor_status.hpp"
#include "editor_cam.hpp"
#include "editor_inspector.hpp"
#include "editor_light.hpp"
#include "editor_undo.hpp"
#include "editor_setup.hpp"
#include "editor_ui_state.hpp"
#include "imgui.h"
#include <nfd.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <atomic>
#include <ctime>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>

#define this _this
extern "C"
{
#include "actor.h"
#include "play.h"
#include "scene.h"
}
#undef this

namespace fs = std::filesystem;
using json = nlohmann::json;

#ifndef NENGINE_TOP_DIR
#define NENGINE_TOP_DIR ".."
#endif

// defined in inspector.cpp / export.cpp
void Inspector_SaveProject(Inspector* inspector);
void Inspector_LoadProjectFromPath(Inspector* inspector, const char* path);
bool Inspector_WriteProjectTo(Inspector* inspector, const char* path);
void LoadScene(Inspector* inspector);

bool gEditorActorsSpawned = false;

static const std::string kGame = NENGINE_GAME_DIR;
static const std::string kTop = NENGINE_TOP_DIR;

/* ---------- helpers ---------- */

struct SceneRow
{
    std::string id;   // SCENE_FIELD
    std::string name; // scene_field
};

static std::string ReadFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static bool WriteFile(const std::string& path, const std::string& text)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open())
        return false;
    out << text;
    return true;
}

static std::vector<SceneRow> SceneTable_Read(const std::string& game)
{
    std::vector<SceneRow> rows;
    std::string text = ReadFile(game + "/tables/scene_table.h");
    std::regex re(R"(^\s*DEFINE_SCENE\(\s*(\w+)\s*,\s*(\w+)\s*\))");
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line))
    {
        std::smatch m;
        if (std::regex_search(line, m, re))
            rows.push_back({ m[1], m[2] });
    }
    return rows;
}

static std::string SceneId(const std::string& name)
{
    std::string id = name;
    for (char& c : id)
        c = (char)toupper((unsigned char)c);
    if (id.rfind("SCENE_", 0) != 0)
        id = "SCENE_" + id;
    return id;
}

static bool SceneTable_Add(const std::string& game, const std::string& name)
{
    for (const SceneRow& row : SceneTable_Read(game))
        if (row.name == name)
            return true;

    std::string path = game + "/tables/scene_table.h";
    std::string text = ReadFile(path);
    if (!text.empty() && text.back() != '\n')
        text += '\n';
    text += "DEFINE_SCENE(" + SceneId(name) + ", " + name + ")\n";
    return WriteFile(path, text);
}

// lowercase letters, digits and _, starting with a letter: a C name and a folder name
static bool ValidName(const char* s)
{
    if (!s || !islower((unsigned char)s[0]))
        return false;
    for (const char* p = s; *p; p++)
        if (!islower((unsigned char)*p) && !isdigit((unsigned char)*p) && *p != '_')
            return false;
    return true;
}

static std::string SceneDir(const std::string& name)
{
    return kGame + "/assets/scenes/" + name;
}

static std::string ScenePath(const std::string& name, const char* ext)
{
    return SceneDir(name) + "/" + name + ext;
}

static json Project_ReadJson(const std::string& game)
{
    try
    {
        std::ifstream in(game + "/project.json");
        if (in.is_open())
        {
            json j;
            in >> j;
            if (j.is_object())
                return j;
        }
    }
    catch (...)
    {
    }
    return json::object();
}

static std::string Project_Name(const std::string& game)
{
    json j = Project_ReadJson(game);
    if (j.contains("name") && j["name"].is_string())
        return j["name"];
    return fs::path(game).filename().string();
}

/* config/game.h: where the game starts, and a test start (a debug start for
 * trying out a scene) that takes its place while it is on. */
struct StartPoint
{
    std::string scene; // SCENE_*
    int header = 0;
};

struct GameConfig
{
    StartPoint start;
    StartPoint test;
    bool testOn = false;
    int fpsPc = 60, fpsWii = 60, fps3ds = 60; // the frame rate cap per platform
    std::string hudTop = "top", hudBottom = "bottom"; // the two HUDs' names (HUD Editor)
};

static std::string StartDefines(const char* prefix, const StartPoint& p, const char* what)
{
    std::string pre = std::string("#define ") + prefix;
    return pre + "_SCENE " + p.scene + " // " + what + " scene (tables/scene_table.h)\n" +
           pre + "_HEADER " + std::to_string(p.header) + " // its header (setup), from 0\n";
}

static std::string GameHeader(const GameConfig& c)
{
    StartPoint test = c.test;
    if (test.scene.empty())
        test = c.start;
    return "#ifndef GAME_CONFIG_H\n"
           "#define GAME_CONFIG_H\n"
           "\n"
           "/* This game's settings for the engine (included by the engine's game.c).\n"
           " * Written by the editor's Project Settings. */\n"
           "\n"
           "/* Start: where the game begins. */\n" +
           StartDefines("GAME_START", c.start, "the game starts in this") +
           "\n"
           "/* Test start: a debug start for trying out a scene. While GAME_TEST_START is 1\n"
           " * the game starts here instead. Turn it off for the real game. */\n"
           "#define GAME_TEST_START " + (c.testOn ? "1" : "0") + "\n" +
           StartDefines("GAME_TEST", test, "the test start's") +
           "\n"
           "/* Frame rate cap per platform (60 or 30). The game runs on delta time:\n"
           " * the same speed at both, 30 only draws half as often. */\n"
           "#define GAME_FPS_PC " + std::to_string(c.fpsPc) + "\n" +
           "#define GAME_FPS_WII " + std::to_string(c.fpsWii) + "\n" +
           "#define GAME_FPS_3DS " + std::to_string(c.fps3ds) + "\n" +
           "\n"
           "/* The two HUDs (assets/hud/<name>.nhud), named in the HUD Editor. In code:\n"
           " * HUD_TOP and HUD_BOTTOM (hud_layout.h). The bottom one is the 3DS bottom screen's. */\n"
           "#define GAME_HUD_TOP \"" + c.hudTop + "\"\n" +
           "#define GAME_HUD_BOTTOM \"" + c.hudBottom + "\"\n" +
           "\n"
           "#endif\n";
}

static std::string Define(const std::string& text, const std::string& name)
{
    std::smatch m;
    std::regex re("#define\\s+" + name + "\\s+([^\\s/]+)");
    if (std::regex_search(text, m, re))
        return m[1];
    return "";
}

static void ReadStart(const std::string& text, const char* prefix, StartPoint& p)
{
    std::string pre = prefix;
    p.scene = Define(text, pre + "_SCENE");
    std::string v = Define(text, pre + "_HEADER");
    p.header = v.empty() ? 0 : (int)strtol(v.c_str(), NULL, 0);
}

static GameConfig GameConfig_Read(const std::string& game)
{
    std::string text = ReadFile(game + "/config/game.h");
    GameConfig c;
    ReadStart(text, "GAME_START", c.start);
    ReadStart(text, "GAME_TEST", c.test);
    if (c.test.scene.empty())
        c.test = c.start;
    c.testOn = Define(text, "GAME_TEST_START") == "1";
    auto fps = [&](const char* name) {
        std::string v = Define(text, name);
        int n = v.empty() ? 60 : (int)strtol(v.c_str(), NULL, 0);
        return n >= 10 && n <= 240 ? n : 60;
    };
    c.fpsPc = fps("GAME_FPS_PC");
    c.fpsWii = fps("GAME_FPS_WII");
    c.fps3ds = fps("GAME_FPS_3DS");
    // the HUD names; a config from before them: the engine's defaults
    auto hud = [&](const char* name, const char* old) {
        std::string v = Define(text, name);
        if (v.size() >= 2 && v.front() == '"' && v.back() == '"')
            v = v.substr(1, v.size() - 2);
        return v.empty() ? std::string(old) : v;
    };
    c.hudTop = hud("GAME_HUD_TOP", "main");
    c.hudBottom = hud("GAME_HUD_BOTTOM", "bottom");
    return c;
}

static bool GameConfig_Write(const std::string& game, const GameConfig& c)
{
    return WriteFile(game + "/config/game.h", GameHeader(c));
}

static void CopyText(char* dst, size_t size, const std::string& src)
{
    snprintf(dst, size, "%s", src.c_str());
}

/* ---------- scene state ---------- */

void Editor_ClearActors(Inspector* inspector)
{
    if (inspector->editorPlayState)
        Actor_DestroyAll(inspector->editorPlayState, false);
    memset(inspector->runtimeActors, 0, sizeof(inspector->runtimeActors));
    gEditorActorsSpawned = false;
}

// An empty scene: no map, actors, cameras, cutscenes or exits.
static void ResetScene(Inspector* inspector)
{
    Undo_Clear();
    Editor_ClearActors(inspector);

    if (inspector->currentMap)
        FreeNMap(inspector->currentMap);
    inspector->currentMap = NULL;
    inspector->isSceneSelected = false;
    inspector->collision.colHeader = NULL;
    inspector->mapPath[0] = '\0';

    memset(&inspector->actorInfo, 0, sizeof(inspector->actorInfo));
    memset(&inspector->camCtx, 0, sizeof(inspector->camCtx));
    inspector->lightInfo = Lights_GetDefaultLightSettings();
    inspector->selectableCount = 0;
    inspector->folderCount = 0;

    for (int i = 0; i < inspector->cutsceneCount; i++)
    {
        free(inspector->cutscenes[i].camPoints);
        free(inspector->cutscenes[i].csCmd);
        free(inspector->cutscenes[i].cuePoints);
    }
    free(inspector->cutscenes);
    inspector->cutscenes = NULL;
    inspector->cutsceneCount = 0;
    inspector->curCutscene = 0;

    inspector->exitCount = 0;
    free(inspector->surfaceData);
    inspector->surfaceData = NULL;
    inspector->surfaceDataCount = 0;
    inspector->selectedSurface = 0;

    inspector->headerCount = 1;
    inspector->curHeader = 0;

    inspector->sceneName[0] = '\0';
    inspector->savePath[0] = '\0';
    inspector->exportPath[0] = '\0';
}

// The scene's own paths, whatever the .nproj said.
static void UseScenePaths(Inspector* inspector, const std::string& name)
{
    CopyText(inspector->sceneName, sizeof(inspector->sceneName), name);
    CopyText(inspector->savePath, sizeof(inspector->savePath), ScenePath(name, ".nproj"));
    CopyText(inspector->exportPath, sizeof(inspector->exportPath), ScenePath(name, ".nscene"));
}

static void LoadMap(Inspector* inspector, const std::string& path)
{
    if (inspector->currentMap)
        FreeNMap(inspector->currentMap);
    inspector->currentMap = NULL;
    CopyText(inspector->mapPath, sizeof(inspector->mapPath), path);
    LoadScene(inspector);
    if (inspector->currentMap)
        Inspector_EnsureSurfaceData(inspector);
    else
        Status_Set(STATUS_ERROR, fs::path(path).filename().string() + " could not be loaded: " + gNMapLoadError);
}

static void OpenScene(Inspector* inspector, const std::string& name)
{
    std::string nproj = ScenePath(name, ".nproj");
    std::string nmap = ScenePath(name, ".nmap");

    if (fs::exists(nproj))
    {
        Inspector_LoadProjectFromPath(inspector, nproj.c_str());
        UseScenePaths(inspector, name);
        if (fs::exists(nmap) && strcmp(inspector->mapPath, nmap.c_str()) != 0)
            LoadMap(inspector, nmap); // the map Blender exports into the scene
    }
    else
    {
        ResetScene(inspector);
        UseScenePaths(inspector, name);
        if (fs::exists(nmap))
            LoadMap(inspector, nmap);
    }
    TraceLog(LOG_INFO, "Scene opened: %s", name.c_str());
}


void Project_SaveScene(Inspector* inspector)
{
    if (!inspector->currentMap)
    {
        Status_Set(STATUS_WARNING, "Nothing to save: the scene has no map yet (Scene > Import Map).");
        return;
    }
    Inspector_SaveProject(inspector);
    if (inspector->exportPath[0] != '\0')
        Inspector_ExportScene(inspector);
    std::string saved = std::string("Saved ") + (inspector->sceneName[0] ? inspector->sceneName : inspector->savePath);
    if (inspector->camCtx.camCount == 0)
        Status_Set(STATUS_WARNING, saved + ", but it has no camera: the game stops at a crash screen. Add a scene camera.");
    else
        Status_Set(STATUS_INFO, saved);
}

// Picks a .nmap and copies it into the scene as <name>.nmap.
static void ImportMap(Inspector* inspector)
{
    std::string name = inspector->sceneName;
    if (name.empty())
        return;

    nfdchar_t* path = NULL;
    nfdfilteritem_t filter = { "nEngine Map", "nmap" };
    if (NFD_OpenDialog(&path, &filter, 1, NULL) != NFD_OKAY)
        return;

    std::string src = path;
    NFD_FreePath(path);
    std::string dst = ScenePath(name, ".nmap");

    std::error_code ec;
    fs::create_directories(SceneDir(name), ec);
    if (!fs::equivalent(src, dst, ec))
    {
        fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
        if (ec)
        {
            Status_Set(STATUS_ERROR, "Could not copy the map: " + ec.message());
            return;
        }
    }
    LoadMap(inspector, dst);
    Status_Set(STATUS_INFO, "Map imported into " + name);
}

/* ---------- project switch (rebuild the editor and start it again) ---------- */

enum BuildState { BUILD_IDLE, BUILD_RUNNING, BUILD_OK, BUILD_FAILED };
static std::atomic<int> sBuild{ BUILD_IDLE };
static std::string sBuildGame;
static const std::string kBuildLog = kTop + "/.editor_switch.log";

static void StartSwitch(const std::string& game)
{
    if (sBuild == BUILD_RUNNING)
        return;
    sBuildGame = game;
    sBuild = BUILD_RUNNING;
    // GAME on every line: an editor started by make (make e) has the old
    // project's GAME in its environment, and the builds would take that one
    std::string g = " GAME='" + game + "'";
    std::string cmd = "cd '" + kTop + "' && make game" + g + " > '" + kBuildLog + "' 2>&1"
                      " && make textures" + g + " >> '" + kBuildLog + "' 2>&1"
                      " && make -C editor" + g + " >> '" + kBuildLog + "' 2>&1";
    std::thread([cmd]() {
        int rc = Shell_Run(cmd);
        sBuild = (rc == 0) ? BUILD_OK : BUILD_FAILED;
    }).detach();
}

// the editor's window (not a project's): size, place, full screen
static std::string WindowFile()
{
    std::error_code ec;
    fs::create_directories(kTop + "/.editor_state", ec);
    return kTop + "/.editor_state/window.json";
}

#ifdef _WIN32
static const std::string kEditorExe = kTop + "/editor/build/editor.exe";
#else
static const std::string kEditorExe = kTop + "/editor/build/editor";
#endif

static void Relaunch()
{
    // execv skips the normal close: keep the panel sizes and the window now
    if (ImGui::GetIO().IniFilename)
        ImGui::SaveIniSettingsToDisk(ImGui::GetIO().IniFilename);
    UiState_SaveWindow(WindowFile());

    std::string dir = kTop + "/editor";
    std::string exe = kEditorExe;
    Shell_Note("relaunch: " + exe);
#ifdef _WIN32
    // Windows: start the new editor as a program of its own, then go (its
    // execv is a spawn and an exit in one, which is less clear when it fails)
    if (Shell_StartProgram(exe, dir))
    {
        Shell_Note("relaunch: the old editor quits");
        Shell_QuitNow(); // not _exit: its clean-up (the GL driver's) can hang for minutes
    }
#else
    if (chdir(dir.c_str()) != 0)
        return;
    char* argv[] = { (char*)exe.c_str(), NULL };
    execv(exe.c_str(), argv);
#endif
    Shell_Note("relaunch failed");
    TraceLog(LOG_ERROR, "Could not start %s", exe.c_str());
}

static std::string LogTail(int lines)
{
    std::string text = ReadFile(kBuildLog);
    int n = 0;
    size_t pos = text.size();
    while (pos > 0 && n <= lines)
    {
        pos = text.rfind('\n', pos - 1);
        if (pos == std::string::npos)
        {
            pos = 0;
            break;
        }
        n++;
    }
    return text.substr(pos);
}

static bool IsGameFolder(const std::string& dir)
{
    return fs::exists(dir + "/tables/scene_table.h");
}

/* ---------- auto reload: the game's code changed, so build the editor again ---------- */

/* The editor has the game's actors compiled in. When a .c/.h under actors/,
 * tables/ or config/ changes, it builds itself again in the background; when
 * that works it saves the scene, starts again and opens it again (as Open
 * Recent does) with the same header and view (editor/build/.reload/session.json).
 * A failed build shows its first error in the status bar. */

static bool sAutoReload = true;
static EditorCamera* sViewCam = NULL; // the viewport's camera, kept across a reload
static std::atomic<int> sReload{ BUILD_IDLE };
static bool sReloadForced = false; // the Reload button: start again even if nothing changed
static bool sRelaunchPending = false; // built, waiting for the editor window to have focus
static const std::string kReloadLog = kTop + "/.editor_reload.log";
static const std::string kReloadDir = kTop + "/editor/build/.reload";

struct CodeSnapshot
{
    long long newest = 0; // the newest change time (Shell_FileTime)
    long long bytes = 0;  // all their sizes: a save that keeps the time is still seen
    size_t count = 0;
    std::string newestFile;
    bool operator!=(const CodeSnapshot& o) const
    {
        return newest != o.newest || count != o.count || bytes != o.bytes;
    }
};

static CodeSnapshot ScanGameCode()
{
    CodeSnapshot snap;
    for (const char* dir : { "/actors", "/tables", "/config", "/cutscenes", "/cameras" })
    {
        std::error_code ec;
        fs::recursive_directory_iterator it(kGame + dir, fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && it != end; it.increment(ec))
        {
            std::string ext = it->path().extension().string();
            if (ext != ".c" && ext != ".h" && ext != ".inc")
                continue;
            long long size = 0;
            long long t = Shell_FileTime(it->path().string(), &size);
            if (t > snap.newest)
            {
                snap.newest = t;
                snap.newestFile = it->path().filename().string();
            }
            snap.bytes += size;
            snap.count++;
        }
    }
    return snap;
}

static long long FileTime(const std::string& path)
{
    std::error_code ec;
    long long t = (long long)fs::last_write_time(path, ec).time_since_epoch().count();
    return ec ? 0 : t;
}

// "…/actors/en_x/en_x.c:12:5: error: …" -> "actors/en_x/en_x.c:12:5: error: …"
static std::string FirstError(const std::string& log)
{
    std::istringstream lines(log);
    std::string line;
    while (std::getline(lines, line))
    {
        if (line.find("error:") == std::string::npos && line.find("Error ") == std::string::npos)
            continue;
        for (const std::string& root : { kGame + "/", kTop + "/" })
        {
            size_t at;
            while ((at = line.find(root)) != std::string::npos)
                line.erase(at, root.size());
        }
        return line;
    }
    return "see " + kReloadLog;
}

static void StartReloadBuild(bool forced)
{
    if (sReload == BUILD_RUNNING || sBuild == BUILD_RUNNING)
        return;
    sReloadForced = forced;
    sReload = BUILD_RUNNING;
    Status_Set(STATUS_INFO, forced ? "Reload: building the editor..." : "Game code changed: building the editor again...");
    std::string cmd = "cd '" + kTop + "' && make -C editor > '" + kReloadLog + "' 2>&1";
    std::thread([cmd]() {
        int rc = Shell_Run(cmd);
        sReload = (rc == 0) ? BUILD_OK : BUILD_FAILED;
    }).detach();
}

/* A scene file's name when it is a scene of this project:
 * <game>/assets/scenes/<name>/<name>.nproj -> <name>, else "". */
static std::string SceneNameOfPath(const std::string& path)
{
    fs::path p(path);
    std::string name = p.stem().string();
    if (p.extension() == ".nproj" && p.parent_path().filename() == name &&
        p.parent_path().parent_path() == fs::path(kGame + "/assets/scenes"))
        return name;
    return "";
}

/* Before the editor starts again: save the scene to its own file (as Save
 * does) and note it and the view; the next editor opens that file, as Open
 * Recent does. A scene never saved (no file yet) goes to a session copy. */
static void SaveSession(Inspector* inspector)
{
    std::error_code ec;
    fs::create_directories(kReloadDir, ec);
    json j = json::object();
    if (inspector->currentMap)
    {
        if (inspector->savePath[0])
        {
            Project_SaveScene(inspector);
            j["open"] = std::string(inspector->savePath);
        }
        else
        {
            std::string copy = kReloadDir + "/unsaved.nproj";
            if (Inspector_WriteProjectTo(inspector, copy.c_str()))
                j["copy"] = copy;
        }
    }
    j["header"] = inspector->curHeader;
    j["tab"] = inspector->tab;
    if (sViewCam)
    {
        j["cam"] = { sViewCam->pos.x, sViewCam->pos.y, sViewCam->pos.z, sViewCam->rot.x, sViewCam->rot.y, sViewCam->rot.z };
        j["fov"] = sViewCam->fov;
        j["ortho"] = sViewCam->orthographic;
    }
    UiState_Save(j, inspector); // open headers, selection, cutscene, bottom tab
    WriteFile(kReloadDir + "/session.json", j.dump() + "\n");
}

static json sPendingSession; // read at startup, used on the first frame
static bool sPendingFromStart = false; // it is the project's last state (start screen), not an auto reload

/* A starter project's first open (CreateProject left .nengine_starter): its
 * scene gets a camera and the player, and is saved, so Play works at once.
 * Returns the scene's name, or "" if there was nothing to set up. */
static std::string SetUpStarterScene(Inspector* inspector)
{
    std::string mark = kGame + "/.nengine_starter";
    if (!fs::exists(mark))
        return "";
    std::string name = ReadFile(mark);
    while (!name.empty() && isspace((unsigned char)name.back()))
        name.pop_back();
    std::error_code ec;
    fs::remove(mark, ec); // once, whatever happens
    if (!ValidName(name.c_str()))
        return "";

    OpenScene(inspector, name);
    if (!inspector->currentMap)
        return "";

    Engine_CameraSpawn(inspector);
    Cam* cam = &inspector->camCtx.camera[inspector->camCtx.camCount - 1];
    cam->pos = (Vector3){ 0, 150, -300 };
    cam->rot = (Vector3){ 0, 0, 0 };
    cam->fov = 60.0f;
    cam->mode = 0;

    Engine_ActorSpawn(inspector); // the player: actor 0 of the starter's table
    int i = inspector->actorInfo.count - 1;
    EngineActorSpawn* player = &inspector->actorInfo.actorSpawn[i];
    player->actorId = 0;
    player->camId = -1;
    Editor_RespawnActor(inspector, i);

    Project_SaveScene(inspector);
    return name;
}

static void RestoreSession(Inspector* inspector)
{
    json j = sPendingSession;
    sPendingSession = nullptr;
    bool fromStart = sPendingFromStart;
    sPendingFromStart = false;
    if (!j.is_object())
        return;

    std::string opened;
    if (j.contains("open") && j["open"].is_string() && fs::exists(j["open"].get<std::string>()))
    {
        opened = j["open"];
        Inspector_LoadProjectFromPath(inspector, opened.c_str()); // as Open Recent
        std::string name = SceneNameOfPath(opened);
        if (!name.empty())
            UseScenePaths(inspector, name);
    }
    else if (j.contains("copy") && j["copy"].is_string() && fs::exists(j["copy"].get<std::string>()))
    {
        std::string copy = j["copy"];
        Inspector_LoadProjectFromPath(inspector, copy.c_str());
        std::string scene = j.value("scene", std::string());
        if (!scene.empty())
            UseScenePaths(inspector, scene); // unsaved changes to this scene: Ctrl+S saves them to it
        else
            inspector->savePath[0] = '\0'; // still never saved: Save asks where
        std::error_code ec;
        fs::remove(copy, ec);
        opened = scene.empty() ? "the unsaved scene" : scene;
        if (fromStart)
            opened += " (with the changes you had not saved: Ctrl+S saves them)";
    }
    if (j.contains("header") && j["header"].is_number_integer())
    {
        int h = j["header"];
        if (h >= 0 && h < inspector->headerCount)
            inspector->curHeader = h;
    }
    if (sViewCam && j.contains("cam") && j["cam"].is_array() && j["cam"].size() == 6)
    {
        sViewCam->pos = { j["cam"][0], j["cam"][1], j["cam"][2] };
        sViewCam->rot = { j["cam"][3], j["cam"][4], j["cam"][5] };
        sViewCam->prevPos = sViewCam->pos;
        sViewCam->prevRot = sViewCam->rot;
    }
    if (sViewCam && j.contains("fov") && j["fov"].is_number())
        sViewCam->fov = j["fov"];
    if (sViewCam && j.contains("ortho") && j["ortho"].is_boolean())
        sViewCam->orthographic = j["ortho"];
    if (j.contains("tab") && j["tab"].is_number_integer())
        inspector->tab = j["tab"];
    UiState_Apply(j, inspector);

    if (fromStart && opened.empty())
    {
        std::string starter = SetUpStarterScene(inspector);
        if (!starter.empty())
        {
            Status_Set(STATUS_INFO, "New project: " + starter + " has the ground, a camera and the player. Press Play "
                                    "(arrow keys walk, Space jumps).");
            return;
        }
    }

    if (fromStart)
    {
        if (opened.empty())
            Status_Set(STATUS_INFO, "Opened " + Project_Name(kGame) + " (no scene was open last time).");
        else if (!inspector->currentMap)
            Status_Set(STATUS_WARNING, "Could not open " + opened + ": use File > Open Scene.");
        else
            Status_Set(STATUS_INFO, "Opened " + Project_Name(kGame) + " as you left it: " + opened + ", header " +
                                        std::to_string(inspector->curHeader) + ".");
        return;
    }

    if (opened.empty())
        Status_Set(STATUS_INFO, "Reloaded (no scene was open).");
    else if (!inspector->currentMap)
        Status_Set(STATUS_WARNING, "Reloaded, but " + opened + " did not open: use Open Recent.");
    else
        Status_Set(STATUS_INFO, "Reloaded: saved and opened " +
                                    (inspector->sceneName[0] ? std::string(inspector->sceneName) : opened) +
                                    " again, header " + std::to_string(inspector->curHeader) + ", same view.");
}

static void UpdateReload(Inspector* inspector)
{
    static CodeSnapshot sBase = ScanGameCode();
    static bool sNoted = false;
    if (!sNoted)
    {
        sNoted = true;
        Shell_Note("auto reload watches " + std::to_string(sBase.count) + " code files in " + kGame +
                   (sAutoReload ? "" : " (Auto Reload is off)") + "; newest " + sBase.newestFile + " at " +
                   std::to_string(sBase.newest));
    }
    // back in the editor: what it sees now, for the log (once per return)
    static bool sWasFocused = true;
    bool focused = IsWindowFocused();
    if (focused && !sWasFocused)
    {
        CodeSnapshot now = ScanGameCode();
        Shell_Note("back in the editor: " + std::to_string(now.count) + " code files, newest " + now.newestFile +
                   " at " + std::to_string(now.newest) + (now != sBase ? " (changed)" : " (the same as before)"));
    }
    sWasFocused = focused;
    static double sNextScan = 0.0, sChangedAt = -1.0;
    static long long sExeBefore = 0;
    double now = ImGui::GetTime();

    int state = sReload;
    if (state == BUILD_OK || state == BUILD_FAILED)
    {
        Shell_Note(state == BUILD_OK ? "reload build: ok" : "reload build: failed");
        sReload = BUILD_IDLE;
        if (state == BUILD_FAILED)
            Status_Set(STATUS_ERROR, "Build failed: " + FirstError(ReadFile(kReloadLog)));
        else if (!sReloadForced && FileTime(kEditorExe) == sExeBefore)
            Status_Set(STATUS_INFO, "Game code built: nothing changed for the editor.");
        else
        {
            sRelaunchPending = true;
            if (!IsWindowFocused())
                Status_Set(STATUS_INFO, "Game code built: the editor starts again when you come back to it.");
        }
    }

    /* Start again only while the editor has focus, so it does not open over
     * the code editor on every save; the build itself runs in the background.
     * Code changed again since that build: build once more first. */
    if (sRelaunchPending && IsWindowFocused() && sReload == BUILD_IDLE && sChangedAt < 0.0)
    {
        sRelaunchPending = false;
        Shell_Note("relaunch: saving the session");
        SaveSession(inspector);
        Shell_Note("relaunch: session saved");
        Shell_Stage("auto reload: starting the new editor");
        Relaunch(); // returns only if it failed
        Status_Set(STATUS_ERROR, "Could not start the rebuilt editor: " + kEditorExe);
    }

    if (!sAutoReload || now < sNextScan)
        return;
    sNextScan = now + 1.0;

    Shell_Stage("auto reload: looking at the code files");
    CodeSnapshot snap = ScanGameCode();
    Shell_Stage("auto reload: looked at the code files");
    if (snap != sBase)
    {
        Shell_Note("game code changed (" + std::to_string(snap.count) + " files, newest " + snap.newestFile + ")");
        sBase = snap;
        sChangedAt = now; // wait for the saves to settle
        return;
    }
    if (sChangedAt >= 0.0 && now - sChangedAt >= 0.5 && sReload == BUILD_IDLE)
    {
        sChangedAt = -1.0;
        Shell_Stage("auto reload: starting the build");
        sExeBefore = FileTime(kEditorExe);
        StartReloadBuild(false);
    }
}

// The Reload button: build (if anything changed) and start again where we are.
static void ReloadNow()
{
    StartReloadBuild(true);
}

/* ---------- each project's last state, for the start screen ---------- */

/* Kept in nengine/.editor_state/, not in editor/build/: the build folder is
 * emptied when the editor is built for another project.
 *   projects.json               the recent projects
 *   sessions/<project>.json     its scene, header, view and tab when it was left
 *   sessions/<project>_unsaved.nproj   its scene as it was, if it had unsaved changes
 *   launch.json                 the project the next start opens at once (a switch) */
static const std::string kStateDir = kTop + "/.editor_state";

static std::string SessionKey(const std::string& game)
{
    std::error_code ec;
    std::string k = fs::weakly_canonical(game, ec).string();
    if (ec || k.empty())
        k = game;
    for (char& c : k)
        if (!isalnum((unsigned char)c))
            c = '_';
    return k;
}

static std::string SessionFile(const std::string& game)
{
    return kStateDir + "/sessions/" + SessionKey(game) + ".json";
}

static bool SameFolder(const std::string& a, const std::string& b)
{
    std::error_code ec;
    bool same = fs::equivalent(a, b, ec);
    return !ec && same;
}

/* The engine's stand-in project (template/none): the editor is built for it
 * when no game project is picked yet (a new copy of the engine). It only shows
 * the start screen, and is never listed or opened. */
static bool IsStandIn()
{
    return SameFolder(kGame, kTop + "/template/none");
}

// where New Project puts a project by default: next to this one, or in the home folder
static std::string DefaultProjectParent()
{
    if (!IsStandIn())
        return fs::path(kGame).parent_path().string();
    const char* home = getenv("HOME");
    return home ? std::string(home) : kTop;
}

struct RecentProject
{
    std::string path;
    std::string name;
    long long opened = 0; // seconds since 1970
};

static std::vector<RecentProject> Recent_Read()
{
    std::vector<RecentProject> list;
    try
    {
        json j = json::parse(ReadFile(kStateDir + "/projects.json"));
        if (j.contains("projects") && j["projects"].is_array())
            for (const json& p : j["projects"])
            {
                RecentProject r;
                r.path = p.value("path", std::string());
                r.name = p.value("name", std::string());
                r.opened = p.value("opened", 0LL);
                if (!r.path.empty())
                    list.push_back(r);
            }
    }
    catch (...)
    {
    }
    return list;
}

static void Recent_Write(const std::vector<RecentProject>& list)
{
    std::error_code ec;
    fs::create_directories(kStateDir, ec);
    json arr = json::array();
    for (const RecentProject& r : list)
        arr.push_back({ { "path", r.path }, { "name", r.name }, { "opened", r.opened } });
    WriteFile(kStateDir + "/projects.json", json{ { "projects", arr } }.dump(2) + "\n");
}

// The project goes to the top of the list (and gets its current name).
static void Recent_Touch(const std::string& game)
{
    std::vector<RecentProject> list = Recent_Read();
    for (size_t i = 0; i < list.size();)
        if (list[i].path == game || SameFolder(list[i].path, game))
            list.erase(list.begin() + i);
        else
            i++;
    RecentProject r;
    r.path = game;
    r.name = Project_Name(game);
    r.opened = (long long)time(nullptr);
    list.insert(list.begin(), r);
    if (list.size() > 12)
        list.resize(12);
    Recent_Write(list);
}

static void Recent_Remove(const std::string& game)
{
    std::vector<RecentProject> list = Recent_Read();
    for (size_t i = 0; i < list.size();)
        if (list[i].path == game)
            list.erase(list.begin() + i);
        else
            i++;
    Recent_Write(list);
}

static void AddView(json& j, Inspector* inspector)
{
    j["header"] = inspector->curHeader;
    j["tab"] = inspector->tab;
    if (sViewCam)
    {
        j["cam"] = { sViewCam->pos.x, sViewCam->pos.y, sViewCam->pos.z, sViewCam->rot.x, sViewCam->rot.y, sViewCam->rot.z };
        j["fov"] = sViewCam->fov;
        j["ortho"] = sViewCam->orthographic;
    }
    UiState_Save(j, inspector);
}

/* The project as it is now, for the next time it is opened: when the editor
 * closes or another project opens. The scene file is not written: changes not
 * saved go to a copy, and come back (still to be saved) next time. */
static void SaveProjectState(Inspector* inspector)
{
    std::error_code ec;
    fs::create_directories(kStateDir + "/sessions", ec);
    json j = json::object();
    if (inspector->currentMap)
    {
        std::string copy = kStateDir + "/sessions/" + SessionKey(kGame) + "_unsaved.nproj";
        bool sceneFile = inspector->savePath[0] && fs::exists(inspector->savePath);
        bool changed = false;
        if (Inspector_WriteProjectTo(inspector, copy.c_str()))
            changed = !sceneFile || ReadFile(copy) != ReadFile(inspector->savePath);
        if (changed)
        {
            j["copy"] = copy;
            if (inspector->sceneName[0])
                j["scene"] = std::string(inspector->sceneName);
        }
        else
        {
            fs::remove(copy, ec);
            if (sceneFile)
                j["open"] = std::string(inspector->savePath);
        }
    }
    AddView(j, inspector);
    WriteFile(SessionFile(kGame), j.dump() + "\n");
}

// The project's last state, opened on the next frame (RestoreSession).
static void OpenProjectState()
{
    try
    {
        sPendingSession = json::parse(ReadFile(SessionFile(kGame)));
    }
    catch (...)
    {
        sPendingSession = json::object(); // never left before: nothing to open, but say so
    }
    sPendingFromStart = true;
    Recent_Touch(kGame);
}

// The next start opens this project at once (after the editor is built for it).
static void WriteLaunch(const std::string& game)
{
    std::error_code ec;
    fs::create_directories(kStateDir, ec);
    WriteFile(kStateDir + "/launch.json", json{ { "open", game } }.dump() + "\n");
}

static bool sStartScreen = false;    // the start screen is up
static bool sStartFromMenu = false;  // ... opened from the Project menu, over an open project
static std::string sStartError;

void Project_Startup(Inspector* inspector, EditorCamera* viewCam)
{
    (void)inspector;
    sViewCam = viewCam;
    // this editor's project for the builds it starts (Play, reload): after a
    // switch the environment can still hold the old one's GAME (from make e)
#ifdef _WIN32
    _putenv_s("GAME", kGame.c_str());
#else
    setenv("GAME", kGame.c_str(), 1);
#endif
    UiState_LoadWindow(WindowFile()); // the window as it was left

    if (IsStandIn())
    {
        sStartScreen = true; // no project yet: New Project or Open Project
        return;
    }

    // after an auto reload: straight back in
    std::string path = kReloadDir + "/session.json";
    if (fs::exists(path))
    {
        try
        {
            sPendingSession = json::parse(ReadFile(path));
        }
        catch (...)
        {
            sPendingSession = nullptr;
        }
        std::error_code ec;
        fs::remove(path, ec); // once
        Recent_Touch(kGame);
        return;
    }

    // after a switch from the start screen (or Open/New Project): this project, as it was left
    std::string launch = kStateDir + "/launch.json";
    if (fs::exists(launch))
    {
        std::string open;
        try
        {
            open = json::parse(ReadFile(launch)).value("open", std::string());
        }
        catch (...)
        {
        }
        std::error_code ec;
        fs::remove(launch, ec);
        if (!open.empty() && SameFolder(open, kGame))
        {
            OpenProjectState();
            return;
        }
    }

    sStartScreen = true;
    Recent_Touch(kGame); // the project this editor is built for is always on the list
}

void Project_Shutdown(Inspector* inspector)
{
    UiState_SaveWindow(WindowFile());
    if (sStartScreen && !sStartFromMenu)
        return; // closed on the start screen: the project's last state stays as it was
    SaveProjectState(inspector);
}

/* ---------- Play: build the game and start it in the open scene ---------- */

static std::atomic<int> sPlay{ BUILD_IDLE };
static const std::string kPlayLog = kTop + "/.editor_play.log";
static std::string sPlayArgs;
static std::string sPlayExtra; // Project_PlayCutscene: --spawn/--cutscene for the next Play

static void StartPlay(Inspector* inspector)
{
    if (sPlay == BUILD_RUNNING)
        return;
    sPlayArgs.clear();
    std::string extra = sPlayExtra;
    sPlayExtra.clear();
    std::string where = "its start scene (config/game.h)";
    if (inspector->sceneName[0] && inspector->currentMap)
    {
        Project_SaveScene(inspector); // the game loads the exported .nscene
        std::vector<SceneRow> rows = SceneTable_Read(kGame);
        for (size_t i = 0; i < rows.size(); i++)
            if (rows[i].name == inspector->sceneName)
            {
                sPlayArgs = " --scene " + std::to_string(i) + " --header " + std::to_string(inspector->curHeader) + extra;
                where = std::string(inspector->sceneName) + ", header " + std::to_string(inspector->curHeader);
            }
    }
    sPlay = BUILD_RUNNING;
    Status_Set(STATUS_INFO, "Building the game to play " + where + "...");
    std::string cmd = "cd '" + kTop + "' && make p > '" + kPlayLog + "' 2>&1";
    std::thread([cmd]() {
        int rc = Shell_Run(cmd);
        sPlay = (rc == 0) ? BUILD_OK : BUILD_FAILED;
    }).detach();
}

void Project_PlayCutscene(Inspector* inspector, int cutscene, int spawn)
{
    sPlayExtra = " --cutscene " + std::to_string(cutscene);
    if (spawn >= 0)
        sPlayExtra += " --spawn " + std::to_string(spawn);
    StartPlay(inspector);
}

static void UpdatePlay()
{
    int state = sPlay;
    if (state == BUILD_FAILED)
    {
        sPlay = BUILD_IDLE;
        Status_Set(STATUS_ERROR, "Game build failed: " + FirstError(ReadFile(kPlayLog)));
    }
    else if (state == BUILD_OK)
    {
        sPlay = BUILD_IDLE;
        // the game finds its shaders from platform/pc
        std::string cmd = "cd '" + kTop + "/platform/pc' && ./build/game" + sPlayArgs + " >> '" + kPlayLog + "' 2>&1 &";
        if (Shell_Run(cmd) == 0)
            Status_Set(STATUS_INFO, "Game started" + (sPlayArgs.empty() ? std::string() : " (" + sPlayArgs.substr(1) + ")") + ". Its log: " + kPlayLog);
        else
            Status_Set(STATUS_ERROR, "Could not start the game: " + kTop + "/platform/pc/build/game");
    }
}

/* ---------- new project ---------- */

/* A copy of this project without its scenes and templates: its actors, tables,
 * objects, textures and audio, and one empty first scene. */
/* A new project from the engine's template/: common (tables, input, a font)
 * and, for the starter, a player (a cylinder you can steer) and a plane for
 * the first scene's map. Nothing comes from the open project. */
static const std::string kTemplates = kTop + "/template";
static const std::string kStarterMark = ".nengine_starter"; // set up the first scene on first open

static bool CreateProject(const std::string& parent, const std::string& name, const std::string& firstScene,
                          bool starter, std::string& error)
{
    std::string dst = parent + "/" + name;
    std::error_code ec;
    if (fs::exists(dst))
    {
        error = dst + " already exists.";
        return false;
    }
    if (!fs::is_directory(kTemplates + "/common"))
    {
        error = "The engine's template folder is missing: " + kTemplates;
        return false;
    }

    const fs::copy_options rec = fs::copy_options::recursive | fs::copy_options::overwrite_existing;
    fs::create_directories(dst + "/config", ec);
    fs::create_directories(dst + "/actors", ec);
    fs::create_directories(dst + "/assets/objects", ec);
    fs::create_directories(dst + "/assets/textures", ec); // images: the HUD editor's Import image...
    fs::create_directories(dst + "/assets/scenes/" + firstScene, ec);
    fs::create_directories(dst + "/assets/templates", ec);
    if (!ec)
        fs::copy(kTemplates + "/common", dst, rec, ec);
    if (!ec && starter)
    {
        for (const char* part : { "actors", "tables", "assets" })
        {
            fs::copy(kTemplates + "/starter/" + part, dst + "/" + part, rec, ec);
            if (ec)
                break;
        }
        if (!ec)
            fs::copy_file(kTemplates + "/starter/map/ground.nmap",
                          dst + "/assets/scenes/" + firstScene + "/" + firstScene + ".nmap",
                          fs::copy_options::overwrite_existing, ec);
        if (!ec)
            WriteFile(dst + "/" + kStarterMark, firstScene + "\n");
    }
    if (ec)
    {
        error = "Copy failed: " + ec.message();
        return false;
    }

    WriteFile(dst + "/tables/scene_table.h", "DEFINE_SCENE(" + SceneId(firstScene) + ", " + firstScene + ")\n");
    GameConfig config;
    config.start.scene = SceneId(firstScene);
    config.test = config.start;
    WriteFile(dst + "/config/game.h", GameHeader(config));
    json j = { { "name", name }, { "format", 1 } };
    WriteFile(dst + "/project.json", j.dump(4) + "\n");
    return true;
}

/* ---------- UI ---------- */

enum PendingKind { PENDING_NONE, PENDING_OPEN_SCENE, PENDING_NEW_SCENE, PENDING_SWITCH };
static PendingKind sPending = PENDING_NONE;
static std::string sPendingArg;
static bool sAskSave = false;

static bool sOpenNewScene = false;
static bool sOpenNewProject = false;
static bool sShowSettings = false;
static char sNewSceneName[64] = "";
static std::string sNewSceneError;

static char sProjName[64] = "";
static char sProjParent[512] = "";
static char sProjScene[64] = "scene_main";
static int sProjTemplate = 1; // 0: empty, 1: starter (ground + a player)
static std::string sProjError;

static char sSetName[64] = "";
static GameConfig sSetConfig;
static std::string sSetStatus;

static void RunPending(Inspector* inspector)
{
    switch (sPending)
    {
        case PENDING_OPEN_SCENE:
            OpenScene(inspector, sPendingArg);
            break;
        case PENDING_NEW_SCENE:
        {
            std::error_code ec;
            fs::create_directories(SceneDir(sPendingArg), ec);
            SceneTable_Add(kGame, sPendingArg);
            ResetScene(inspector);
            UseScenePaths(inspector, sPendingArg);
            Status_Set(STATUS_INFO, "New scene " + sPendingArg + ": export its map from Blender with the same name, or Import Map.");
            break;
        }
        case PENDING_SWITCH:
            SaveProjectState(inspector); // this one opens as it was, next time
            WriteLaunch(sPendingArg);    // the new one opens at once after its build
            StartSwitch(sPendingArg);
            break;
        default:
            break;
    }
    sPending = PENDING_NONE;
}

// Asks to save the open scene first, if there is one.
static void Request(Inspector* inspector, PendingKind kind, const std::string& arg)
{
    sPending = kind;
    sPendingArg = arg;
    if (inspector->currentMap)
        sAskSave = true;
    else
        RunPending(inspector);
}

static void OpenSettings()
{
    CopyText(sSetName, sizeof(sSetName), Project_Name(kGame));
    sSetConfig = GameConfig_Read(kGame);
    sSetStatus.clear();
    sShowSettings = true;
}

// Scene > Set as Test Start: the open scene and its current header. (The start
// scene itself is set in Project Settings.)
static void SetTestStartFromScene(Inspector* inspector)
{
    GameConfig config = GameConfig_Read(kGame);
    StartPoint& p = config.test;
    std::string id = SceneId(inspector->sceneName);
    for (const SceneRow& row : SceneTable_Read(kGame))
        if (row.name == inspector->sceneName)
            id = row.id;
    p.scene = id;
    p.header = inspector->curHeader;
    config.testOn = true;

    if (!GameConfig_Write(kGame, config))
    {
        Status_Set(STATUS_ERROR, "Could not write config/game.h.");
        return;
    }
    Status_Set(STATUS_INFO, std::string("Test start") + ": " + inspector->sceneName + ", header " +
                                std::to_string(inspector->curHeader) + ". The game uses it from its next build.");
    // the settings window shows it too, keeping its unsaved name
    sSetConfig = config;
}

/* A small check mark in the text's place: the font has no such glyph. */
static void CheckMark(bool ok)
{
    float h = ImGui::GetTextLineHeight();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (ok)
    {
        ImU32 col = IM_COL32(90, 210, 110, 255);
        dl->AddLine(ImVec2(p.x + h * 0.15f, p.y + h * 0.55f), ImVec2(p.x + h * 0.4f, p.y + h * 0.8f), col, 2.0f);
        dl->AddLine(ImVec2(p.x + h * 0.4f, p.y + h * 0.8f), ImVec2(p.x + h * 0.85f, p.y + h * 0.2f), col, 2.0f);
    }
    else
    {
        ImU32 col = IM_COL32(230, 90, 80, 255);
        dl->AddLine(ImVec2(p.x + h * 0.2f, p.y + h * 0.2f), ImVec2(p.x + h * 0.8f, p.y + h * 0.8f), col, 2.0f);
        dl->AddLine(ImVec2(p.x + h * 0.8f, p.y + h * 0.2f), ImVec2(p.x + h * 0.2f, p.y + h * 0.8f), col, 2.0f);
    }
    ImGui::Dummy(ImVec2(h, h));
    ImGui::SameLine();
}

void Project_DrawFileMenuItems(Inspector* inspector)
{
    if (ImGui::MenuItem("New Scene..."))
    {
        sNewSceneName[0] = '\0';
        sNewSceneError.clear();
        sOpenNewScene = true;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("An empty scene: what is open now is closed (you are asked to save it first).");

    if (ImGui::BeginMenu("Open Scene"))
    {
        std::vector<SceneRow> rows = SceneTable_Read(kGame);
        if (rows.empty())
            ImGui::MenuItem("(no scenes)", NULL, false, false);
        for (const SceneRow& row : rows)
        {
            bool hasScene = fs::exists(ScenePath(row.name, ".nscene"));
            bool hasMap = fs::exists(ScenePath(row.name, ".nmap"));
            bool current = row.name == inspector->sceneName;
            ImGui::PushID(row.name.c_str());
            CheckMark(hasScene);
            std::string label = row.name + (hasScene ? "" : hasMap ? "   (not saved yet)" : "   (no map yet)");
            if (ImGui::MenuItem(label.c_str(), NULL, current))
                Request(inspector, PENDING_OPEN_SCENE, row.name);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip(hasScene ? "assets/scenes/%s/%s.nscene is there: the game can load it"
                                           : "No assets/scenes/%s/%s.nscene yet: save the scene (with a map) to make it",
                                  row.name.c_str(), row.name.c_str());
            ImGui::PopID();
        }
        ImGui::EndMenu();
    }
}

void Project_DrawMenus(Inspector* inspector)
{
    if (ImGui::BeginMenu("Project"))
    {
        ImGui::TextDisabled("%s", Project_Name(kGame).c_str());
        ImGui::TextDisabled("%s", kGame.c_str());
        GameConfig config = GameConfig_Read(kGame);
        if (config.testOn)
        {
            ImGui::TextColored(ImVec4(1, 0.75f, 0.2f, 1), "Test start on: %s", config.test.scene.c_str());
            if (ImGui::MenuItem("Turn Test Start Off"))
            {
                config.testOn = false;
                if (GameConfig_Write(kGame, config))
                    Status_Set(STATUS_INFO, "Test start off: the game starts at its start scene.");
                else
                    Status_Set(STATUS_ERROR, "Could not write config/game.h.");
                sSetConfig.testOn = false;
            }
        }
        ImGui::Separator();

        if (ImGui::MenuItem("Start Screen..."))
        {
            sStartScreen = true;
            sStartFromMenu = true;
            sStartError.clear();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Recent projects: open another one (this one is kept as it is).");
        if (ImGui::MenuItem("Project Settings..."))
            OpenSettings();
        if (ImGui::MenuItem("New Project..."))
        {
            sProjName[0] = '\0';
            CopyText(sProjParent, sizeof(sProjParent), DefaultProjectParent());
            sProjError.clear();
            sOpenNewProject = true;
        }
        if (ImGui::MenuItem("Open Project..."))
        {
            nfdchar_t* path = NULL;
            if (NFD_PickFolder(&path, NULL) == NFD_OKAY)
            {
                std::string dir = path;
                NFD_FreePath(path);
                if (!IsGameFolder(dir))
                    Status_Set(STATUS_ERROR, dir + " is not a game project (no tables/scene_table.h).");
                else if (dir.find(' ') != std::string::npos)
                    Status_Set(STATUS_ERROR, "The project's path cannot have spaces: " + dir);
                else if (fs::equivalent(dir, kGame))
                    Status_Set(STATUS_INFO, "That project is already open.");
                else
                    Request(inspector, PENDING_SWITCH, dir);
            }
        }
        if (ImGui::MenuItem("Show in Finder"))
            Shell_Open(kGame);
        ImGui::Separator();
        ImGui::MenuItem("Auto Reload Game Code", NULL, &sAutoReload);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("When a file in actors/, tables/ or config/ is saved, the editor builds\n"
                              "itself again: it saves the scene and opens it again, with the same header and view.");
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Scene"))
    {
        if (inspector->sceneName[0])
            ImGui::TextDisabled("%s", inspector->sceneName);
        else
            ImGui::TextDisabled("(no scene)");
        ImGui::Separator();

        bool hasScene = inspector->sceneName[0] != '\0';
        if (ImGui::MenuItem("Import Map...", NULL, false, hasScene))
            ImportMap(inspector);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Copies a Blender .nmap into this scene as %s.nmap.\nBlender's exporter can also write it there itself.",
                              hasScene ? inspector->sceneName : "<scene>");

        bool mapThere = hasScene && fs::exists(ScenePath(inspector->sceneName, ".nmap"));
        if (ImGui::MenuItem("Reload Map", NULL, false, mapThere))
        {
            LoadMap(inspector, ScenePath(inspector->sceneName, ".nmap"));
            Status_Set(STATUS_INFO, "Map reloaded");
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("After a new export from Blender.");

        ImGui::Separator();
        // the real start scene is set in Project Settings only
        if (ImGui::MenuItem("Set as Test Start", NULL, false, hasScene))
            SetTestStartFromScene(inspector);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("A debug start: the game starts here instead of the start scene\n"
                              "until the test start is turned off (Project menu or Project Settings).\n"
                              "The start scene itself is set in Project > Project Settings.");

        ImGui::Separator();
        if (ImGui::MenuItem("Save", "Ctrl+S", false, inspector->currentMap != NULL))
            Project_SaveScene(inspector);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Saves the scene and exports it for the game.");
        if (hasScene && ImGui::MenuItem("Show in Finder"))
            Shell_Open(SceneDir(inspector->sceneName));
        ImGui::EndMenu();
    }

    bool reloading = sReload == BUILD_RUNNING;
    if (ImGui::MenuItem(reloading ? "Reloading..." : "Reload", NULL, false, !reloading))
        ReloadNow();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Saves the scene, builds the editor with the game's code and starts it\n"
                          "again: the scene opens again with the same header and view.");

    bool playing = sPlay == BUILD_RUNNING;
    if (ImGui::MenuItem(playing ? "Building..." : "Play", NULL, false, !playing))
        StartPlay(inspector);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Saves the scene, builds the game and starts it here:\n"
                          "this scene and its current header (not config/game.h).");

}

static void DrawNewScene()
{
    if (sOpenNewScene)
    {
        ImGui::OpenPopup("New Scene");
        sOpenNewScene = false;
    }
    if (!ImGui::BeginPopupModal("New Scene", NULL, ImGuiWindowFlags_AlwaysAutoResize))
        return;

    ImGui::Text("Name (lowercase, digits and _), e.g. scene_forest");
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(320);
    bool enter = ImGui::InputText("##name", sNewSceneName, sizeof(sNewSceneName), ImGuiInputTextFlags_EnterReturnsTrue);

    // what it makes, checked as you type
    std::string typed = sNewSceneName;
    const char* shown = typed.empty() ? "<name>" : typed.c_str();
    bool valid = ValidName(sNewSceneName);
    bool notTaken = true;
    for (const SceneRow& row : SceneTable_Read(kGame))
        notTaken &= row.name != typed && row.id != SceneId(typed);
    bool folderFree = typed.empty() || !fs::exists(SceneDir(typed));

    ImGui::Spacing();
    CheckMark(valid);
    ImGui::Text(valid ? "A good name" : "Lowercase letters, digits and _, starting with a letter");
    CheckMark(valid && notTaken);
    ImGui::Text("DEFINE_SCENE(%s, %s)", typed.empty() ? "SCENE_<NAME>" : SceneId(typed).c_str(), shown);
    ImGui::SameLine();
    ImGui::TextDisabled(notTaken ? "in tables/scene_table.h" : "is already in tables/scene_table.h");
    CheckMark(valid);
    ImGui::Text("assets/scenes/%s/%s.nscene", shown, shown);
    if (!folderFree)
    {
        ImGui::SameLine();
        ImGui::TextDisabled("(the folder is already there: its files are used)");
    }
    ImGui::TextDisabled("The .nscene is written when you save, once the scene has a map.");
    if (!sNewSceneError.empty())
        ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "%s", sNewSceneError.c_str());

    if (ImGui::Button("Create") || enter)
    {
        std::string name = sNewSceneName;
        bool taken = false;
        for (const SceneRow& row : SceneTable_Read(kGame))
            taken |= row.name == name || row.id == SceneId(name);
        if (!ValidName(sNewSceneName))
            sNewSceneError = "Use lowercase letters, digits and _, starting with a letter.";
        else if (taken)
            sNewSceneError = name + " is already in the scene table (File > Open Scene).";
        else
        {
            sPendingArg = name;
            ImGui::CloseCurrentPopup();
            sNewSceneError = "\x01"; // create once the popup is closed
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel"))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

static void DrawNewProject(Inspector* inspector)
{
    if (sOpenNewProject)
    {
        ImGui::OpenPopup("New Project");
        sOpenNewProject = false;
    }
    if (!ImGui::BeginPopupModal("New Project", NULL, ImGuiWindowFlags_AlwaysAutoResize))
        return;

    ImGui::RadioButton("Starter", &sProjTemplate, 1);
    ImGui::SameLine();
    ImGui::TextDisabled("a plane to stand on and a cylinder you steer (arrow keys, Space jumps)");
    ImGui::RadioButton("Empty", &sProjTemplate, 0);
    ImGui::SameLine();
    ImGui::TextDisabled("no actors and no map: export a map from Blender first");
    ImGui::Spacing();
    ImGui::InputText("Name", sProjName, sizeof(sProjName));
    ImGui::InputText("Folder", sProjParent, sizeof(sProjParent));
    ImGui::SameLine();
    if (ImGui::Button("..."))
    {
        nfdchar_t* path = NULL;
        if (NFD_PickFolder(&path, sProjParent) == NFD_OKAY)
        {
            CopyText(sProjParent, sizeof(sProjParent), path);
            NFD_FreePath(path);
        }
    }
    ImGui::InputText("First scene", sProjScene, sizeof(sProjScene));
    ImGui::TextDisabled("Creates %s/%s", sProjParent, sProjName[0] ? sProjName : "<name>");
    if (!sProjError.empty())
        ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "%s", sProjError.c_str());

    if (ImGui::Button("Create and Open"))
    {
        std::string name = sProjName;
        std::string parent = sProjParent;
        bool nameOk = !name.empty();
        for (char c : name)
            nameOk &= isalnum((unsigned char)c) || c == '_' || c == '-';
        if (!nameOk)
            sProjError = "Name: letters, digits, _ and - only.";
        else if (parent.find(' ') != std::string::npos)
            sProjError = "The folder's path cannot have spaces.";
        else if (!fs::is_directory(parent))
            sProjError = "No such folder: " + parent;
        else if (!ValidName(sProjScene))
            sProjError = "First scene: lowercase letters, digits and _, starting with a letter.";
        else if (CreateProject(parent, name, sProjScene, sProjTemplate == 1, sProjError))
        {
            ImGui::CloseCurrentPopup();
            Request(inspector, PENDING_SWITCH, parent + "/" + name);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel"))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

static std::string SceneNameOf(const std::vector<SceneRow>& rows, const std::string& id)
{
    for (const SceneRow& row : rows)
        if (row.id == id)
            return row.name;
    return id;
}

// One start's scene and header.
static void DrawStartPoint(const char* id, StartPoint& p, const std::vector<SceneRow>& rows, Inspector* inspector)
{
    ImGui::PushID(id);
    std::string name = SceneNameOf(rows, p.scene);
    if (ImGui::BeginCombo("Scene", p.scene.empty() ? "(none)" : name.c_str()))
    {
        for (const SceneRow& row : rows)
            if (ImGui::Selectable(row.name.c_str(), row.id == p.scene))
                p.scene = row.id;
        ImGui::EndCombo();
    }
    if (!p.scene.empty() && name == inspector->sceneName && ImGui::IsItemHovered())
        ImGui::SetTooltip("The scene open in the editor.");

    ImGui::InputInt("Header", &p.header);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The scene header (setup) to load, from 0.");
    if (p.header < 0)
        p.header = 0;
    if (p.header > 15)
        p.header = 15;
    if (!p.scene.empty() && name == inspector->sceneName)
    {
        ImGui::SameLine();
        if (p.header < inspector->headerCount)
            ImGui::TextDisabled("%s", inspector->headerNames[p.header][0] ? inspector->headerNames[p.header] : "");
        else
            ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "this scene has %d", inspector->headerCount);
    }

    ImGui::PopID();
}

static void DrawSettings(Inspector* inspector)
{
    if (!sShowSettings)
        return;
    ImGui::SetNextWindowSize(ImVec2(460, 0), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Project Settings", &sShowSettings, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::End();
        return;
    }

    ImGui::TextDisabled("%s", kGame.c_str());
    ImGui::InputText("Name", sSetName, sizeof(sSetName));

    std::vector<SceneRow> rows = SceneTable_Read(kGame);

    ImGui::SeparatorText("Start");
    DrawStartPoint("start", sSetConfig.start, rows, inspector);

    ImGui::SeparatorText("Test Start (debug)");
    ImGui::Checkbox("Active", &sSetConfig.testOn);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("While it is on, the game starts at the test start instead of the start.\n"
                          "For trying out a scene: turn it off for the real game.");
    if (sSetConfig.testOn)
    {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1, 0.75f, 0.2f, 1), "the game starts here");
    }
    ImGui::BeginDisabled(!sSetConfig.testOn);
    DrawStartPoint("test", sSetConfig.test, rows, inspector);
    ImGui::EndDisabled();
    if (ImGui::SmallButton("Copy from Start"))
        sSetConfig.test = sSetConfig.start;

    ImGui::SeparatorText("Frame Rate");
    auto fpsCombo = [](const char* label, int* fps) {
        ImGui::SetNextItemWidth(90);
        char cur[16];
        snprintf(cur, sizeof(cur), "%d fps", *fps);
        if (ImGui::BeginCombo(label, cur))
        {
            for (int v : { 60, 30 })
            {
                char name[16];
                snprintf(name, sizeof(name), "%d fps", v);
                if (ImGui::Selectable(name, *fps == v))
                    *fps = v;
            }
            ImGui::EndCombo();
        }
    };
    fpsCombo("PC", &sSetConfig.fpsPc);
    ImGui::SameLine();
    fpsCombo("Wii", &sSetConfig.fpsWii);
    ImGui::SameLine();
    fpsCombo("3DS", &sSetConfig.fps3ds);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The most frames a second the game draws on each platform.\n"
                          "The game runs on delta time: it moves at the same speed at 30,\n"
                          "and 30 gives each frame twice the time (a steady 30 beats an uneven 60).");

    ImGui::Separator();
    if (ImGui::Button("Save"))
    {
        json j = Project_ReadJson(kGame);
        j["name"] = std::string(sSetName);
        if (!j.contains("format"))
            j["format"] = 1;
        bool ok = WriteFile(kGame + "/project.json", j.dump(4) + "\n");
        if (ok && !sSetConfig.start.scene.empty())
        {
            GameConfig now = GameConfig_Read(kGame); // the HUD Editor's names, as they are now
            sSetConfig.hudTop = now.hudTop;
            sSetConfig.hudBottom = now.hudBottom;
            ok = GameConfig_Write(kGame, sSetConfig);
        }
        sSetStatus = ok ? "Saved. The game uses it from its next build." : "Could not write the project's files.";
    }
    if (!sSetStatus.empty())
    {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", sSetStatus.c_str());
    }
    ImGui::End();
}

static void DrawAskSave(Inspector* inspector)
{
    if (sAskSave)
    {
        ImGui::OpenPopup("Save Scene?");
        sAskSave = false;
    }
    if (!ImGui::BeginPopupModal("Save Scene?", NULL, ImGuiWindowFlags_AlwaysAutoResize))
        return;

    ImGui::Text("Save %s first?", inspector->sceneName[0] ? inspector->sceneName : "the open scene");
    if (sPending == PENDING_SWITCH)
        ImGui::TextDisabled("The editor is rebuilt for %s and starts again.", fs::path(sPendingArg).filename().string().c_str());

    bool run = false;
    if (ImGui::Button("Save"))
    {
        Project_SaveScene(inspector);
        run = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Don't Save"))
        run = true;
    ImGui::SameLine();
    if (ImGui::Button("Cancel"))
    {
        sPending = PENDING_NONE;
        ImGui::CloseCurrentPopup();
    }
    if (run)
    {
        ImGui::CloseCurrentPopup();
        RunPending(inspector);
    }
    ImGui::EndPopup();
}

static void DrawBuild()
{
    int state = sBuild;
    if (state == BUILD_IDLE)
        return;
    if (state == BUILD_OK)
    {
        Relaunch(); // returns only if it failed
        sBuild = BUILD_FAILED;
        return;
    }

    if (!ImGui::IsPopupOpen("Opening Project"))
        ImGui::OpenPopup("Opening Project");
    ImGui::SetNextWindowSize(ImVec2(640, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Opening Project", NULL, 0))
        return;

    ImGui::Text("%s", sBuildGame.c_str());
    if (state == BUILD_RUNNING)
    {
        static const char* dots[] = { "", ".", "..", "..." };
        ImGui::Text("Building the editor for this project%s", dots[(int)(ImGui::GetTime() * 2) % 4]);
        ImGui::TextDisabled("The editor starts again when it is done.");
    }
    else
    {
        ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "The build failed. Log: %s", kBuildLog.c_str());
        ImGui::TextDisabled("This editor stays on %s; the next make builds the new project.", kGame.c_str());
        std::string tail = LogTail(14);
        ImGui::InputTextMultiline("##log", (char*)tail.c_str(), tail.size() + 1, ImVec2(-1, 220), ImGuiInputTextFlags_ReadOnly);
        if (ImGui::Button("Go back to this project"))
        {
            Shell_Run("cd '" + kTop + "' && make game GAME='" + kGame + "' > /dev/null 2>&1");
            sBuild = BUILD_IDLE;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Close"))
        {
            sBuild = BUILD_IDLE;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndPopup();
}

static std::string WhenText(long long t)
{
    if (t <= 0)
        return "";
    time_t tt = (time_t)t;
    struct tm when = *localtime(&tt);
    time_t nowT = time(nullptr);
    struct tm now = *localtime(&nowT);
    char buf[64];
    if (when.tm_year == now.tm_year && when.tm_yday == now.tm_yday)
        strftime(buf, sizeof(buf), "today %H:%M", &when);
    else if (when.tm_year == now.tm_year && when.tm_yday == now.tm_yday - 1)
        strftime(buf, sizeof(buf), "yesterday %H:%M", &when);
    else
        strftime(buf, sizeof(buf), "%d.%m.%Y", &when);
    return buf;
}

static void OpenFromStart(Inspector* inspector, const std::string& game)
{
    sStartError.clear();
    if (!IsGameFolder(game))
    {
        sStartError = game + " is not there any more (or has no tables/scene_table.h).";
        return;
    }
    if (game.find(' ') != std::string::npos)
    {
        sStartError = "The project's path cannot have spaces: " + game;
        return;
    }
    if (SameFolder(game, kGame))
    {
        bool fromMenu = sStartFromMenu;
        sStartScreen = false;
        sStartFromMenu = false;
        if (!fromMenu)
            OpenProjectState(); // as it was left (from the menu it is still open as it is)
        return;
    }
    if (inspector->currentMap)
        SaveProjectState(inspector);
    sStartScreen = false;
    sStartFromMenu = false;
    WriteLaunch(game);
    StartSwitch(game); // "Opening Project": the editor is built for it and starts again
}

static void DrawStartScreen(Inspector* inspector)
{
    if (!sStartScreen)
        return;

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.16f, 0.16f, 0.18f, 1.0f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::Begin("##StartScreen", nullptr, flags);
    ImGui::PopStyleColor();

    float panelW = std::min(620.0f, vp->Size.x - 40.0f);
    float left = (vp->Size.x - panelW) * 0.5f;

    // title
    ImGui::SetCursorPosY(vp->Size.y * 0.14f);
    ImGui::SetWindowFontScale(2.6f);
    const char* title = "nEngine Editor";
    ImGui::SetCursorPosX((vp->Size.x - ImGui::CalcTextSize(title).x) * 0.5f);
    ImGui::TextUnformatted(title);
    ImGui::SetWindowFontScale(1.0f);
    const char* sub = "Wii  -  3DS  -  PC";
    ImGui::SetCursorPosX((vp->Size.x - ImGui::CalcTextSize(sub).x) * 0.5f);
    ImGui::TextDisabled("%s", sub);
    ImGui::Dummy(ImVec2(0, 24));

    // recent projects
    ImGui::SetCursorPosX(left);
    float listH = std::max(160.0f, std::min(420.0f, vp->Size.y * 0.45f));
    ImGui::BeginChild("##recent", ImVec2(panelW, listH), ImGuiChildFlags_Borders);
    ImGui::TextDisabled("Recent Projects");
    ImGui::Separator();

    std::vector<RecentProject> list = Recent_Read();
    std::string open, remove;
    float rowH = ImGui::GetTextLineHeightWithSpacing() * 2.0f + 6.0f;
    for (size_t i = 0; i < list.size(); i++)
    {
        const RecentProject& r = list[i];
        bool there = IsGameFolder(r.path);
        bool built = SameFolder(r.path, kGame);
        ImGui::PushID((int)i);
        ImVec2 start = ImGui::GetCursorScreenPos();
        ImGui::SetNextItemAllowOverlap();
        if (ImGui::Selectable("##row", false, 0, ImVec2(0, rowH)) && there)
            open = r.path;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(there ? (built ? "Open it as you left it" : "The editor is built for it, then opens it as you left it")
                                    : "This folder is not there any more");
        ImVec2 end = ImGui::GetCursorScreenPos();

        ImGui::SetCursorScreenPos(ImVec2(start.x + 8, start.y + 3));
        if (there)
            ImGui::TextUnformatted((r.name.empty() ? fs::path(r.path).filename().string() : r.name).c_str());
        else
            ImGui::TextDisabled("%s (not found)", r.name.c_str());
        ImGui::SetCursorScreenPos(ImVec2(start.x + 8, start.y + 3 + ImGui::GetTextLineHeightWithSpacing()));
        ImGui::TextDisabled("%s", r.path.c_str());

        std::string when = WhenText(r.opened);
        float rx = start.x + ImGui::GetContentRegionAvail().x;
        ImGui::SetCursorScreenPos(ImVec2(rx - ImGui::CalcTextSize(when.c_str()).x - 34, start.y + 3));
        ImGui::TextDisabled("%s", when.c_str());
        ImGui::SetCursorScreenPos(ImVec2(rx - 22, start.y + 3));
        if (ImGui::SmallButton("x"))
            remove = r.path;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Take it off the list (the folder stays)");

        ImGui::SetCursorScreenPos(start);
        ImGui::Dummy(ImVec2(1.0f, end.y - start.y - ImGui::GetStyle().ItemSpacing.y)); // the row's own height
        ImGui::PopID();
    }
    if (list.empty())
        ImGui::TextDisabled("No projects yet: open or make one below.");
    ImGui::EndChild();

    if (!remove.empty())
        Recent_Remove(remove);

    ImGui::SetCursorPosX(left);
    if (ImGui::Button("Open Project..."))
    {
        nfdchar_t* path = NULL;
        if (NFD_PickFolder(&path, NULL) == NFD_OKAY)
        {
            open = path;
            NFD_FreePath(path);
            if (!IsGameFolder(open))
            {
                sStartError = open + " is not a game project (no tables/scene_table.h).";
                open.clear();
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("New Project..."))
    {
        sProjName[0] = '\0';
        CopyText(sProjParent, sizeof(sProjParent), DefaultProjectParent());
        sProjError.clear();
        sOpenNewProject = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Setup Check..."))
        SetupCheck_Open();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Are the compiler, Python and devkitPro (Wii, 3DS) installed?");
    if (sStartFromMenu)
    {
        ImGui::SameLine();
        if (ImGui::Button("Back"))
        {
            sStartScreen = false;
            sStartFromMenu = false;
        }
    }
    if (!sStartError.empty())
    {
        ImGui::SetCursorPosX(left);
        ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "%s", sStartError.c_str());
    }

    ImGui::End();

    if (!open.empty())
        OpenFromStart(inspector, open);
}

/* A scene with no map (new, or its .nmap would not load): say why and what to
 * do, in the middle of the empty view, and load the map by itself as soon as
 * Blender writes it into the scene's folder. */
static void DrawNoMap(Inspector* inspector)
{
    if (sStartScreen || inspector->currentMap)
        return;

    std::string name = inspector->sceneName;
    std::string nmap = name.empty() ? "" : ScenePath(name, ".nmap");
    bool hasFile = !nmap.empty() && fs::exists(nmap);

    // watch the folder: a new or changed .nmap is loaded at once
    static std::string sWatched;
    static long long sWatchedTime = 0;
    static double sNextCheck = 0.0;
    static std::string sLoadError;
    if (nmap != sWatched)
    {
        sWatched = nmap;
        sWatchedTime = hasFile ? FileTime(nmap) : 0;
        sLoadError.clear(); // tried again below
    }
    double now = ImGui::GetTime();
    if (hasFile && now >= sNextCheck)
    {
        sNextCheck = now + 1.0;
        long long t = FileTime(nmap);
        if (t != sWatchedTime || sLoadError.empty())
        {
            sWatchedTime = t;
            LoadMap(inspector, nmap);
            if (inspector->currentMap)
            {
                Status_Set(STATUS_INFO, "Map loaded: " + name + ".nmap");
                return;
            }
            sLoadError = gNMapLoadError[0] ? gNMapLoadError : "it could not be read";
        }
    }

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(560.0f, 0.0f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing;
    ImGui::Begin("##NoMap", nullptr, flags);

    if (name.empty())
    {
        ImGui::TextUnformatted("No scene is open.");
        ImGui::Spacing();
        ImGui::TextDisabled("File > New Scene, or File > Open Scene.");
        ImGui::End();
        return;
    }

    ImGui::Text("%s", name.c_str());
    ImGui::Separator();
    if (!hasFile)
    {
        ImGui::TextWrapped("This scene has no map yet.");
        ImGui::Spacing();
        ImGui::TextWrapped("In Blender, export the scene with the name %s. It goes to", name.c_str());
        ImGui::TextColored(ImVec4(0.6f, 0.85f, 1.0f, 1.0f), "assets/scenes/%s/%s.nmap", name.c_str(), name.c_str());
        ImGui::TextWrapped("and opens here by itself.");
    }
    else
    {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s.nmap could not be loaded:", name.c_str());
        ImGui::TextWrapped("%s.", sLoadError.c_str());
        ImGui::Spacing();
        ImGui::TextDisabled("Export it again from Blender: it is loaded by itself when the file changes.");
    }
    ImGui::Spacing();
    if (ImGui::Button("Import Map..."))
        ImportMap(inspector);
    ImGui::SameLine();
    if (ImGui::Button("Show Folder"))
    {
        std::error_code ec;
        fs::create_directories(SceneDir(name), ec);
        Shell_Open(SceneDir(name));
    }
    ImGui::End();
}

void Project_Draw(Inspector* inspector)
{
    if (!sPendingSession.is_null())
        RestoreSession(inspector); // the first frame after an auto reload, as Open Recent would
    UiState_Update();
    Shell_Stage("auto reload");
    UpdateReload(inspector);
    Shell_Stage("after auto reload");
    UpdatePlay();
    DrawNewScene();
    if (sNewSceneError == "\x01")
    {
        sNewSceneError.clear();
        Request(inspector, PENDING_NEW_SCENE, sPendingArg);
    }
    DrawStartScreen(inspector);
    DrawNoMap(inspector);
    DrawNewProject(inspector);
    DrawAskSave(inspector);
    DrawSettings(inspector);
    DrawBuild();
}

/* ---------- the two HUDs (the HUD Editor) ---------- */

std::string Project_HudName(bool bottom)
{
    GameConfig c = GameConfig_Read(kGame);
    return bottom ? c.hudBottom : c.hudTop;
}

bool Project_SetHudName(bool bottom, const std::string& name)
{
    GameConfig c = GameConfig_Read(kGame);
    if (c.start.scene.empty())
        return false; // no config to write into (never happens in a real project)
    (bottom ? c.hudBottom : c.hudTop) = name;
    if (!GameConfig_Write(kGame, c))
        return false;
    (bottom ? sSetConfig.hudBottom : sSetConfig.hudTop) = name;
    return true;
}
