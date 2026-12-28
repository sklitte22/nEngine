#include "editor_shell.hpp"
#include "editor_sd_deploy.hpp"
#include "editor_status.hpp"
#include "imgui.h"

#include <nfd.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <cctype>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

namespace fs = std::filesystem;

static const std::string kTop = NENGINE_TOP_DIR;
static const std::string kGame = NENGINE_GAME_DIR;
static const std::string kStateDir = kTop + "/.editor_state";
static const std::string kSettingsFile = kStateDir + "/sd_cards.txt";
static const std::string kLogFile = kStateDir + "/sd_build.log";

enum
{
    SD_3DS,
    SD_WII,
    SD_COUNT,
};

static const char* const kConsoleNames[SD_COUNT] = { "3DS", "Wii" };
// the console's folder on the card: the game goes in <folder>/<game name>/
static const char* const kConsoleDirs[SD_COUNT] = { "3ds", "apps" };
// make targets in the root makefile: { normal, clean }
static const char* const kTargets[SD_COUNT][2] = { { "3d", "3c" }, { "wd", "wc" } };

static char sFolder[SD_COUNT][1024] = { "/Volumes/SDCARD", "/Volumes/SDCARD" };
static bool sClean = false;
static bool sLoaded = false;

enum
{
    SD_IDLE,
    SD_RUNNING,
    SD_OK,
    SD_FAILED,
};
static std::atomic<int> sState{ SD_IDLE };
static int sRunConsole = SD_3DS;

static void CopyText(char* dst, size_t size, const std::string& src)
{
    snprintf(dst, size, "%s", src.c_str());
}

/* The game's name, as platform/game_name.mk makes it: "name" in
 * project.json (else the folder's name), with only letters, digits, _ and -.
 * Its folder on the card is 3ds/<name>/ and apps/<name>/. */
static std::string GameName()
{
    std::string name;
    std::ifstream in(kGame + "/project.json");
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    size_t key = text.find("\"name\"");
    if (key != std::string::npos)
    {
        size_t colon = text.find(':', key);
        size_t open = colon == std::string::npos ? colon : text.find('"', colon);
        size_t close = open == std::string::npos ? open : text.find('"', open + 1);
        if (close != std::string::npos)
            name = text.substr(open + 1, close - open - 1);
    }
    if (name.empty())
        name = fs::path(kGame).filename().string();
    for (char& c : name)
        if (!isalnum((unsigned char)c) && c != '_' && c != '-')
            c = '_';
    return name.empty() ? "nengine" : name;
}

static std::string CardDir(int console)
{
    return std::string(kConsoleDirs[console]) + "/" + GameName();
}

/* The card itself, whatever folder on it was picked: a card is mounted at
 * /Volumes/<name>, and the game's folder (3ds/<game>, apps/<game>) is put
 * under it by the deploy rule. Picking /Volumes/NO NAME/3ds/nengine would
 * otherwise put the game in 3ds/nengine/3ds/<game>. */
static std::string CardRoot(const std::string& picked)
{
    std::string p = picked;
    while (p.size() > 1 && p.back() == '/')
        p.pop_back();
    const std::string vol = "/Volumes/";
    if (p.compare(0, vol.size(), vol) == 0)
    {
        size_t end = p.find('/', vol.size());
        return end == std::string::npos ? p : p.substr(0, end);
    }
    // not a mounted card (a test folder, Dolphin's SD folder): strip
    // .../3ds or .../apps, or a game's folder in one, at the end
    fs::path path(p);
    if (path.filename() == "3ds" || path.filename() == "apps")
        return path.parent_path().string();
    fs::path parent = path.parent_path();
    if (parent.filename() == "3ds" || parent.filename() == "apps")
        return parent.parent_path().string();
    return p;
}

static void FixFolder(int console)
{
    CopyText(sFolder[console], sizeof(sFolder[console]), CardRoot(sFolder[console]));
}

/* ---------- settings: one "key=value" a line ---------- */

static void LoadSettings()
{
    sLoaded = true;
    std::ifstream in(kSettingsFile);
    std::string line;
    while (std::getline(in, line))
    {
        size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        std::string key = line.substr(0, eq);
        std::string value = line.substr(eq + 1);
        if (key == "3ds")
            CopyText(sFolder[SD_3DS], sizeof(sFolder[SD_3DS]), value);
        else if (key == "wii")
            CopyText(sFolder[SD_WII], sizeof(sFolder[SD_WII]), value);
        else if (key == "clean")
            sClean = (value == "1");
    }
    FixFolder(SD_3DS);
    FixFolder(SD_WII);
}

static void SaveSettings()
{
    std::error_code ec;
    fs::create_directories(kStateDir, ec);
    std::ofstream out(kSettingsFile);
    out << "3ds=" << sFolder[SD_3DS] << "\n";
    out << "wii=" << sFolder[SD_WII] << "\n";
    out << "clean=" << (sClean ? "1" : "0") << "\n";
}

/* ---------- checks before a build ---------- */

// true if path is folder or inside it
static bool IsInside(const std::string& path, const std::string& folder)
{
    std::error_code ec;
    fs::path p = fs::weakly_canonical(path, ec);
    if (ec)
        return false;
    fs::path f = fs::weakly_canonical(folder, ec);
    if (ec)
        return false;
    auto pi = p.begin();
    for (auto fi = f.begin(); fi != f.end(); ++fi, ++pi)
    {
        if (pi == p.end() || *pi != *fi)
            return false;
    }
    return true;
}

/* An empty string if the folder can take the game, else why not. */
static std::string FolderProblem(int console)
{
    std::string folder = sFolder[console];
    if (folder.empty())
        return "No SD card folder for the " + std::string(kConsoleNames[console]) + ": pick one under SD Card...";
    if (folder.find('\'') != std::string::npos)
        return "The SD card folder cannot have ' in its path.";
    // never into the game or the engine: a synced folder there can empty the assets
    if (IsInside(folder, kGame) || IsInside(kGame, folder))
        return "The SD card folder cannot be in the game's folder (or hold it): pick the card itself.";
    if (IsInside(folder, kTop) || IsInside(kTop, folder))
        return "The SD card folder cannot be in the engine's folder (or hold it): pick the card itself.";
    std::error_code ec;
    if (!fs::is_directory(folder, ec))
        return "No SD card at " + folder + ": put the card in, or pick its folder under SD Card...";
    return "";
}

/* ---------- the build ---------- */

static void StartBuild(int console)
{
    if (sState == SD_RUNNING)
        return;
    std::string problem = FolderProblem(console);
    if (!problem.empty())
    {
        Status_Set(STATUS_ERROR, problem);
        return;
    }

    std::error_code ec;
    fs::create_directories(kStateDir, ec);

    sRunConsole = console;
    sState = SD_RUNNING;
    // GAME and SD_ROOT on the line: an editor started by make has another
    // project's GAME in its environment
    std::string cmd = "cd '" + kTop + "' && make " + kTargets[console][sClean ? 1 : 0] +
                      " GAME='" + kGame + "' SD_ROOT='" + sFolder[console] + "' > '" + kLogFile + "' 2>&1";
    Status_Set(STATUS_INFO, std::string("Building for the ") + kConsoleNames[console] +
                                (sClean ? " (clean)" : "") + " and copying to " + sFolder[console] + "...");
    std::thread([cmd]() {
        int rc = Shell_Run(cmd);
        sState = (rc == 0) ? SD_OK : SD_FAILED;
    }).detach();
}

// the log's first line with "error" in it, or its last line
static std::string LogSummary()
{
    std::ifstream in(kLogFile);
    std::string line, last, firstError;
    while (std::getline(in, line))
    {
        if (line.empty())
            continue;
        last = line;
        if (firstError.empty() && (line.find("error") != std::string::npos || line.find("not mounted") != std::string::npos))
            firstError = line;
    }
    std::string s = !firstError.empty() ? firstError : last;
    for (const std::string& root : { kGame + "/", kTop + "/" })
    {
        size_t at;
        while ((at = s.find(root)) != std::string::npos)
            s.erase(at, root.size());
    }
    return s;
}

static void PollBuild()
{
    int state = sState;
    if (state != SD_OK && state != SD_FAILED)
        return;
    sState = SD_IDLE;

    if (state == SD_FAILED)
    {
        Status_Set(STATUS_ERROR, std::string(kConsoleNames[sRunConsole]) + " build to SD failed: " + LogSummary() +
                                     " (see .editor_state/sd_build.log)");
        return;
    }

    bool ejected = false;
    bool noDsp = false;
    std::ifstream in(kLogFile);
    std::string line;
    while (std::getline(in, line))
    {
        if (line.find("SD card ejected") != std::string::npos)
            ejected = true;
        if (line.find("dspfirm.cdc") != std::string::npos)
            noDsp = true;
    }
    std::string where = std::string(sFolder[sRunConsole]) + "/" + CardDir(sRunConsole);
    std::string text = std::string("Copied to the ") + kConsoleNames[sRunConsole] + " card: " + where +
                       (ejected ? ". The card is ejected: safe to take out." : ". Eject the card before taking it out.");
    if (noDsp)
        text += " Note: no sd:/3ds/dspfirm.cdc, so the game is silent (run DSP1 once on the 3DS).";
    Status_Set(noDsp ? STATUS_WARNING : STATUS_INFO, text);
}

/* ---------- UI ---------- */

static void DrawSettingsPopup()
{
    if (!ImGui::BeginPopup("SD Cards"))
        return;

    ImGui::TextDisabled("The SD card (its top folder) for Build to SD, on this machine only");
    ImGui::Separator();

    for (int c = 0; c < SD_COUNT; c++)
    {
        ImGui::PushID(c);
        ImGui::Text("%s", kConsoleNames[c]);
        ImGui::SameLine(50.0f);
        ImGui::SetNextItemWidth(320.0f);
        ImGui::InputText("##folder", sFolder[c], sizeof(sFolder[c]));
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            FixFolder(c);
            SaveSettings();
        }
        ImGui::SameLine();
        if (ImGui::Button("..."))
        {
            nfdchar_t* path = NULL;
            if (NFD_PickFolder(&path, sFolder[c]) == NFD_OKAY)
            {
                CopyText(sFolder[c], sizeof(sFolder[c]), path);
                NFD_FreePath(path);
                FixFolder(c);
                SaveSettings();
            }
        }
        std::string problem = FolderProblem(c);
        if (problem.empty())
            ImGui::TextDisabled("    the game goes to %s/%s", sFolder[c], CardDir(c).c_str());
        else
            ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.4f, 1.0f), "    %s", problem.c_str());
        ImGui::PopID();
    }

    ImGui::Separator();
    if (ImGui::Checkbox("Clean build", &sClean))
        SaveSettings();
    ImGui::SameLine();
    ImGui::TextDisabled("(slower: only when a change does not show up)");

    ImGui::EndPopup();
}

void SdDeploy_DrawMenuBar(int platform)
{
    if (!sLoaded)
        LoadSettings();
    PollBuild();

    if (platform != 1 && platform != 2)
        return;
    int console = (platform == 1) ? SD_3DS : SD_WII;

    bool running = sState == SD_RUNNING;
    ImGui::BeginDisabled(running);
    if (ImGui::Button(running ? "Building..." : "Build to SD"))
        StartBuild(console);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        std::string problem = FolderProblem(console);
        ImGui::SetTooltip("%s", problem.empty()
                                    ? (std::string("Build for the ") + kConsoleNames[console] + (sClean ? " (clean)" : "") +
                                       " and copy to " + sFolder[console] + "/" + CardDir(console) +
                                       "\nSave the scene first: the build uses the saved files.").c_str()
                                    : problem.c_str());
    }

    ImGui::SameLine();
    if (ImGui::Button("SD Card..."))
        ImGui::OpenPopup("SD Cards");
    DrawSettingsPopup();
}
