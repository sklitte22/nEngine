#include "editor_shell.hpp"
#include "editor_cs_func.hpp"
#include "editor_inspector.hpp"
#include "imgui.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#define this _this
extern "C"
{
#include "cutscene.h"
#include "cs_func.h"
}
#undef this

namespace fs = std::filesystem;

static const std::string kGameDir = NENGINE_GAME_DIR;

struct CsFuncInfo
{
    std::string name;
    std::string owner; // "global" or a scene's name
};

static std::string TablePath()
{
    return kGameDir + "/tables/cs_func_table.h";
}

static std::string CodePath(const std::string& owner)
{
    return kGameDir + "/cutscenes/" + owner + ".c";
}

static std::string ReadText(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

/* ---------------------------------------------------------------- the table, read again when it changes */

static std::vector<CsFuncInfo> sFuncs;
static long long sTableTime = -1;
static double sLastCheck = -10.0;

static const std::vector<CsFuncInfo>& Funcs()
{
    double now = ImGui::GetTime();
    if (now - sLastCheck < 1.0 && sTableTime >= 0)
    {
        return sFuncs;
    }
    sLastCheck = now;

    std::error_code ec;
    long long t = 0;
    if (fs::exists(TablePath(), ec))
    {
        t = (long long)fs::last_write_time(TablePath(), ec).time_since_epoch().count();
    }
    if (t == sTableTime)
    {
        return sFuncs;
    }
    sTableTime = t;
    sFuncs.clear();

    std::istringstream lines(ReadText(TablePath()));
    std::regex re(R"(^\s*DEFINE_CS_FUNC\s*\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\))");
    std::string line;
    while (std::getline(lines, line))
    {
        std::smatch m;
        if (std::regex_search(line, m, re))
        {
            sFuncs.push_back({ m[1].str(), m[2].str() });
        }
    }
    return sFuncs;
}

static const CsFuncInfo* FindByHash(s16 hash)
{
    for (const CsFuncInfo& f : Funcs())
    {
        if (CsFunc_Hash(f.name.c_str()) == hash)
        {
            return &f;
        }
    }
    return nullptr;
}

/* ---------------------------------------------------------------- opening the code */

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

static void Shell(const std::string& cmd)
{
    std::string bg = cmd + " >/dev/null 2>&1 &";
    if (Shell_Run(bg) != 0)
    {
        fprintf(stderr, "[editor] failed: %s\n", cmd.c_str());
    }
}

// the line CS_FUNC(name) is on (1-based), or 1
static int FuncLine(const std::string& path, const std::string& name)
{
    std::istringstream lines(ReadText(path));
    std::regex re("^\\s*CS_FUNC\\s*\\(\\s*" + name + "\\s*\\)");
    std::string line;
    for (int n = 1; std::getline(lines, line); n++)
    {
        if (std::regex_search(line, re))
            return n;
    }
    return 1;
}

/* In the VS Code window that has the engine folder open (as an actor's Open Code
 * does): VS Code finds that window again instead of opening a new one. */
static void OpenCode(const std::string& path, int line)
{
    std::error_code ec;
    std::string root = fs::path(NENGINE_TOP_DIR).lexically_normal().string();
    std::string where = Quote(path + ":" + std::to_string(line));
    const char* appCli = "/Applications/Visual Studio Code.app/Contents/Resources/app/bin/code";
    if (fs::exists(appCli, ec))
        Shell(Quote(appCli) + " " + Quote(root) + " -g " + where);
    else if (Shell_Run("command -v code >/dev/null 2>&1") == 0)
        Shell("code " + Quote(root) + " -g " + where);
    else
        Shell_Open(path);
}

/* ---------------------------------------------------------------- new function */

static bool IsCKeyword(const std::string& s)
{
    static const char* kWords[] = { "auto", "break", "case", "char", "const", "continue", "default", "do",
                                    "double", "else", "enum", "extern", "float", "for", "goto", "if", "inline",
                                    "int", "long", "register", "restrict", "return", "short", "signed", "sizeof",
                                    "static", "struct", "switch", "typedef", "union", "unsigned", "void",
                                    "volatile", "while", "bool", "true", "false", "NULL" };
    for (const char* w : kWords)
    {
        if (s == w)
            return true;
    }
    return false;
}

// what is wrong with a new function's name, or "" if nothing
static std::string NameProblem(const std::string& name)
{
    if (name.empty())
        return "Give it a name.";
    if (!(isalpha((unsigned char)name[0]) || name[0] == '_'))
        return "It must start with a letter.";
    for (char c : name)
    {
        if (!(isalnum((unsigned char)c) || c == '_'))
            return "Only letters, digits and _ (it is a C name).";
    }
    if (IsCKeyword(name))
        return "That is a C word.";
    for (const CsFuncInfo& f : Funcs())
    {
        if (f.name == name)
            return "There is one with that name (" + f.owner + ").";
        if (CsFunc_Hash(f.name.c_str()) == CsFunc_Hash(name.c_str()))
            return "Too like " + f.name + " (the same number): pick another name.";
    }
    return "";
}

static bool AppendText(const std::string& path, const std::string& text, std::string* error)
{
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    std::string old = ReadText(path);
    std::ofstream out(path, std::ios::binary | std::ios::app);
    if (!out)
    {
        *error = "Could not write " + path;
        return false;
    }
    if (!old.empty() && old.back() != '\n')
        out << "\n";
    out << text;
    return true;
}

static bool CreateFunction(const std::string& name, const std::string& owner, bool everyFrame, std::string* error)
{
    std::error_code ec;
    std::string table = TablePath();
    if (!fs::exists(table, ec))
    {
        if (!AppendText(table,
                        "/* Cutscene functions: what a cutscene's \"Run Function\" command can call.\n"
                        " * DEFINE_CS_FUNC(Name, owner): owner is global (cutscenes/global.c) or a scene's\n"
                        " * name (cutscenes/<scene>.c). See the engine's cs_func.h. */\n",
                        error))
            return false;
    }

    std::string code = CodePath(owner);
    if (!fs::exists(code, ec))
    {
        std::string head = owner == "global"
                               ? "/* Cutscene functions every scene can use (tables/cs_func_table.h, owner global). */\n"
                               : "/* Cutscene functions for " + owner + " (tables/cs_func_table.h, owner " + owner + "). */\n";
        head += "#include \"cs_func.h\"\n#include \"play.h\"\n";
        if (!AppendText(code, head, error))
            return false;
    }

    std::string stub = everyFrame
                           ? "\n/* Every frame: args->t goes 0..1 from Frame Start to Frame End; args->last is the final call. */\n"
                           : "\n/* Once, at Frame Start (also when the cutscene is skipped). */\n";
    stub += "CS_FUNC(" + name + ")\n{\n    (void)play;\n    (void)args; // args->arg is the command's Arg\n}\n";
    if (!AppendText(code, stub, error))
        return false;

    // the table line last: the auto reload sees it and builds the editor with the new function
    if (!AppendText(table, "DEFINE_CS_FUNC(" + name + ", " + owner + ")\n", error))
        return false;
    sTableTime = -1; // read it again now
    return true;
}

/* ---------------------------------------------------------------- the command's UI */

static char sNewName[64] = "";
static int sNewOwner = 0; // 0 = global, 1 = this scene
static std::string sNewError;

static void DrawNewFunctionPopup(Inspector* inspector, CutsceneCommands* cmd)
{
    if (!ImGui::BeginPopup("New Cutscene Function"))
        return;

    const char* scene = inspector->sceneName;
    ImGui::TextUnformatted("New cutscene function");
    ImGui::Separator();
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::InputText("Name", sNewName, sizeof(sNewName));
    ImGui::RadioButton("Global (every scene)", &sNewOwner, 0);
    if (scene[0])
    {
        ImGui::SameLine();
        ImGui::RadioButton("This scene only", &sNewOwner, 1);
    }
    else
    {
        sNewOwner = 0;
    }

    std::string owner = sNewOwner == 1 && scene[0] ? std::string(scene) : std::string("global");
    std::string problem = NameProblem(sNewName);
    ImGui::TextDisabled("Goes in cutscenes/%s.c and tables/cs_func_table.h", owner.c_str());
    if (!problem.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", problem.c_str());
    if (!sNewError.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "%s", sNewError.c_str());

    ImGui::BeginDisabled(!problem.empty());
    if (ImGui::Button("Create and open code"))
    {
        sNewError.clear();
        bool everyFrame = cmd->commands[1] == CS_FUNC_EVERY_FRAME;
        if (CreateFunction(sNewName, owner, everyFrame, &sNewError))
        {
            cmd->commands[0] = CsFunc_Hash(sNewName);
            std::string path = CodePath(owner);
            OpenCode(path, FuncLine(path, sNewName));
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

void CsFuncEditor_DrawCommand(Inspector* inspector, CutsceneCommands* cmd)
{
    const std::vector<CsFuncInfo>& funcs = Funcs();
    const char* scene = inspector->sceneName;
    const CsFuncInfo* cur = FindByHash(cmd->commands[0]);

    std::string preview = cur ? cur->name : (cmd->commands[0] == 0 ? "(choose one)" : "(missing: renamed or removed?)");
    if (ImGui::BeginCombo("Function", preview.c_str()))
    {
        bool any = false;
        for (int pass = 0; pass < 2; pass++) // the scene's own first, then the global ones
        {
            for (const CsFuncInfo& f : funcs)
            {
                bool mine = scene[0] && f.owner == scene;
                bool global = f.owner == "global";
                if ((pass == 0 && !mine) || (pass == 1 && !global))
                    continue;
                any = true;
                s16 hash = CsFunc_Hash(f.name.c_str());
                std::string label = f.name + (mine ? "  (this scene)" : "");
                if (ImGui::Selectable(label.c_str(), hash == cmd->commands[0]))
                    cmd->commands[0] = hash;
            }
        }
        if (!any)
            ImGui::TextDisabled("None yet: New Function...");
        ImGui::EndCombo();
    }
    if (cur && cur->owner != "global" && cur->owner != scene)
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "It belongs to %s, not this scene.", cur->owner.c_str());

    int mode = cmd->commands[1] == CS_FUNC_EVERY_FRAME ? 1 : 0;
    const char* modes[] = { "Once (at Frame Start)", "Every frame (Start to End)" };
    if (ImGui::Combo("When", &mode, modes, IM_ARRAYSIZE(modes)))
        cmd->commands[1] = (s16)mode;

    int arg = cmd->commands[2];
    if (ImGui::InputInt("Arg", &arg))
        cmd->commands[2] = (s16)(arg < -32768 ? -32768 : (arg > 32767 ? 32767 : arg));
    ImGui::SetItemTooltip("args->arg in the function: a text id, a percent, a scene...");

    ImGui::BeginDisabled(cur == nullptr);
    if (ImGui::Button("Open Code"))
    {
        std::string path = CodePath(cur->owner);
        OpenCode(path, FuncLine(path, cur->name));
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("New Function..."))
    {
        sNewError.clear();
        sNewOwner = 0;
        ImGui::OpenPopup("New Cutscene Function");
    }
    DrawNewFunctionPopup(inspector, cmd);

    if (cur && CsFunc_Find(cmd->commands[0]) == nullptr)
        ImGui::TextDisabled("New: built in after the auto reload.");
    ImGui::TextDisabled(mode == 1 ? "Called every frame; the last call (t = 1) always comes, also when skipped."
                                  : "Called once at Frame Start, also when the cutscene is skipped.");
    ImGui::TextDisabled("Not run in this preview: Play in game to see it.");
}

/* ---------------------------------------------------------------- shared (editor_cs_func.hpp) */

void EditorCode_Open(const std::string& path, int line)
{
    OpenCode(path, line);
}

std::string EditorCode_Read(const std::string& path)
{
    return ReadText(path);
}

bool EditorCode_Append(const std::string& path, const std::string& text, std::string* error)
{
    return AppendText(path, text, error);
}

bool EditorCode_IsCKeyword(const std::string& s)
{
    return IsCKeyword(s);
}
