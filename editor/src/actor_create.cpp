/* Tools > New Actor: makes a new actor from the MyActor template.
 *
 *   "Bomb" -> <game>/actors/bomb/bomb.c + bomb.h  (MyActor -> Bomb)
 *          -> DEFINE_ACTOR(Bomb, ACTOR_BOMB, "Bomb") at the end of
 *             <game>/tables/actor_table.h
 * The template is the game's actors/my_actor if it has one, else the
 * engine's template/actor/my_actor.
 *
 * The actor table is compiled into the engine, so the editor and the game
 * see the new actor after the next build: the editor's auto reload
 * (project.cpp) does that build by itself. */

#include "imgui.h"
#include <cctype>
#include <cstdio>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

static const char* kTop = ".."; // the engine (the editor runs from editor/)
static const char* kGame = NENGINE_GAME_DIR; // the game project: tables/, actors/
static const char* kTemplateName = "MyActor";
static const char* kTemplateSnake = "my_actor";
/* the engine's own names: an actor called this would clash with its functions (Camera_Init) */
static const char* kEngineNames[] = { "Actor", "ActorProp", "Anim", "AnimPlayer", "Audio", "AudioMusic", "Camera",
    "Collider", "Collision", "Controller", "CsFunc", "Cutscene", "Debug", "DebugDraw", "DevTools", "Engine", "Env",
    "Environment", "Fade", "Fault", "Flags", "Fog", "Font", "Game", "Gfx", "Hud", "HudItem", "HudLayout", "Input",
    "Lighting", "Load", "Material", "Math", "Matrix", "Mesh", "Message", "Music", "Object", "Play", "Platform",
    "PostFx", "Random", "Save", "Scene", "Seq", "Skel", "Skeleton", "Sky", "Skybox", "Sound", "Sprite", "Texture",
    "Vec3f", "Wav", "MyActor" };

static bool sOpen = false;
static char sName[64] = "";
static char sDebugName[64] = "";
static int sObject = 0;   // index in sObjects (0 = keep the template's)
static int sCategory = 0; // index in sCategories (0 = keep the template's)
static std::string sStatus;
static bool sStatusError = false;

static std::vector<std::string> sObjects;    // OBJECT_* enums from the object table
static std::vector<std::string> sCategories; // ACTOR_CATEGORY_*

static std::string Path(const std::string& rel)
{
    return std::string(kTop) + "/" + rel;
}

static std::string GamePath(const std::string& rel)
{
    return std::string(kGame) + "/" + rel;
}

static bool ReadFile(const std::string& path, std::string* out)
{
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open())
        return false;
    std::stringstream ss;
    ss << in.rdbuf();
    *out = ss.str();
    return true;
}

static bool WriteFile(const std::string& path, const std::string& text)
{
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open())
        return false;
    out << text;
    return out.good();
}

static bool Exists(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

static void ScanTables()
{
    sObjects.assign(1, "(as in the template)");
    std::string text;
    if (ReadFile(GamePath("tables/object_table.h"), &text))
    {
        std::regex re(R"(DEFINE_OBJECT(?:_KEEP)?\s*\(\s*(\w+)\s*,)");
        for (std::sregex_iterator it(text.begin(), text.end(), re), end; it != end; ++it)
            sObjects.push_back((*it)[1].str());
    }

    sCategories.assign(1, "(as in the template)");
    if (ReadFile(Path("include/actor.h"), &text))
    {
        std::regex re(R"(\b(ACTOR_CATEGORY_\w+)\s*,)");
        for (std::sregex_iterator it(text.begin(), text.end(), re), end; it != end; ++it)
            if ((*it)[1].str() != "ACTOR_CATEGORY_MAX")
                sCategories.push_back((*it)[1].str());
    }
}

/* "bomb", "Bomb", "arrow fire", "arrow_fire" -> "Bomb" / "ArrowFire" */
static std::string PascalName(const char* input)
{
    std::string out;
    bool upper = true;
    for (const char* c = input; *c; c++)
    {
        if (isalnum((unsigned char)*c))
        {
            out += upper ? (char)toupper((unsigned char)*c) : *c;
            upper = false;
        }
        else
        {
            upper = true; // space, _ and - start a new word
        }
    }
    if (!out.empty() && isdigit((unsigned char)out[0]))
        out.clear(); // C names cannot start with a digit
    return out;
}

/* "ArrowFire" -> "arrow_fire" */
static std::string SnakeName(const std::string& pascal)
{
    std::string out;
    for (size_t i = 0; i < pascal.size(); i++)
    {
        char c = pascal[i];
        if (isupper((unsigned char)c) && i > 0)
            out += '_';
        out += (char)tolower((unsigned char)c);
    }
    return out;
}

static std::string Upper(std::string s)
{
    for (char& c : s)
        c = (char)toupper((unsigned char)c);
    return s;
}

struct NewActor
{
    std::string pascal;  // Bomb
    std::string type;    // Bomb
    std::string snake;   // bomb
    std::string idEnum;  // ACTOR_BOMB
    std::string debug;   // Bomb
    std::string dir;     // actors/bomb (in the game project)
    std::string problem; // why it cannot be made ("" = ok)
};

static NewActor Describe()
{
    NewActor a;
    a.pascal = PascalName(sName);
    if (a.pascal.empty())
    {
        a.problem = "Type a name (letters and digits).";
        return a;
    }
    a.type = a.pascal;
    a.snake = SnakeName(a.pascal);
    a.idEnum = "ACTOR_" + Upper(SnakeName(a.pascal));
    a.debug = sDebugName[0] ? sDebugName : a.pascal;
    a.dir = "actors/" + a.snake; // in the game project

    for (char c : a.debug)
        if (c == '"' || c == '\\')
            a.problem = "The debug name cannot contain \" or \\.";

    bool engineName = false;
    for (const char* n : kEngineNames)
        engineName = engineName || a.type == n;
    if (engineName)
        a.problem = a.type + " is a name the engine uses: pick another (\"" + a.type + "Thing\", ...).";
    else if (Exists(GamePath(a.dir)))
        a.problem = a.dir + " exists already.";
    else
    {
        std::string table;
        if (!ReadFile(GamePath("tables/actor_table.h"), &table))
            a.problem = "Cannot read tables/actor_table.h.";
        else if (std::regex_search(table, std::regex("\\b(" + a.type + "|" + a.idEnum + ")\\b")))
            a.problem = a.type + " / " + a.idEnum + " is in the actor table already.";
    }
    return a;
}

static std::string FromTemplate(std::string text, const NewActor& a, bool header)
{
    // Header guard (the template's may be wrong, so take whatever it is).
    std::string guard = Upper(a.snake) + "_H";
    text = std::regex_replace(text, std::regex(R"(#ifndef\s+\w+\s*\n#define\s+\w+)"),
                              "#ifndef " + guard + "\n#define " + guard,
                              std::regex_constants::format_first_only);

    // Names: MyActor_Init, MyActorActionFunc, struct MyActor, my_actor.h, ...
    text = std::regex_replace(text, std::regex(kTemplateName), a.type);
    text = std::regex_replace(text, std::regex(kTemplateSnake), a.snake);

    if (!header)
    {
        text = std::regex_replace(text, std::regex(R"(\.id\s*=\s*\w+)"), ".id = " + a.idEnum);
        if (sObject > 0 && sObject < (int)sObjects.size())
            text = std::regex_replace(text, std::regex(R"(\.objectId\s*=\s*\w+)"), ".objectId = " + sObjects[sObject]);
        if (sCategory > 0 && sCategory < (int)sCategories.size())
            text = std::regex_replace(text, std::regex(R"(\.type\s*=\s*\w+)"), ".type = " + sCategories[sCategory]);
    }
    return text;
}

static void Create()
{
    NewActor a = Describe();
    if (!a.problem.empty())
    {
        sStatus = a.problem;
        sStatusError = true;
        return;
    }

    std::string tc, th, table;
    // the game's own template (actors/my_actor) if it has one, else the engine's
    std::string tdir = GamePath(std::string("actors/") + kTemplateSnake + "/" + kTemplateSnake);
    if (!Exists(tdir + ".c") || !Exists(tdir + ".h"))
        tdir = std::string(NENGINE_TOP_DIR) + "/template/actor/" + kTemplateSnake + "/" + kTemplateSnake;
    if (!ReadFile(tdir + ".c", &tc) || !ReadFile(tdir + ".h", &th))
    {
        sStatus = "Cannot read the template " + tdir + ".c/.h";
        sStatusError = true;
        return;
    }
    if (!ReadFile(GamePath("tables/actor_table.h"), &table))
    {
        sStatus = "Cannot read tables/actor_table.h";
        sStatusError = true;
        return;
    }

    if (mkdir(GamePath(a.dir).c_str(), 0755) != 0)
    {
        sStatus = "Cannot make " + a.dir;
        sStatusError = true;
        return;
    }

    std::string base = a.dir + "/" + a.snake;
    bool ok = WriteFile(GamePath(base + ".c"), FromTemplate(tc, a, false)) &&
              WriteFile(GamePath(base + ".h"), FromTemplate(th, a, true));

    if (ok)
    {
        if (!table.empty() && table.back() != '\n')
            table += '\n';
        table += "DEFINE_ACTOR(" + a.type + ", " + a.idEnum + ", \"" + a.debug + "\")\n";
        ok = WriteFile(GamePath("tables/actor_table.h"), table);
    }

    if (!ok)
    {
        // Leave nothing half made behind.
        remove(GamePath(base + ".c").c_str());
        remove(GamePath(base + ".h").c_str());
        rmdir(GamePath(a.dir).c_str());
        sStatus = "Could not write the files; nothing was added.";
        sStatusError = true;
        return;
    }

    sStatus = "Made " + a.type + " (" + base + ".c/.h) and added " + a.idEnum +
              " to the actor table.\nWith Project > Auto Reload Game Code on, the editor builds itself\n"
              "again and starts again with it in a few seconds (else: make e).";
    sStatusError = false;
    sName[0] = '\0';
    sDebugName[0] = '\0';
}

void ActorCreate_Open(void)
{
    sOpen = true;
    sStatus.clear();
    ScanTables();
}

void ActorCreate_Draw(void)
{
    if (!sOpen)
        return;

    ImGui::SetNextWindowSize(ImVec2(460, 0), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("New Actor", &sOpen))
    {
        ImGui::End();
        return;
    }

    ImGui::TextDisabled("Copies %s (your actors/%s, else the engine's template/actor/%s) with a new name.",
                        kTemplateName, kTemplateSnake, kTemplateSnake);

    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    bool enter = ImGui::InputTextWithHint("Name", "Bomb, ArrowFire, ...", sName, sizeof(sName),
                                          ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::InputTextWithHint("Debug name", "shown in the editor (default: the name)", sDebugName, sizeof(sDebugName));

    if (sObjects.empty())
        ScanTables();
    if (ImGui::BeginCombo("Object", sObjects[sObject < (int)sObjects.size() ? sObject : 0].c_str()))
    {
        for (int i = 0; i < (int)sObjects.size(); i++)
            if (ImGui::Selectable(sObjects[i].c_str(), sObject == i))
                sObject = i;
        ImGui::EndCombo();
    }
    if (ImGui::BeginCombo("Category", sCategories[sCategory < (int)sCategories.size() ? sCategory : 0].c_str()))
    {
        for (int i = 0; i < (int)sCategories.size(); i++)
            if (ImGui::Selectable(sCategories[i].c_str(), sCategory == i))
                sCategory = i;
        ImGui::EndCombo();
    }

    NewActor a = Describe();
    ImGui::Separator();
    if (a.problem.empty())
    {
        ImGui::Text("Struct / functions: %s, %s_Init, ...", a.type.c_str(), a.type.c_str());
        ImGui::Text("Files:   %s/%s.c, .h", a.dir.c_str(), a.snake.c_str());
        ImGui::Text("Table:   DEFINE_ACTOR(%s, %s, \"%s\")", a.type.c_str(), a.idEnum.c_str(), a.debug.c_str());
    }
    else if (sName[0])
    {
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.3f, 1.0f), "%s", a.problem.c_str());
    }

    ImGui::BeginDisabled(!a.problem.empty());
    if (ImGui::Button("Create actor") || (enter && a.problem.empty()))
        Create();
    ImGui::EndDisabled();

    if (!sStatus.empty())
    {
        if (sStatusError)
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", sStatus.c_str());
        else
            ImGui::TextWrapped("%s", sStatus.c_str());
    }

    ImGui::End();
}
