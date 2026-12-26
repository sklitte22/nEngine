/*
 * Wavs: see editor_wav.hpp. The table is read again when the file changes
 * (someone edited it by hand) and written at once when something changes here.
 */
#include "editor_wav.hpp"
#include "editor_sound.hpp"
#include "editor_status.hpp"
#include "imgui.h"
#include "raylib.h"

#include <nfd.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <regex>
#include <string>
#include <vector>

#define this _this
extern "C"
{
#include "audio.h"
const char* Engine_GetAssetPath(const char* relative_path);
}
#undef this

namespace fs = std::filesystem;

static const std::string kGameDir = NENGINE_GAME_DIR;

struct WavRow
{
    std::string id;   // WAV_JUMP
    std::string file; // assets/audio/sounds/<file>.wav
    float volume;
    bool loop;
};

struct WavInfo // from the file's header, for the table
{
    long long time = -1;
    bool ok = false;
    int rate = 0, channels = 0, bits = 0;
    unsigned frames = 0;
    unsigned bytes = 0;
};

static bool sOpen;
static std::vector<WavRow> sRows;
static long long sTableTime = -1;
static double sLastCheck = -10.0;
static int sSelected = -1;
static std::string sPlaying; // the file the preview plays
static bool sAudioReady;
static float sPreviewReverb = 0.0f;
static float sRoom = 0.5f, sDamping = 0.5f;
static bool sImportMono = true;
static int sImportRate = 32000; // 0: as it is
static std::vector<std::pair<std::string, WavInfo>> sInfo;

void WavEditor_Toggle(void) { sOpen = !sOpen; }
bool WavEditor_IsOpen(void) { return sOpen; }

static std::string TablePath() { return kGameDir + "/tables/wav_table.h"; }
static std::string SoundDir() { return kGameDir + "/assets/audio/sounds"; }
static std::string WavPath(const std::string& file) { return SoundDir() + "/" + file + ".wav"; }

static long long FileTime(const std::string& path)
{
    std::error_code ec;
    if (!fs::exists(path, ec))
        return 0;
    return (long long)fs::last_write_time(path, ec).time_since_epoch().count();
}

/* ---------------------------------------------------------------- names */

static bool IsCName(const std::string& s)
{
    if (s.empty() || !(isalpha((unsigned char)s[0]) || s[0] == '_'))
        return false;
    for (char c : s)
        if (!(isalnum((unsigned char)c) || c == '_'))
            return false;
    return true;
}

// "Big Door (open).WAV" -> "big_door_open"
static std::string FileNameFrom(const std::string& stem)
{
    std::string out;
    for (char c : stem)
    {
        if (isalnum((unsigned char)c))
            out += (char)tolower((unsigned char)c);
        else if (!out.empty() && out.back() != '_')
            out += '_';
    }
    while (!out.empty() && out.back() == '_')
        out.pop_back();
    if (out.empty() || isdigit((unsigned char)out[0]))
        out = "wav_" + out;
    return out;
}

static std::string IdFrom(const std::string& file)
{
    std::string id = "WAV_";
    for (char c : file)
        id += (char)toupper((unsigned char)c);
    return id;
}

static int FindFile(const std::string& file)
{
    for (int i = 0; i < (int)sRows.size(); i++)
        if (sRows[i].file == file)
            return i;
    return -1;
}

static bool IdUsed(const std::string& id, int except)
{
    for (int i = 0; i < (int)sRows.size(); i++)
        if (i != except && sRows[i].id == id)
            return true;
    return false;
}

/* ---------------------------------------------------------------- the table */

static void ReadTable(bool force)
{
    double now = ImGui::GetTime();
    if (!force && now - sLastCheck < 1.0 && sTableTime >= 0)
        return;
    sLastCheck = now;
    long long t = FileTime(TablePath());
    if (!force && t == sTableTime)
        return;
    sTableTime = t;
    sRows.clear();
    std::ifstream in(TablePath());
    std::string line;
    std::regex re(R"re(^\s*DEFINE_WAV\s*\(\s*([A-Za-z_]\w*)\s*,\s*([A-Za-z_]\w*)\s*,\s*([-+0-9.eE]+)f?\s*,\s*(\w+)\s*\))re");
    while (std::getline(in, line))
    {
        std::smatch m;
        if (!std::regex_search(line, m, re))
            continue;
        std::string loop = m[4].str();
        sRows.push_back({ m[1].str(), m[2].str(), (float)atof(m[3].str().c_str()), loop == "WAV_LOOP" || loop == "true" });
    }
    if (sSelected >= (int)sRows.size())
        sSelected = -1;
}

static void WriteTable()
{
    std::error_code ec;
    fs::create_directories(kGameDir + "/tables", ec);
    std::ofstream out(TablePath());
    out << "/* The game's wavs: DEFINE_WAV(ID, file, volume, WAV_ONCE / WAV_LOOP),\n"
           " * file = assets/audio/sounds/<file>.wav. Play one: Wav_Play(&pos, reverb, ID)\n"
           " * (include/wav.h). Edit it in the editor: Tools > Wavs. */\n";
    for (const WavRow& r : sRows)
    {
        char vol[32];
        snprintf(vol, sizeof(vol), "%.2ff", r.volume);
        out << "DEFINE_WAV(" << r.id << ", " << r.file << ", " << vol << ", " << (r.loop ? "WAV_LOOP" : "WAV_ONCE") << ")\n";
    }
    out.close();
    sTableTime = FileTime(TablePath());
}

/* ---------------------------------------------------------------- wav files */

static unsigned Le32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24); }
static unsigned Le16(const unsigned char* p) { return p[0] | (p[1] << 8); }

static WavInfo ReadInfo(const std::string& path)
{
    WavInfo info;
    info.time = FileTime(path);
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return info;
    std::vector<unsigned char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    info.bytes = (unsigned)d.size();
    if (d.size() < 12 || memcmp(&d[0], "RIFF", 4) != 0 || memcmp(&d[8], "WAVE", 4) != 0)
        return info;
    unsigned dataSize = 0;
    bool fmt = false;
    for (size_t p = 12; p + 8 <= d.size();)
    {
        unsigned len = Le32(&d[p + 4]);
        if (memcmp(&d[p], "fmt ", 4) == 0 && p + 24 <= d.size())
        {
            fmt = Le16(&d[p + 8]) == 1; // PCM
            info.channels = (int)Le16(&d[p + 10]);
            info.rate = (int)Le32(&d[p + 12]);
            info.bits = (int)Le16(&d[p + 22]);
        }
        else if (memcmp(&d[p], "data", 4) == 0)
            dataSize = std::min<unsigned>(len, (unsigned)(d.size() - p - 8));
        p += 8 + len + (len & 1);
    }
    info.ok = fmt && (info.bits == 8 || info.bits == 16) && (info.channels == 1 || info.channels == 2) && dataSize > 0;
    if (info.ok)
        info.frames = dataSize / (unsigned)(info.channels * info.bits / 8);
    return info;
}

static const WavInfo& Info(const std::string& file)
{
    std::string path = WavPath(file);
    for (auto& e : sInfo)
        if (e.first == file)
        {
            if (FileTime(path) != e.second.time)
                e.second = ReadInfo(path);
            return e.second;
        }
    sInfo.push_back({ file, ReadInfo(path) });
    return sInfo.back().second;
}

// wavs in assets/audio/sounds not in the table yet
static std::vector<std::string> FilesNotInTable()
{
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::directory_iterator it(SoundDir(), ec), end; !ec && it != end; it.increment(ec))
    {
        if (it->path().extension() != ".wav")
            continue;
        std::string name = it->path().stem().string();
        if (FindFile(name) < 0)
            out.push_back(name);
    }
    std::sort(out.begin(), out.end());
    return out;
}

static void AddRow(const std::string& file)
{
    std::string id = IdFrom(file);
    std::string base = id;
    for (int n = 2; IdUsed(id, -1); n++)
        id = base + "_" + std::to_string(n);
    sRows.push_back({ id, file, 1.0f, false });
    sSelected = (int)sRows.size() - 1;
}

/* wav, mp3, ogg ... -> assets/audio/sounds/<name>.wav, 16-bit, and a line in the table */
static void ImportFiles(const std::vector<std::string>& paths)
{
    int ok = 0;
    std::string last, failed;
    std::error_code ec;
    fs::create_directories(SoundDir(), ec);
    for (const std::string& src : paths)
    {
        Wave w = LoadWave(src.c_str());
        if (w.data == nullptr || w.frameCount == 0)
        {
            failed += (failed.empty() ? "" : ", ") + fs::path(src).filename().string();
            continue;
        }
        int rate = sImportRate > 0 ? std::min<int>(sImportRate, (int)w.sampleRate) : (int)w.sampleRate;
        int channels = sImportMono ? 1 : std::min<int>(2, (int)w.channels);
        WaveFormat(&w, rate, 16, channels);
        std::string name = FileNameFrom(fs::path(src).stem().string());
        bool written = ExportWave(w, WavPath(name).c_str());
        UnloadWave(w);
        if (!written)
        {
            failed += (failed.empty() ? "" : ", ") + name;
            continue;
        }
        if (FindFile(name) < 0)
            AddRow(name);
        else
            sSelected = FindFile(name); // imported again: the same ID, the new sound
        last = name;
        ok++;
    }
    if (ok > 0)
    {
        WriteTable();
        if (sAudioReady)
            Sound_StopAll(), Audio_UnloadAll(); // a wav that changed is read again
    }
    if (!failed.empty())
        Status_Set(STATUS_ERROR, "Could not import: " + failed + " (wav, mp3, ogg or qoa)");
    else if (ok > 0)
        Status_Set(STATUS_INFO, std::to_string(ok) + " wav" + (ok > 1 ? "s" : "") + " imported (" + IdFrom(last) +
                                    "...): the game knows new IDs after the rebuild.");
}

static void ImportDialog()
{
    const nfdpathset_t* set = nullptr;
    nfdfilteritem_t filter = { "Sound", "wav,mp3,ogg,qoa" };
    if (NFD_OpenDialogMultiple(&set, &filter, 1, nullptr) != NFD_OKAY)
        return;
    nfdpathsetsize_t n = 0;
    NFD_PathSet_GetCount(set, &n);
    std::vector<std::string> paths;
    for (nfdpathsetsize_t i = 0; i < n; i++)
    {
        nfdchar_t* p = nullptr;
        if (NFD_PathSet_GetPath(set, i, &p) == NFD_OKAY)
        {
            paths.push_back(p);
            NFD_PathSet_FreePath(p);
        }
    }
    NFD_PathSet_Free(set);
    ImportFiles(paths);
}

/* ---------------------------------------------------------------- preview */

static void EnsureAudio()
{
    if (sAudioReady)
        return;
    Audio_Init(); // once for the whole editor (the Sound Editor's too)
    sAudioReady = true;
}

void EditorAudio_Ensure(void) { EnsureAudio(); }

static bool IsPlaying(const std::string& file)
{
    if (!sPlaying.empty() && !(sAudioReady && Sound_IsPlaying(sPlaying.c_str())))
        sPlaying.clear();
    return !file.empty() && sPlaying == file;
}

static void PlayButton(const std::string& file, float volume, bool loop)
{
    ImGui::PushID(file.c_str());
    if (IsPlaying(file))
    {
        if (ImGui::SmallButton("Stop"))
        {
            Sound_Stop(file.c_str());
            sPlaying.clear();
        }
    }
    else if (ImGui::SmallButton("Play"))
    {
        EnsureAudio();
        Audio_SetReverb(sRoom, sDamping);
        if (!sPlaying.empty())
            Sound_Stop(sPlaying.c_str());
        Sound_Start(file.c_str(), nullptr, volume, 1.0f, sPreviewReverb, loop ? 1 : 0);
        if (Sound_IsPlaying(file.c_str()))
            sPlaying = file;
        else
            Status_Set(STATUS_ERROR, "Could not play assets/audio/sounds/" + file + ".wav");
    }
    ImGui::PopID();
}

/* ---------------------------------------------------------------- the window */

void WavEditor_Draw(void)
{
    // the editor's audio runs once a frame: here unless the Sound Editor runs it
    if (sAudioReady && !SoundEditor_AudioRunning())
        Audio_Update();
    if (!sOpen)
        return;
    ReadTable(false);

    ImGui::SetNextWindowSize(ImVec2(640, 460), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Wavs", &sOpen))
    {
        ImGui::End();
        return;
    }

    if (ImGui::Button("Import..."))
        ImportDialog();
    ImGui::SetItemTooltip("wav, mp3, ogg: each becomes assets/audio/sounds/<name>.wav and a line in the table.\n"
                          "Again with the same name: the sound is replaced, the ID stays.");
    ImGui::SameLine();
    ImGui::Checkbox("Mono", &sImportMono);
    ImGui::SetItemTooltip("Sounds in the world are heard left/right by where they are, so stereo only costs\n"
                          "twice the memory. Keep stereo for menu sounds and ambience.");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110);
    const char* rates[] = { "32000 Hz", "22050 Hz", "16000 Hz", "as it is" };
    const int rateValues[] = { 32000, 22050, 16000, 0 };
    int rateSel = 3;
    for (int i = 0; i < 4; i++)
        if (rateValues[i] == sImportRate)
            rateSel = i;
    if (ImGui::Combo("##rate", &rateSel, rates, 4))
        sImportRate = rateValues[rateSel];
    ImGui::SetItemTooltip("The game mixes at 32000 Hz: more is only more memory. 22050 / 16000: smaller, duller.");

    ImGui::SameLine(0, 20);
    ImGui::SetNextItemWidth(90);
    ImGui::SliderFloat("Reverb", &sPreviewReverb, 0.0f, 1.0f, "%.2f");
    ImGui::SetItemTooltip("How Play sounds: Wav_Play's reverb (0 = dry). The room: below.");

    ImGui::Separator();
    bool changed = false;
    int moveFrom = -1, moveTo = -1, removeAt = -1;
    if (ImGui::BeginTable("wavs", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY,
                          ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 5)))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 40);
        ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("Volume", ImGuiTableColumnFlags_WidthFixed, 80);
        ImGui::TableSetupColumn("Loop", ImGuiTableColumnFlags_WidthFixed, 34);
        ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch, 2.4f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 66);
        ImGui::TableHeadersRow();
        for (int i = 0; i < (int)sRows.size(); i++)
        {
            WavRow& r = sRows[i];
            ImGui::PushID(i);
            ImGui::TableNextRow();
            if (i == sSelected)
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImGuiCol_Header));
            ImGui::TableNextColumn();
            PlayButton(r.file, r.volume, r.loop);

            ImGui::TableNextColumn();
            char id[64];
            snprintf(id, sizeof(id), "%s", r.id.c_str());
            ImGui::SetNextItemWidth(-FLT_MIN);
            bool bad = !IsCName(r.id) || IdUsed(r.id, i);
            if (bad)
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0.4f, 0.4f, 1));
            if (ImGui::InputText("##id", id, sizeof(id), ImGuiInputTextFlags_CharsUppercase))
                r.id = id;
            if (bad)
                ImGui::PopStyleColor();
            if (ImGui::IsItemActivated())
                sSelected = i;
            if (ImGui::IsItemDeactivatedAfterEdit())
            {
                if (IsCName(r.id) && !IdUsed(r.id, i))
                    changed = true;
                else
                    Status_Set(STATUS_WARNING, "The ID must be a C name (letters, digits, _) that no other wav has: not saved.");
            }

            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::SliderFloat("##vol", &r.volume, 0.0f, 2.0f, "%.2f");
            if (ImGui::IsItemDeactivatedAfterEdit())
                changed = true;

            ImGui::TableNextColumn();
            if (ImGui::Checkbox("##loop", &r.loop))
                changed = true;
            ImGui::SetItemTooltip("WAV_LOOP: plays until Wav_Stop (or its actor is gone)");

            ImGui::TableNextColumn();
            const WavInfo& in = Info(r.file);
            if (in.time == 0)
                ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "%s (no .wav)", r.file.c_str());
            else if (!in.ok)
                ImGui::TextColored(ImVec4(1, 0.6f, 0.2f, 1), "%s (not 8/16-bit PCM: import it again)", r.file.c_str());
            else
            {
                if (ImGui::Selectable(r.file.c_str(), i == sSelected, ImGuiSelectableFlags_AllowOverlap))
                    sSelected = i;
                ImGui::SameLine();
                ImGui::TextDisabled("%.2fs %s %dk %uKB", (float)in.frames / (float)std::max(1, in.rate),
                                    in.channels == 2 ? "st" : "mono", in.rate / 1000,
                                    (in.frames * in.channels * 2) / 1024);
            }

            ImGui::TableNextColumn();
            ImGui::BeginDisabled(i == 0);
            if (ImGui::SmallButton("^"))
                moveFrom = i, moveTo = i - 1;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(i == (int)sRows.size() - 1);
            if (ImGui::SmallButton("v"))
                moveFrom = i, moveTo = i + 1;
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::SmallButton("X"))
                removeAt = i;
            ImGui::SetItemTooltip("Take it out of the table (the .wav stays; code that uses the ID will not build)");
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (sRows.empty())
        ImGui::TextDisabled("No wavs yet: Import... one.");

    if (moveFrom >= 0)
    {
        std::swap(sRows[moveFrom], sRows[moveTo]);
        if (sSelected == moveFrom)
            sSelected = moveTo;
        changed = true;
    }
    if (removeAt >= 0)
    {
        sRows.erase(sRows.begin() + removeAt);
        sSelected = -1;
        changed = true;
    }

    // the line to put in the code
    ImGui::Separator();
    if (sSelected >= 0 && sSelected < (int)sRows.size())
    {
        char line[160];
        snprintf(line, sizeof(line), "Wav_Play(&this->actor.world.pos, %.2ff, %s);", sPreviewReverb, sRows[sSelected].id.c_str());
        ImGui::TextUnformatted(line);
        ImGui::SameLine();
        if (ImGui::SmallButton("Copy"))
        {
            ImGui::SetClipboardText(line);
            Status_Set(STATUS_INFO, std::string("Copied: ") + line);
        }
        ImGui::SetItemTooltip("#include \"wav.h\" in the actor. NULL instead of the position: heard everywhere (menus).");
    }
    else
        ImGui::TextDisabled("Pick a wav: its Wav_Play line shows here.");

    // wavs in the folder that the table does not have
    static std::string sAddFile;
    std::vector<std::string> files = FilesNotInTable();
    if (std::find(files.begin(), files.end(), sAddFile) == files.end())
        sAddFile = files.empty() ? std::string() : files[0];
    ImGui::SetNextItemWidth(180);
    if (ImGui::BeginCombo("##add", sAddFile.empty() ? "(all in the table)" : sAddFile.c_str()))
    {
        for (const std::string& f : files)
            if (ImGui::Selectable(f.c_str(), f == sAddFile))
                sAddFile = f;
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("Wavs in assets/audio/sounds that are not in the table yet");
    ImGui::SameLine();
    ImGui::BeginDisabled(sAddFile.empty() || !IsCName(sAddFile));
    if (ImGui::Button("Add to table"))
    {
        AddRow(sAddFile);
        changed = true;
    }
    ImGui::EndDisabled();
    if (!sAddFile.empty() && !IsCName(sAddFile))
        ImGui::SetItemTooltip("Only letters, digits and _ in the file name: Import... it to get one");

    // the room (Audio_SetReverb): only for Play here
    ImGui::SetNextItemWidth(120);
    ImGui::SliderFloat("Room", &sRoom, 0.0f, 1.0f, "%.2f");
    ImGui::SetItemTooltip("Audio_SetReverb(room, damping) in the game: 0 = a small room, 1 = a big hall");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120);
    ImGui::SliderFloat("Damping", &sDamping, 0.0f, 1.0f, "%.2f");
    ImGui::SetItemTooltip("0 = bright (stone), 1 = dull (soft walls, a forest)");
    ImGui::TextDisabled("Room and damping only change Play here: the game calls Audio_SetReverb(%.2ff, %.2ff).", sRoom, sDamping);

    if (changed)
    {
        WriteTable();
        Status_Set(STATUS_INFO, "Wav table saved: the game gets it after the rebuild.");
    }
    ImGui::End();
}
