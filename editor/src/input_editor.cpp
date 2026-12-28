#include "editor_input.hpp"

#include "imgui.h"
#include <raylib.h>
#include "pc_gamepad.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

extern "C"
{
#include "input_keys.h"
}

/* ========================================================================= */
/* Names (from the engine's lists in include/input_keys.h)                   */
/* ========================================================================= */

#define NAME_ONLY(n) #n,
#define NAME_CODE(n, code) { #n, code },

struct NamedCode
{
    const char* name;
    int code;
};

static const char* kGc[] = { NE_GC_BUTTONS(NAME_ONLY) };
static const char* kCtr[] = { NE_CTR_BUTTONS(NAME_ONLY) };
static const NamedCode kKeys[] = { NE_PC_KEYS(NAME_CODE) };
static const NamedCode kPads[] = { NE_PC_PADS(NAME_CODE) };

#undef NAME_ONLY
#undef NAME_CODE

static const int kGcCount = (int)(sizeof(kGc) / sizeof(kGc[0]));
static const int kCtrCount = (int)(sizeof(kCtr) / sizeof(kCtr[0]));
static const int kKeyCount = (int)(sizeof(kKeys) / sizeof(kKeys[0]));
static const int kPadCount = (int)(sizeof(kPads) / sizeof(kPads[0]));

static const int kMaxActions = 64; // INPUT_MAX in include/input.h

static int FindName(const char* const* list, int count, const std::string& name)
{
    for (int i = 0; i < count; i++)
    {
        if (name == list[i])
        {
            return i;
        }
    }
    return -1;
}

static int FindNamed(const NamedCode* list, int count, const std::string& name)
{
    for (int i = 0; i < count; i++)
    {
        if (name == list[i].name)
        {
            return i;
        }
    }
    return -1;
}

/* ========================================================================= */
/* State                                                                     */
/* ========================================================================= */

struct InputRow
{
    char name[64];
    bool engine; // INPUT_CONFIRM, INPUT_CANCEL, INPUT_SKIP: fixed name, always there
    int gc, ctr, key, pad; // indices into kGc, kCtr, kKeys, kPads
};

enum ListenMode
{
    LISTEN_NONE,
    LISTEN_KEY,
    LISTEN_PAD,
};

static bool sOpen = false;
static std::vector<InputRow> sRows;
static bool sDirty = false;
static std::string sStatus;
static bool sStatusBad = false;
static int sListenRow = -1;
static ListenMode sListenMode = LISTEN_NONE;

static std::string TablePath()
{
    return std::string(NENGINE_GAME_DIR) + "/tables/input_table.h";
}

static InputRow MakeRow(const char* name, bool engine, const char* gc, const char* ctr, const char* key, const char* pad)
{
    InputRow r = {};
    snprintf(r.name, sizeof(r.name), "%s", name);
    r.engine = engine;
    r.gc = FindName(kGc, kGcCount, gc);
    r.ctr = FindName(kCtr, kCtrCount, ctr);
    r.key = FindNamed(kKeys, kKeyCount, key);
    r.pad = FindNamed(kPads, kPadCount, pad);
    if (r.gc < 0) r.gc = 0;
    if (r.ctr < 0) r.ctr = 0;
    if (r.key < 0) r.key = 0;
    if (r.pad < 0) r.pad = 0;
    return r;
}

// The engine's defaults (src/code/input.c): used when the table has no line for them.
static void SetEngineRows()
{
    sRows.clear();
    sRows.push_back(MakeRow("INPUT_CONFIRM", true, "A", "A", "D", "RIGHT_FACE_DOWN"));
    sRows.push_back(MakeRow("INPUT_CANCEL", true, "B", "B", "SPACE", "RIGHT_FACE_RIGHT"));
    sRows.push_back(MakeRow("INPUT_SKIP", true, "START", "START", "ENTER", "MIDDLE_RIGHT"));
}

static std::string StripPrefix(const std::string& s, const char* prefix)
{
    size_t n = strlen(prefix);
    return s.compare(0, n, prefix) == 0 ? s.substr(n) : s;
}

static void Load()
{
    SetEngineRows();
    sDirty = false;
    sListenRow = -1;
    sListenMode = LISTEN_NONE;

    std::ifstream in(TablePath());
    if (!in)
    {
        sStatus = "No tables/input_table.h yet: Save makes one.";
        sStatusBad = false;
        return;
    }

    static const std::regex kLine(
        R"(^\s*DEFINE_(ENGINE_)?INPUT\s*\(\s*(\w+)\s*,\s*(\w+)\s*,\s*(\w+)\s*,\s*PC_KEY\s*\(\s*(\w+)\s*\)\s*,\s*PC_PAD\s*\(\s*(\w+)\s*\)\s*\))");
    std::string line;
    int unread = 0;
    while (std::getline(in, line))
    {
        std::smatch m;
        if (!std::regex_search(line, m, kLine))
        {
            if (line.find("DEFINE_") != std::string::npos && line.find("INPUT") != std::string::npos)
            {
                unread++;
            }
            continue;
        }
        bool engine = m[1].matched;
        std::string name = m[2];
        InputRow r = MakeRow(name.c_str(), engine, StripPrefix(m[3], "GC_").c_str(),
                             StripPrefix(m[4], "CTR_").c_str(), std::string(m[5]).c_str(), std::string(m[6]).c_str());
        if (engine)
        {
            for (InputRow& e : sRows)
            {
                if (e.engine && name == e.name)
                {
                    e = r;
                }
            }
        }
        else
        {
            sRows.push_back(r);
        }
    }
    sStatus = unread ? "Some lines could not be read and will be dropped on Save." : "";
    sStatusBad = unread != 0;
}

/* ========================================================================= */
/* Checks                                                                    */
/* ========================================================================= */

static bool IsIdentifier(const char* s)
{
    if (!s[0] || !(isalpha((unsigned char)s[0]) || s[0] == '_'))
    {
        return false;
    }
    for (const char* p = s; *p; p++)
    {
        if (!(isalnum((unsigned char)*p) || *p == '_'))
        {
            return false;
        }
    }
    return true;
}

// "" when the row's name is fine
static std::string NameProblem(int row)
{
    const char* n = sRows[row].name;
    if (!n[0])
    {
        return "needs a name";
    }
    if (!IsIdentifier(n))
    {
        return "letters, digits and _ only, not starting with a digit";
    }
    for (int i = 0; i < (int)sRows.size(); i++)
    {
        if (i != row && strcmp(sRows[i].name, n) == 0)
        {
            return "the same name is used twice";
        }
    }
    // Names the engine (or C) already uses: the table would not build.
    static const char* kTakenPrefixes[] = { "BTN_", "GC_", "CTR_", "NE_", "KEY_", "GAMEPAD_", "PAD_", "WPAD_" };
    for (const char* p : kTakenPrefixes)
    {
        if (strncmp(n, p, strlen(p)) == 0)
        {
            return std::string("names starting with ") + p + " are taken by the engine (try INPUT_" + (n + strlen(p)) + ")";
        }
    }
    static const char* kTaken[] = { "INPUT_ACTION_COUNT", "INPUT_ENGINE_COUNT", "INPUT_MAX", "PC_KEY", "PC_PAD",
                                    "DEFINE_INPUT", "DEFINE_ENGINE_INPUT", "BTN", "BTN_CHECK_ANY",
                                    "auto", "break", "case", "char", "const", "continue", "default", "do",
                                    "double", "else", "enum", "extern", "float", "for", "goto", "if", "inline",
                                    "int", "long", "register", "return", "short", "signed", "sizeof", "static",
                                    "struct", "switch", "typedef", "union", "unsigned", "void", "volatile",
                                    "while", "bool", "true", "false", "this", "NULL" };
    for (const char* t : kTaken)
    {
        if (strcmp(n, t) == 0)
        {
            return "this name is taken by the engine or by C";
        }
    }
    return "";
}

static std::string KeyNote(int row)
{
    const std::string k = kKeys[sRows[row].key].name;
    if (k == "F1" || k == "F2" || k == "F3" || k == "F4" || k == "F5" || k == "F6" || k == "F7" || k == "F8")
    {
        return "F1-F8 belong to the debug tools on PC (debug builds)";
    }
    if (k == "UP" || k == "DOWN" || k == "LEFT" || k == "RIGHT")
    {
        return "the arrow keys are the analog stick on PC";
    }
    if (k == "ESCAPE")
    {
        return "Escape closes the PC game window";
    }
    return "";
}

/* ========================================================================= */
/* Save                                                                      */
/* ========================================================================= */

static void Save()
{
    for (int i = 0; i < (int)sRows.size(); i++)
    {
        std::string p = NameProblem(i);
        if (!p.empty())
        {
            sStatus = std::string("Not saved: row ") + std::to_string(i + 1) + " " + p + ".";
            sStatusBad = true;
            return;
        }
    }
    if ((int)sRows.size() > kMaxActions)
    {
        sStatus = "Not saved: 64 actions at most.";
        sStatusBad = true;
        return;
    }

    size_t nameW = 14;
    for (const InputRow& r : sRows)
    {
        nameW = std::max(nameW, strlen(r.name) + 1);
    }

    std::ostringstream out;
    out << "/* Input actions (see the engine's include/input.h). Made by the editor's\n"
           " * Tools > Input window, which rewrites this file: comments here are not kept.\n"
           " * In code: Input_Pressed(play, INPUT_...), Input_Held, Input_Released.\n"
           " *\n"
           " * Wii column: GameCube controller. PC: a key and a gamepad button. */\n\n";

    char buf[256];
    bool wroteEngine = false;
    for (const InputRow& r : sRows)
    {
        if (!r.engine && wroteEngine)
        {
            out << "\n";
            wroteEngine = false;
        }
        std::string name = std::string(r.name) + ",";
        std::string gc = std::string("GC_") + kGc[r.gc] + ",";
        std::string ctr = std::string("CTR_") + kCtr[r.ctr] + ",";
        std::string key = std::string("PC_KEY(") + kKeys[r.key].name + "),";
        std::string pad = std::string("PC_PAD(") + kPads[r.pad].name + ")";
        snprintf(buf, sizeof(buf), "%s(%-*s %-10s %-11s %-18s %s)\n",
                 r.engine ? "DEFINE_ENGINE_INPUT" : "DEFINE_INPUT       ", (int)nameW, name.c_str(), gc.c_str(),
                 ctr.c_str(), key.c_str(), pad.c_str());
        out << buf;
        wroteEngine = r.engine;
    }

    std::string path = TablePath();
    std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary);
        if (!f)
        {
            sStatus = "Not saved: cannot write " + path;
            sStatusBad = true;
            return;
        }
        f << out.str();
    }
    std::remove(path.c_str());
    if (std::rename(tmp.c_str(), path.c_str()) != 0)
    {
        sStatus = "Not saved: cannot write " + path;
        sStatusBad = true;
        return;
    }
    sDirty = false;
    sStatus = "Saved. The game uses it after a rebuild (Play builds it).";
    sStatusBad = false;
}

/* ========================================================================= */
/* Listening for a key or a gamepad button                                   */
/* ========================================================================= */

static void StopListening()
{
    sListenRow = -1;
    sListenMode = LISTEN_NONE;
}

static void UpdateListening()
{
    if (sListenRow < 0 || sListenRow >= (int)sRows.size())
    {
        StopListening();
        return;
    }
    if (sListenMode == LISTEN_KEY)
    {
        if (IsKeyPressed(KEY_ESCAPE))
        {
            StopListening();
            return;
        }
        for (int i = 1; i < kKeyCount; i++)
        {
            if (IsKeyPressed(kKeys[i].code))
            {
                sRows[sListenRow].key = i;
                sDirty = true;
                StopListening();
                return;
            }
        }
    }
    else if (sListenMode == LISTEN_PAD)
    {
        if (IsKeyPressed(KEY_ESCAPE))
        {
            StopListening();
            return;
        }
        for (int i = 1; i < kPadCount; i++)
        {
            if (NE_Pad_Available() && NE_Pad_Pressed(kPads[i].code))
            {
                sRows[sListenRow].pad = i;
                sDirty = true;
                StopListening();
                return;
            }
        }
    }
}

/* ========================================================================= */
/* Window                                                                    */
/* ========================================================================= */

void InputEditor_Toggle(void)
{
    sOpen = !sOpen;
    if (sOpen)
    {
        Load();
    }
}

bool InputEditor_IsOpen(void) { return sOpen; }

bool InputEditor_WantsKeys(void) { return sOpen && sListenMode != LISTEN_NONE; }

static bool NameCombo(const char* id, int* value, const char* const* names, int count, const char* prefix)
{
    bool changed = false;
    char preview[64];
    snprintf(preview, sizeof(preview), "%s%s", *value ? prefix : "", names[*value]);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo(id, preview))
    {
        for (int i = 0; i < count; i++)
        {
            char label[64];
            snprintf(label, sizeof(label), "%s%s", i ? prefix : "", names[i]);
            if (ImGui::Selectable(label, i == *value))
            {
                *value = i;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

static bool NamedCombo(const char* id, int* value, const NamedCode* list, int count, float width)
{
    bool changed = false;
    ImGui::SetNextItemWidth(width);
    if (ImGui::BeginCombo(id, list[*value].name))
    {
        for (int i = 0; i < count; i++)
        {
            if (ImGui::Selectable(list[i].name, i == *value))
            {
                *value = i;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

void InputEditor_Draw(void)
{
    if (!sOpen)
    {
        return;
    }
    UpdateListening();

    ImGui::SetNextWindowSize(ImVec2(900, 420), ImGuiCond_FirstUseEver);
    char title[64];
    snprintf(title, sizeof(title), "Input%s###InputEditor", sDirty ? " *" : "");
    if (!ImGui::Begin(title, &sOpen))
    {
        ImGui::End();
        if (!sOpen)
        {
            StopListening();
        }
        return;
    }

    ImGui::TextDisabled("tables/input_table.h");
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Each row is an action. In code: Input_Pressed(play, INPUT_JUMP),\n"
                          "Input_Held and Input_Released. The name is the C name, as written.\n"
                          "The first three belong to the engine (messages, cutscene skip):\n"
                          "their buttons can change, their names cannot.\n"
                          "Wii = GameCube controller. The analog stick is not an action.");
    }

    if (ImGui::Button("Save"))
    {
        Save();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload"))
    {
        Load();
    }
    ImGui::SameLine();
    if (ImGui::Button("+ Add action"))
    {
        if ((int)sRows.size() < kMaxActions)
        {
            InputRow r = MakeRow("INPUT_NEW", false, "NONE", "NONE", "NONE", "NONE");
            int n = 2;
            while (true)
            {
                bool taken = false;
                for (const InputRow& o : sRows)
                {
                    taken |= strcmp(o.name, r.name) == 0;
                }
                if (!taken)
                {
                    break;
                }
                snprintf(r.name, sizeof(r.name), "INPUT_NEW%d", n++);
            }
            sRows.push_back(r);
            sDirty = true;
        }
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%d / %d", (int)sRows.size(), kMaxActions);
    if (!sStatus.empty())
    {
        ImGui::SameLine();
        ImGui::TextColored(sStatusBad ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f) : ImVec4(0.6f, 0.9f, 0.6f, 1.0f), "%s",
                           sStatus.c_str());
    }

    ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY |
                            ImGuiTableFlags_SizingStretchProp;
    int removeRow = -1;
    if (ImGui::BeginTable("##inputs", 6, flags))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 2.2f);
        ImGui::TableSetupColumn("Wii (GC pad)", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("3DS", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("PC key", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        ImGui::TableSetupColumn("PC gamepad", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 24.0f);
        ImGui::TableHeadersRow();

        for (int i = 0; i < (int)sRows.size(); i++)
        {
            InputRow& r = sRows[i];
            ImGui::PushID(i);
            ImGui::TableNextRow();

            // Name
            ImGui::TableNextColumn();
            if (r.engine)
            {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(r.name);
                ImGui::SameLine();
                ImGui::TextDisabled("engine");
            }
            else
            {
                std::string problem = NameProblem(i);
                if (!problem.empty())
                {
                    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.45f, 0.12f, 0.12f, 1.0f));
                }
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::InputText("##name", r.name, sizeof(r.name), ImGuiInputTextFlags_CharsNoBlank))
                {
                    sDirty = true;
                }
                if (!problem.empty())
                {
                    ImGui::PopStyleColor();
                    if (ImGui::IsItemHovered())
                    {
                        ImGui::SetTooltip("%s", problem.c_str());
                    }
                }
            }

            // Wii, 3DS
            ImGui::TableNextColumn();
            sDirty |= NameCombo("##gc", &r.gc, kGc, kGcCount, "");
            ImGui::TableNextColumn();
            sDirty |= NameCombo("##ctr", &r.ctr, kCtr, kCtrCount, "");

            // PC key: a list, or listen for the next key pressed
            ImGui::TableNextColumn();
            bool listenKey = sListenRow == i && sListenMode == LISTEN_KEY;
            if (listenKey)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.7f, 0.5f, 0.1f, 1.0f));
                if (ImGui::Button("Press a key... (Esc)", ImVec2(-FLT_MIN, 0)))
                {
                    StopListening();
                }
                ImGui::PopStyleColor();
            }
            else
            {
                float w = ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x;
                sDirty |= NamedCombo("##key", &r.key, kKeys, kKeyCount, w);
                std::string note = KeyNote(i);
                if (!note.empty() && ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("%s", note.c_str());
                }
                ImGui::SameLine();
                if (ImGui::Button(note.empty() ? "@##lk" : "!##lk", ImVec2(ImGui::GetFrameHeight(), 0)))
                {
                    sListenRow = i;
                    sListenMode = LISTEN_KEY;
                }
                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip(note.empty() ? "Listen: press the key to use" : "%s\nClick to listen for a key",
                                      note.c_str());
                }
            }

            // PC gamepad
            ImGui::TableNextColumn();
            bool listenPad = sListenRow == i && sListenMode == LISTEN_PAD;
            if (listenPad)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.7f, 0.5f, 0.1f, 1.0f));
                const char* label = NE_Pad_Available() ? "Press a pad button... (Esc)" : "No gamepad found (Esc)";
                if (ImGui::Button(label, ImVec2(-FLT_MIN, 0)))
                {
                    StopListening();
                }
                ImGui::PopStyleColor();
            }
            else
            {
                float w = ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x;
                sDirty |= NamedCombo("##pad", &r.pad, kPads, kPadCount, w);
                ImGui::SameLine();
                if (ImGui::Button("@##lp", ImVec2(ImGui::GetFrameHeight(), 0)))
                {
                    sListenRow = i;
                    sListenMode = LISTEN_PAD;
                }
                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("Listen: press the gamepad button to use");
                }
            }

            // Remove
            ImGui::TableNextColumn();
            if (!r.engine)
            {
                if (ImGui::SmallButton("x"))
                {
                    removeRow = i;
                }
                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("Remove this action (code that uses it stops building)");
                }
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    if (removeRow >= 0)
    {
        sRows.erase(sRows.begin() + removeRow);
        StopListening();
        sDirty = true;
    }

    ImGui::End();
    if (!sOpen)
    {
        StopListening();
    }
}
