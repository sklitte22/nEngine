#include "editor_shell.hpp"
#include "editor_setup.hpp"

#include "imgui.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

enum Need
{
    NEED_MUST,     // the editor and the PC game
    NEED_PLATFORM, // Wii or 3DS builds
    NEED_OPTIONAL, // Run buttons, models
};

struct Check
{
    const char* group;
    std::string name;
    Need need;
    bool ok;
    std::string how; // how to get it, when missing
};

static bool sOpen = false;
static bool sChecked = false;
static std::vector<Check> sChecks;

static bool Command(const std::string& cmd)
{
    return Shell_Run(cmd + " >/dev/null 2>&1") == 0;
}

static bool Exists(const std::string& path)
{
    std::error_code ec;
    if (path.empty())
        return false;
    if (fs::exists(path, ec))
        return true;
#ifdef _WIN32
    // an MSYS2 path (/opt/devkitpro/...) that Windows itself does not know
    if (path[0] == '/')
        return Command("test -e '" + path + "'");
#endif
    return false;
}

// a program's file: name.exe on Windows
static std::string Program(const std::string& path)
{
#ifdef _WIN32
    return path + ".exe";
#else
    return path;
#endif
}

static std::string Env(const char* name)
{
    const char* v = getenv(name);
    return v ? v : "";
}

static bool AppInstalled(const char* app)
{
#ifdef __APPLE__
    std::string home = Env("HOME");
    return Exists(std::string("/Applications/") + app + ".app") ||
           Exists(home + "/Applications/" + app + ".app");
#else
    std::string lower = app;
    for (char& c : lower)
        c = (char)tolower((unsigned char)c);
    return Command("command -v " + lower) || Command("command -v " + std::string(app));
#endif
}

static void RunChecks()
{
    sChecks.clear();
#if defined(_WIN32)
    // MSYS2 (msys2.org): its UCRT64 terminal, as docs/install.md says
    const std::string compilerHow = "In the MSYS2 UCRT64 terminal: pacman -S make mingw-w64-ucrt-x86_64-gcc";
    const std::string pythonHow = "In the MSYS2 UCRT64 terminal: pacman -S mingw-w64-ucrt-x86_64-python";
    const std::string pillowHow = "In the MSYS2 UCRT64 terminal: pacman -S mingw-w64-ucrt-x86_64-python-pillow";
    const std::string cmakeHow = "In the MSYS2 UCRT64 terminal: pacman -S mingw-w64-ucrt-x86_64-cmake";
    const std::string pacman = "pacman";
#elif defined(__APPLE__)
    const std::string compilerHow = "In Terminal: xcode-select --install";
    const std::string pythonHow = "Download it from python.org (or: brew install python)";
    const std::string pillowHow = "In Terminal: python3 -m pip install pillow";
    const std::string cmakeHow = "In Terminal: python3 -m pip install cmake (or: brew install cmake).";
    const std::string pacman = "sudo dkp-pacman";
#else
    const std::string compilerHow = "Install gcc or clang and make (e.g. sudo apt install build-essential)";
    const std::string pythonHow = "Install Python 3 (e.g. sudo apt install python3 python3-pip)";
    const std::string pillowHow = "In Terminal: python3 -m pip install pillow";
    const std::string cmakeHow = "Install CMake (e.g. sudo apt install cmake).";
    const std::string pacman = "sudo dkp-pacman";
#endif
    const std::string newTerminal = " Then open a new Terminal and start the editor from it (make e).";

    // The editor and the PC game
    sChecks.push_back({ "Editor and PC", "C compiler (cc)", NEED_MUST, Command("command -v cc"), compilerHow });
    sChecks.push_back({ "Editor and PC", "make", NEED_MUST, Command("command -v make"), compilerHow });
    bool python = Command("command -v python3");
    sChecks.push_back({ "Editor and PC", "Python 3", NEED_MUST, python, pythonHow });
    sChecks.push_back({ "Editor and PC", "Pillow (Python images: textures)", NEED_MUST,
                        python && Command("python3 -c 'import PIL'"), pillowHow });
    // CMake builds SDL (the gamepad) once; not needed once it is built
    sChecks.push_back({ "Editor and PC", "CMake (builds SDL for gamepads, once)", NEED_MUST,
                        Command("command -v cmake") || Exists(std::string(NENGINE_TOP_DIR) + "/build/sdl/lib/libSDL3.a"),
                        cmakeHow + newTerminal });

    // devkitPro: Wii and 3DS
    std::string dkp = Env("DEVKITPRO");
    bool dkpOk = Exists(dkp);
    std::string dkpHow = "Install devkitPro: devkitpro.org/wiki/Getting_Started." + newTerminal;
    if (!dkpOk && Exists("/opt/devkitpro"))
        dkpHow = "devkitPro is in /opt/devkitpro, but DEVKITPRO is not set in this Terminal." + newTerminal;
    sChecks.push_back({ "Wii and 3DS", "devkitPro (DEVKITPRO)", NEED_PLATFORM, dkpOk, dkpHow });
#ifdef _WIN32
    // copies the assets to the 3DS romfs and the Wii card (comes with macOS)
    sChecks.push_back({ "Wii and 3DS", "rsync", NEED_PLATFORM, Command("command -v rsync"),
                        "In the MSYS2 UCRT64 terminal: pacman -S rsync" });
#endif

    std::string root = dkpOk ? dkp : "/opt/devkitpro";
    std::string arm = Env("DEVKITARM");
    sChecks.push_back({ "3DS", "devkitARM (DEVKITARM)", NEED_PLATFORM,
                        Exists(Program(arm + "/bin/arm-none-eabi-gcc")),
                        Exists(Program(root + "/devkitARM/bin/arm-none-eabi-gcc"))
                            ? "Installed, but DEVKITARM is not set in this Terminal." + newTerminal
                            : "In Terminal: " + pacman + " -S 3ds-dev" });
    sChecks.push_back({ "3DS", "libctru and citro3d", NEED_PLATFORM,
                        Exists(root + "/libctru/lib/libctru.a") && Exists(root + "/libctru/lib/libcitro3d.a"),
                        "In Terminal: " + pacman + " -S 3ds-dev" });
    std::string ppc = Env("DEVKITPPC");
    sChecks.push_back({ "Wii", "devkitPPC (DEVKITPPC)", NEED_PLATFORM, Exists(Program(ppc + "/bin/powerpc-eabi-gcc")),
                        Exists(Program(root + "/devkitPPC/bin/powerpc-eabi-gcc"))
                            ? "Installed, but DEVKITPPC is not set in this Terminal." + newTerminal
                            : "In Terminal: " + pacman + " -S wii-dev" });
    sChecks.push_back({ "Wii", "libogc", NEED_PLATFORM, Exists(root + "/libogc/lib/wii/libogc.a"),
                        "In Terminal: " + pacman + " -S wii-dev" });

    // Optional
    sChecks.push_back({ "Optional", "Azahar (3DS emulator: Run on 3DS)", NEED_OPTIONAL, AppInstalled("Azahar"),
                        "azahar-emu.org: put it in Applications" });
    sChecks.push_back({ "Optional", "Dolphin (Wii emulator: Run on Wii)", NEED_OPTIONAL, AppInstalled("Dolphin"),
                        "dolphin-emu.org: put it in Applications" });
    sChecks.push_back({ "Optional", "Blender (making models and animations)", NEED_OPTIONAL,
                        AppInstalled("Blender"), "blender.org, then the nengine add-on (see docs/models.md)" });
    sChecked = true;
}

static bool MustHaveMissing()
{
    for (const Check& c : sChecks)
        if (c.need == NEED_MUST && !c.ok)
            return true;
    return false;
}

void SetupCheck_Open(void)
{
    RunChecks();
    sOpen = true;
}

void SetupCheck_Startup(void)
{
    RunChecks();
    if (MustHaveMissing())
        sOpen = true;
}

void SetupCheck_Draw(void)
{
    if (!sOpen)
        return;
    if (!sChecked)
        RunChecks();
    ImGui::SetNextWindowSize(ImVec2(640, 0), ImGuiCond_Appearing);
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f),
                            ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::Begin("Setup Check", &sOpen, ImGuiWindowFlags_NoCollapse))
    {
        ImGui::End();
        return;
    }

    ImGui::TextWrapped("The tools nengine's builds need. Green: found. Red: the editor or the PC game needs it. "
                       "Yellow: needed for that platform only. Grey: optional.");
    const char* group = "";
    for (const Check& c : sChecks)
    {
        if (strcmp(group, c.group) != 0)
        {
            group = c.group;
            ImGui::SeparatorText(group);
        }
        ImVec4 col = c.ok                       ? ImVec4(0.45f, 0.85f, 0.45f, 1)
                     : c.need == NEED_MUST     ? ImVec4(1.0f, 0.4f, 0.4f, 1)
                     : c.need == NEED_PLATFORM ? ImVec4(1.0f, 0.8f, 0.3f, 1)
                                               : ImVec4(0.6f, 0.6f, 0.6f, 1);
        ImGui::TextColored(col, "%s", c.ok ? "[ok]" : "[missing]");
        ImGui::SameLine(90);
        ImGui::TextUnformatted(c.name.c_str());
        if (!c.ok)
        {
            ImGui::Indent(90);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("%s", c.how.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Unindent(90);
        }
    }
    ImGui::Separator();
    if (ImGui::Button("Check again"))
        RunChecks();
    ImGui::SameLine();
    if (ImGui::Button("Close"))
        sOpen = false;
    ImGui::SameLine();
    ImGui::TextDisabled("The full guide: README.md in the nengine folder");
    ImGui::End();
}
