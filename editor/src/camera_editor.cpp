#include "editor_camera_code.hpp"
#include "editor_cs_func.hpp"
#include "imgui.h"

#include <cctype>
#include <filesystem>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#define this _this
extern "C"
{
#include "camera.h"
}
#undef this

namespace fs = std::filesystem;

static const std::string kGameDir = NENGINE_GAME_DIR;

struct CameraInfo
{
    std::string name; // CAMERA_FOLLOW_TARGET
    std::string func; // Camera_FollowTarget
};

static std::string TablePath()
{
    return kGameDir + "/tables/camera_table.h";
}

/* ---------------------------------------------------------------- the table, read again when it changes */

static std::vector<CameraInfo> sModes;
static long long sTableTime = -1;
static double sLastCheck = -10.0;

static const std::vector<CameraInfo>& Modes()
{
    double now = ImGui::GetTime();
    if (now - sLastCheck < 1.0 && sTableTime >= 0)
        return sModes;
    sLastCheck = now;

    std::error_code ec;
    long long t = 0;
    if (fs::exists(TablePath(), ec))
        t = (long long)fs::last_write_time(TablePath(), ec).time_since_epoch().count();
    if (t == sTableTime)
        return sModes;
    sTableTime = t;
    sModes.clear();

    std::istringstream lines(EditorCode_Read(TablePath()));
    std::regex re(R"(^\s*DEFINE_CAMERA\s*\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\))");
    std::string line;
    while (std::getline(lines, line))
    {
        std::smatch m;
        if (std::regex_search(line, m, re))
            sModes.push_back({ m[1].str(), m[2].str() });
    }
    return sModes;
}

// "Camera_FollowTarget" -> "Follow Target"
static std::string Label(const CameraInfo& c)
{
    std::string f = c.func.rfind("Camera_", 0) == 0 ? c.func.substr(7) : c.func;
    std::string out;
    for (size_t i = 0; i < f.size(); i++)
    {
        char ch = f[i];
        if (ch == '_')
        {
            out += ' ';
            continue;
        }
        if (i > 0 && isupper((unsigned char)ch) && islower((unsigned char)f[i - 1]))
            out += ' ';
        out += ch;
    }
    return out;
}

/* ---------------------------------------------------------------- finding the code */

// the cameras/*.c file and line where "void <func>(" is, or false
static bool FindCode(const std::string& func, std::string* path, int* line)
{
    std::error_code ec;
    std::regex re("^\\s*void\\s+" + func + "\\s*\\(");
    fs::recursive_directory_iterator it(kGameDir + "/cameras", fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec))
    {
        if (it->path().extension() != ".c")
            continue;
        std::istringstream lines(EditorCode_Read(it->path().string()));
        std::string l;
        for (int n = 1; std::getline(lines, l); n++)
        {
            if (std::regex_search(l, re))
            {
                *path = it->path().string();
                *line = n;
                return true;
            }
        }
    }
    return false;
}

/* ---------------------------------------------------------------- new camera */

// "Orbit Camera" / "orbit_camera" / "OrbitCamera" -> words: orbit, camera
static std::vector<std::string> Words(const std::string& name)
{
    std::vector<std::string> words;
    std::string cur;
    for (size_t i = 0; i < name.size(); i++)
    {
        char c = name[i];
        if (!isalnum((unsigned char)c))
        {
            if (!cur.empty())
                words.push_back(cur);
            cur.clear();
            continue;
        }
        if (!cur.empty() && isupper((unsigned char)c) && islower((unsigned char)name[i - 1]))
        {
            words.push_back(cur);
            cur.clear();
        }
        cur += (char)tolower((unsigned char)c);
    }
    if (!cur.empty())
        words.push_back(cur);
    return words;
}

struct NewNames
{
    std::string mode, func, file, problem;
};

static NewNames NamesFor(const std::string& name)
{
    NewNames n;
    std::vector<std::string> words = Words(name);
    if (words.empty())
    {
        n.problem = "Give it a name.";
        return n;
    }
    if (isdigit((unsigned char)words[0][0]))
    {
        n.problem = "It must start with a letter.";
        return n;
    }
    n.mode = "CAMERA";
    n.func = "Camera_";
    for (size_t i = 0; i < words.size(); i++)
    {
        std::string up = words[i], cap = words[i];
        for (char& c : up)
            c = (char)toupper((unsigned char)c);
        cap[0] = (char)toupper((unsigned char)cap[0]);
        n.mode += "_" + up;
        n.func += cap;
        n.file += (i ? "_" : "") + words[i];
    }
    for (const CameraInfo& c : Modes())
    {
        if (c.name == n.mode || c.func == n.func)
        {
            n.problem = "There is one with that name.";
            return n;
        }
    }
    std::error_code ec;
    if (fs::exists(kGameDir + "/cameras/" + n.file + ".c", ec))
        n.problem = "cameras/" + n.file + ".c is already there.";
    return n;
}

static bool CreateCamera(const NewNames& n, std::string* error)
{
    std::error_code ec;
    std::string table = TablePath();
    if (!fs::exists(table, ec))
    {
        if (!EditorCode_Append(table,
                               "/* Camera modes: what a scene's camera can do (the engine's camera.h).\n"
                               " * DEFINE_CAMERA(CAMERA_NAME, Function): the function is in cameras/.\n"
                               " * A scene stores the line's number (the first is 0): add new ones at the end. */\n",
                               error))
            return false;
    }

    std::string code = kGameDir + "/cameras/" + n.file + ".c";
    std::string text = "/* " + n.func + " (tables/camera_table.h: " + n.mode + ").\n"
                       " * Called every frame while a scene camera has this mode (not during cutscenes):\n"
                       " * set cam->eye (where it is), cam->at (what it looks at) and cam->fov.\n"
                       " * cam->target is the actor it is meant to watch (NULL if none). */\n"
                       "#include \"camera.h\"\n#include \"play.h\"\n\n"
                       "void " + n.func + "(PlayState* play, nCamera* cam)\n{\n"
                       "    (void)play;\n"
                       "    if (cam->target == NULL)\n        return;\n\n"
                       "    Vec3f pos = cam->target->world.pos;\n"
                       "    cam->at = (Vec3f){ pos.x, pos.y + 35.0f, pos.z };\n"
                       "}\n";
    if (!EditorCode_Append(code, text, error))
        return false;

    // the table line last: the auto reload sees it and builds the editor with the new camera
    if (!EditorCode_Append(table, "DEFINE_CAMERA(" + n.mode + ", " + n.func + ")\n", error))
        return false;
    sTableTime = -1;
    return true;
}

/* ---------------------------------------------------------------- the camera's UI */

static char sNewName[64] = "";
static std::string sNewError;

static void DrawNewCameraPopup(u8* mode)
{
    if (!ImGui::BeginPopup("New Camera"))
        return;

    ImGui::TextUnformatted("New camera mode");
    ImGui::Separator();
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::InputText("Name", sNewName, sizeof(sNewName));
    ImGui::SetItemTooltip("For example Orbit, Side Scroll or Top Down");

    NewNames n = NamesFor(sNewName);
    if (n.problem.empty())
    {
        ImGui::TextDisabled("cameras/%s.c: void %s(...)", n.file.c_str(), n.func.c_str());
        ImGui::TextDisabled("tables/camera_table.h: %s", n.mode.c_str());
    }
    else
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", n.problem.c_str());
    if (!sNewError.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "%s", sNewError.c_str());

    ImGui::BeginDisabled(!n.problem.empty());
    if (ImGui::Button("Create and open code"))
    {
        sNewError.clear();
        int index = (int)Modes().size();
        if (CreateCamera(n, &sNewError))
        {
            *mode = (u8)index;
            std::string path;
            int line = 1;
            if (FindCode(n.func, &path, &line))
                EditorCode_Open(path, line);
            sNewName[0] = '\0';
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel"))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void CameraEditor_DrawMode(u8* mode)
{
    const std::vector<CameraInfo>& modes = Modes();
    const CameraInfo* cur = *mode < modes.size() ? &modes[*mode] : nullptr;

    std::string preview = cur ? Label(*cur) : "(" + std::to_string(*mode) + ": not in camera_table.h)";
    if (ImGui::BeginCombo("Camera Mode", preview.c_str()))
    {
        for (size_t i = 0; i < modes.size(); i++)
        {
            if (ImGui::Selectable(Label(modes[i]).c_str(), i == *mode))
                *mode = (u8)i;
            ImGui::SetItemTooltip("%s  (%s)", modes[i].func.c_str(), modes[i].name.c_str());
        }
        if (modes.empty())
            ImGui::TextDisabled("None yet: New Camera...");
        ImGui::EndCombo();
    }
    if (!cur)
        ImGui::TextDisabled("Not a mode: this camera stays where it is in the game.");

    std::string path;
    int line = 1;
    bool found = cur && FindCode(cur->func, &path, &line);
    ImGui::BeginDisabled(!found);
    if (ImGui::Button("Open Camera Code"))
        EditorCode_Open(path, line);
    ImGui::EndDisabled();
    if (cur && !found)
        ImGui::SetItemTooltip("void %s(...) is not in cameras/", cur->func.c_str());
    ImGui::SameLine();
    if (ImGui::Button("New Camera..."))
    {
        sNewError.clear();
        ImGui::OpenPopup("New Camera");
    }
    DrawNewCameraPopup(mode);

    if (cur && (int)*mode >= Camera_ModeCount())
        ImGui::TextDisabled("New: built in after the auto reload.");
}
