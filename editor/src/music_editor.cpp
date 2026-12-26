#include "editor_music.hpp"
#include "editor_scene.hpp"
#include "editor_sound.hpp"
#include "editor_status.hpp"
#include "editor_wav.hpp"
#include "imgui.h"
#include "raylib.h"

#include <nfd.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#define this _this
extern "C"
{
#include "music.h"
#include "audio.h"
}
#undef this

namespace fs = std::filesystem;

static const std::string kGameDir = NENGINE_GAME_DIR;

struct MusicRow
{
    std::string file;  // assets/audio/seq/<file>.nseq, or assets/audio/music/<file>.qoa / .wav
    std::string title;
};

static bool sOpen = false;
static std::vector<MusicRow> sRows;
static long long sTableTime = -1;
static double sLastCheck = -10.0;
static std::string sPlayingFile; // the preview playing (Tools > Music / Scene Header)
static bool sPlayingEngine;      // ... by the engine (.qoa / .wav), not the Sound Editor (.nseq)
static bool sImportMono = false;
static int sImportRate = 32000;

void MusicEditor_Toggle(void) { sOpen = !sOpen; }
bool MusicEditor_IsOpen(void) { return sOpen; }

static std::string TablePath() { return kGameDir + "/tables/music_table.h"; }
static std::string SeqDir() { return kGameDir + "/assets/audio/seq"; }
static std::string MusicDir() { return kGameDir + "/assets/audio/music"; }

enum SongKind
{
    SONG_NONE,
    SONG_SEQ, // assets/audio/seq/<file>.nseq: a Sound Editor song (or the game's pack's)
    SONG_QOA, // assets/audio/music/<file>.qoa: streamed
    SONG_WAV, // assets/audio/music/<file>.wav: read whole
};

static SongKind KindOf(const std::string& file)
{
    std::error_code ec;
    if (fs::exists(SeqDir() + "/" + file + ".nseq", ec))
        return SONG_SEQ;
    if (fs::exists(MusicDir() + "/" + file + ".qoa", ec))
        return SONG_QOA;
    if (fs::exists(MusicDir() + "/" + file + ".wav", ec))
        return SONG_WAV;
    return SONG_NONE;
}

static long long FileTime(const std::string& path)
{
    std::error_code ec;
    if (!fs::exists(path, ec))
        return 0;
    return (long long)fs::last_write_time(path, ec).time_since_epoch().count();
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
    std::regex re(R"re(^\s*DEFINE_MUSIC\s*\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*,\s*"((?:[^"\\]|\\.)*)"\s*\))re");
    while (std::getline(in, line))
    {
        std::smatch m;
        if (!std::regex_search(line, m, re))
            continue;
        std::string title;
        std::string raw = m[2].str();
        for (size_t i = 0; i < raw.size(); i++)
        {
            if (raw[i] == '\\' && i + 1 < raw.size())
                i++;
            title += raw[i];
        }
        sRows.push_back({ m[1].str(), title });
    }
}

static std::string Escape(const std::string& s)
{
    std::string out;
    for (char c : s)
    {
        if (c == '"' || c == '\\')
            out += '\\';
        if (c != '\n' && c != '\r')
            out += c;
    }
    return out;
}

static void WriteTable()
{
    std::error_code ec;
    fs::create_directories(kGameDir + "/tables", ec);
    std::ofstream out(TablePath());
    out << "/* The game's music: DEFINE_MUSIC(file, \"Title\"), file = assets/audio/seq/<file>.nseq\n"
           " * (Sound Editor) or assets/audio/music/<file>.qoa / .wav.\n"
           " * The order is the order the editor and the music player show them in.\n"
           " * Edit it in the editor: Tools > Music. */\n";
    for (const MusicRow& r : sRows)
        out << "DEFINE_MUSIC(" << r.file << ", \"" << Escape(r.title) << "\")\n";
    out.close();
    sTableTime = FileTime(TablePath());
}

static bool IsCName(const std::string& s)
{
    if (s.empty() || !(isalpha((unsigned char)s[0]) || s[0] == '_'))
        return false;
    for (char c : s)
        if (!(isalnum((unsigned char)c) || c == '_'))
            return false;
    return true;
}

// the sequences in assets/audio/seq not in the table yet
static std::vector<std::string> SeqFilesNotInTable()
{
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::directory_iterator it(SeqDir(), ec), end; !ec && it != end; it.increment(ec))
    {
        if (it->path().extension() != ".nseq")
            continue;
        std::string name = it->path().stem().string();
        bool used = std::any_of(sRows.begin(), sRows.end(), [&](const MusicRow& r) { return r.file == name; });
        if (!used)
            out.push_back(name);
    }
    for (fs::directory_iterator it(MusicDir(), ec), end; !ec && it != end; it.increment(ec))
    {
        if (it->path().extension() != ".qoa" && it->path().extension() != ".wav")
            continue;
        std::string name = it->path().stem().string();
        bool used = std::any_of(sRows.begin(), sRows.end(), [&](const MusicRow& r) { return r.file == name; }) ||
                    std::find(out.begin(), out.end(), name) != out.end();
        if (!used)
            out.push_back(name);
    }
    // natural order: seq_2 before seq_10
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
        size_t i = 0;
        while (i < a.size() && i < b.size() && a[i] == b[i] && !isdigit((unsigned char)a[i]))
            i++;
        if (i < a.size() && i < b.size() && isdigit((unsigned char)a[i]) && isdigit((unsigned char)b[i]))
        {
            long na = strtol(a.c_str() + i, nullptr, 10), nb = strtol(b.c_str() + i, nullptr, 10);
            if (na != nb)
                return na < nb;
        }
        return a < b;
    });
    return out;
}

static std::string TitleFromFile(const std::string& file)
{
    std::string t = file;
    std::replace(t.begin(), t.end(), '_', ' ');
    if (!t.empty())
        t[0] = (char)toupper((unsigned char)t[0]);
    return t;
}

/* ---------------------------------------------------------------- preview */

static bool IsPlaying(const std::string& file)
{
    bool on = sPlayingEngine ? AudioMusic_IsPlaying() : SoundEditor_IsPreviewPlaying();
    if (sPlayingFile.empty() || !on)
        sPlayingFile.clear();
    return !file.empty() && sPlayingFile == file;
}

static void StopPreview()
{
    if (sPlayingEngine)
        AudioMusic_Stop(0);
    else
        SoundEditor_StopPreview();
    sPlayingFile.clear();
}

static void PlayButton(const std::string& file)
{
    ImGui::PushID(file.c_str());
    if (IsPlaying(file))
    {
        if (ImGui::SmallButton("Stop"))
            StopPreview();
    }
    else if (ImGui::SmallButton("Play"))
    {
        if (!sPlayingFile.empty())
            StopPreview();
        SongKind kind = KindOf(file);
        bool ok;
        if (kind == SONG_SEQ)
        {
            sPlayingEngine = false;
            ok = SoundEditor_PreviewSequence(file.c_str());
        }
        else
        {
            sPlayingEngine = true;
            EditorAudio_Ensure();
            ok = kind != SONG_NONE && AudioMusic_Play(file.c_str(), 0, true);
        }
        if (ok)
            sPlayingFile = file;
        else
            Status_Set(STATUS_ERROR, "Could not play " + file + " (assets/audio/seq/*.nseq or assets/audio/music/*.qoa / *.wav)");
    }
    ImGui::PopID();
}

/* ---------------------------------------------------------------- import (.qoa) */

// "Main Theme (final).mp3" -> "main_theme_final"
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
        out = "song_" + out;
    return out;
}

static std::string TitleFromStem(const std::string& stem)
{
    std::string t;
    bool start = true;
    for (char c : stem)
    {
        if (c == '_' || c == '-' || c == ' ')
        {
            if (!t.empty() && t.back() != ' ')
                t += ' ';
            start = true;
        }
        else
        {
            t += start ? (char)toupper((unsigned char)c) : c;
            start = false;
        }
    }
    return t;
}

struct QoaInfo
{
    long long time = -1;
    unsigned samples = 0, rate = 0, channels = 0;
    unsigned loopStart = 0, loopEnd = 0; // in samples (end 0: none)
    unsigned long long bytes = 0;
    long long dataEnd = 0; // where the frames end (the loop trailer goes there)
};

static unsigned Be32(const unsigned char* p) { return ((unsigned)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

static unsigned QoaFrameBytes(unsigned channels, unsigned samples)
{
    unsigned slices = (samples + 19) / 20;
    return 8 + 16 * channels + slices * 8 * channels;
}

static QoaInfo ReadQoa(const std::string& path)
{
    QoaInfo q;
    std::error_code ec;
    q.time = (long long)fs::last_write_time(path, ec).time_since_epoch().count();
    q.bytes = fs::file_size(path, ec);
    std::ifstream f(path, std::ios::binary);
    unsigned char h[16];
    if (!f.read((char*)h, 16) || memcmp(h, "qoaf", 4) != 0)
        return q;
    q.samples = Be32(h + 4);
    q.channels = h[8];
    q.rate = ((unsigned)h[9] << 16) | (h[10] << 8) | h[11];
    if (q.samples == 0 || q.channels == 0)
        return q;
    unsigned frames = (q.samples + 5119) / 5120;
    q.dataEnd = 8 + (long long)(frames - 1) * QoaFrameBytes(q.channels, 5120) +
                QoaFrameBytes(q.channels, q.samples - (frames - 1) * 5120);
    unsigned char t[12];
    f.seekg(q.dataEnd);
    if (f.read((char*)t, 12) && memcmp(t, "nlop", 4) == 0)
    {
        q.loopStart = Be32(t + 4);
        q.loopEnd = Be32(t + 8);
    }
    return q;
}

static const QoaInfo& QoaOf(const std::string& file)
{
    static std::vector<std::pair<std::string, QoaInfo>> cache;
    std::string path = MusicDir() + "/" + file + ".qoa";
    std::error_code ec;
    long long t = (long long)fs::last_write_time(path, ec).time_since_epoch().count();
    for (auto& e : cache)
        if (e.first == file)
        {
            if (e.second.time != t)
                e.second = ReadQoa(path);
            return e.second;
        }
    cache.push_back({ file, ReadQoa(path) });
    return cache.back().second;
}

/* the loop: from start (samples) to the end of the song; start 0 = the whole song */
static bool WriteLoop(const std::string& file, unsigned start)
{
    std::string path = MusicDir() + "/" + file + ".qoa";
    QoaInfo q = ReadQoa(path);
    if (q.samples == 0 || q.dataEnd <= 0)
        return false;
    std::error_code ec;
    fs::resize_file(path, (uintmax_t)q.dataEnd, ec); // the old trailer off
    if (ec)
        return false;
    if (start == 0 || start >= q.samples)
        return true;
    std::ofstream f(path, std::ios::binary | std::ios::app);
    unsigned char t[12] = { 'n', 'l', 'o', 'p' };
    unsigned v[2] = { start, q.samples };
    for (int k = 0; k < 2; k++)
        for (int b = 0; b < 4; b++)
            t[4 + k * 4 + b] = (unsigned char)(v[k] >> (24 - 8 * b));
    f.write((const char*)t, 12);
    return (bool)f;
}

static bool ImportSongs(const std::vector<std::string>& paths)
{
    int ok = 0;
    std::string failed, last;
    std::error_code ec;
    fs::create_directories(MusicDir(), ec);
    if (!sPlayingFile.empty())
        StopPreview(); // a song playing may be the one replaced
    for (const std::string& src : paths)
    {
        Wave w = LoadWave(src.c_str());
        if (w.data == nullptr || w.frameCount == 0)
        {
            failed += (failed.empty() ? "" : ", ") + fs::path(src).filename().string();
            continue;
        }
        int channels = sImportMono ? 1 : std::min<int>(2, (int)w.channels);
        WaveFormat(&w, sImportRate, 16, channels);
        std::string name = FileNameFrom(fs::path(src).stem().string());
        std::string dst = MusicDir() + "/" + name + ".qoa";
        bool written = ExportWave(w, dst.c_str());
        UnloadWave(w);
        if (!written)
        {
            failed += (failed.empty() ? "" : ", ") + name;
            continue;
        }
        bool inTable = std::any_of(sRows.begin(), sRows.end(), [&](const MusicRow& r) { return r.file == name; });
        if (!inTable)
            sRows.push_back({ name, TitleFromStem(fs::path(src).stem().string()) });
        last = name;
        ok++;
    }
    if (!failed.empty())
        Status_Set(STATUS_ERROR, "Could not import: " + failed + " (mp3, wav, ogg or qoa)");
    else if (ok > 0)
        Status_Set(STATUS_INFO, std::to_string(ok) + " song" + (ok > 1 ? "s" : "") + " imported as .qoa (" + last +
                                    "): streamed, about 26 KB a second in stereo.");
    return ok > 0;
}

static bool ImportDialog()
{
    const nfdpathset_t* set = nullptr;
    nfdfilteritem_t filter = { "Music", "mp3,wav,ogg,qoa" };
    if (NFD_OpenDialogMultiple(&set, &filter, 1, nullptr) != NFD_OKAY)
        return false;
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
    return ImportSongs(paths);
}

/* ---------------------------------------------------------------- the window */

void MusicEditor_Draw(void)
{
    if (!sOpen)
        return;
    ReadTable(false);

    ImGui::SetNextWindowSize(ImVec2(520, 420), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Music", &sOpen))
    {
        ImGui::End();
        return;
    }

    ImGui::TextDisabled("tables/music_table.h: the songs a scene header can pick (Scene Header > Music)");
    ImGui::TextDisabled("and the music player plays (debug builds: L+R+right, F7 on PC).");
    ImGui::Separator();

    bool changed = false;
    if (ImGui::Button("Import..."))
        changed |= ImportDialog();
    ImGui::SetItemTooltip("mp3, wav, ogg: each becomes assets/audio/music/<name>.qoa (about 5 times smaller than a\n"
                          "wav) and a line in the table. The game streams it: a song of any length takes ~120 KB.\n"
                          "Again with the same name: the song is replaced.");
    ImGui::SameLine();
    ImGui::Checkbox("Mono", &sImportMono);
    ImGui::SetItemTooltip("Half the size; music is usually best in stereo");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(100);
    const char* rates[] = { "32000 Hz", "22050 Hz" };
    int rateSel = sImportRate == 22050 ? 1 : 0;
    if (ImGui::Combo("##rate", &rateSel, rates, 2))
        sImportRate = rateSel == 1 ? 22050 : 32000;
    ImGui::SetItemTooltip("32000 Hz: what the game mixes at (full quality). 22050: smaller, a little duller.");

    int moveFrom = -1, moveTo = -1, removeAt = -1;
    if (ImGui::BeginTable("music", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 44);
        ImGui::TableSetupColumn("Title");
        ImGui::TableSetupColumn("File");
        ImGui::TableSetupColumn("Loop from", ImGuiTableColumnFlags_WidthFixed, 70);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 80);
        ImGui::TableHeadersRow();
        for (int i = 0; i < (int)sRows.size(); i++)
        {
            MusicRow& r = sRows[i];
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            PlayButton(r.file);
            ImGui::TableNextColumn();
            char title[64];
            snprintf(title, sizeof(title), "%s", r.title.c_str());
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::InputText("##title", title, sizeof(title)))
                r.title = title;
            if (ImGui::IsItemDeactivatedAfterEdit())
                changed = true;
            ImGui::TableNextColumn();
            SongKind kind = KindOf(r.file);
            if (kind == SONG_NONE)
                ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "%s (no file)", r.file.c_str());
            else if (kind == SONG_QOA)
            {
                const QoaInfo& q = QoaOf(r.file);
                unsigned secs = q.rate ? q.samples / q.rate : 0;
                ImGui::TextUnformatted(r.file.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("qoa %u:%02u %s %.1f MB", secs / 60, secs % 60, q.channels == 2 ? "st" : "mono",
                                    (double)q.bytes / (1024.0 * 1024.0));
            }
            else
            {
                ImGui::TextUnformatted(r.file.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled(kind == SONG_SEQ ? "seq" : "wav (read whole)");
            }
            ImGui::TableNextColumn();
            if (kind == SONG_QOA)
            {
                const QoaInfo& q = QoaOf(r.file);
                float from = q.rate && q.loopEnd ? (float)q.loopStart / (float)q.rate : 0.0f;
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::InputFloat("##loop", &from, 0, 0, "%.2f s");
                if (ImGui::IsItemDeactivatedAfterEdit())
                {
                    if (IsPlaying(r.file))
                        StopPreview();
                    unsigned start = from > 0 ? (unsigned)(from * (float)q.rate) : 0;
                    if (!WriteLoop(r.file, start))
                        Status_Set(STATUS_ERROR, "Could not write the loop into " + r.file + ".qoa");
                    else
                        Status_Set(STATUS_INFO, start ? "Loop saved: at the end it goes back to " + std::to_string(from) + " s"
                                                      : std::string("Loop: the whole song"));
                }
                ImGui::SetItemTooltip("At the end the song goes back to here (seconds). 0: the whole song.");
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
            ImGui::SetItemTooltip("Take it out of the table (the file stays)");
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (sRows.empty())
        ImGui::TextDisabled("No songs yet: add one below.");

    if (moveFrom >= 0)
    {
        std::swap(sRows[moveFrom], sRows[moveTo]);
        changed = true;
    }
    if (removeAt >= 0)
    {
        sRows.erase(sRows.begin() + removeAt);
        changed = true;
    }

    // add a sequence from assets/audio/seq
    ImGui::Separator();
    static std::string sAddFile;
    std::vector<std::string> files = SeqFilesNotInTable();
    if (std::find(files.begin(), files.end(), sAddFile) == files.end())
        sAddFile = files.empty() ? std::string() : files[0];
    ImGui::SetNextItemWidth(200);
    if (ImGui::BeginCombo("##add", sAddFile.empty() ? "(all are in the table)" : sAddFile.c_str()))
    {
        for (const std::string& f : files)
        {
            bool ok = IsCName(f);
            ImGui::BeginDisabled(!ok);
            if (ImGui::Selectable(f.c_str(), f == sAddFile))
                sAddFile = f;
            ImGui::EndDisabled();
            if (!ok)
                ImGui::SetItemTooltip("Only letters, digits and _ in the name (it is a C name in the table)");
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (!sAddFile.empty())
        PlayButton(sAddFile);
    ImGui::SameLine();
    ImGui::BeginDisabled(sAddFile.empty() || !IsCName(sAddFile));
    if (ImGui::Button("Add to table"))
    {
        sRows.push_back({ sAddFile, TitleFromFile(sAddFile) });
        changed = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(files.empty());
    if (ImGui::Button("Add all"))
    {
        for (const std::string& f : files)
            if (IsCName(f))
                sRows.push_back({ f, TitleFromFile(f) });
        changed = true;
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Every song file not in the table yet (titles from the file names)");
    ImGui::TextDisabled("Songs: assets/audio/music/*.qoa (Import...), *.wav, or assets/audio/seq/*.nseq (Tools > Sound Editor).");

    if (changed)
    {
        WriteTable();
        Status_Set(STATUS_INFO, "Music table saved: the game gets it after the rebuild.");
    }
    ImGui::End();
}

/* ---------------------------------------------------------------- Scene Header > Music */

void MusicEditor_HeaderUI(EditorSceneHeader* hd)
{
    ReadTable(false);
    ImGui::SeparatorText("Music");

    std::string preview;
    if (hd->musicMode == MUSIC_SILENT)
        preview = "Silence";
    else if (hd->musicMode == MUSIC_SET)
    {
        preview = hd->music;
        for (const MusicRow& r : sRows)
            if (r.file == hd->music)
                preview = r.title + "  (" + r.file + ")";
        if (preview == hd->music)
            preview += "  (not in the music table)";
    }
    else
        preview = "Keep what plays";

    ImGui::SetNextItemWidth(-120);
    if (ImGui::BeginCombo("##music", preview.c_str()))
    {
        if (ImGui::Selectable("Keep what plays", hd->musicMode == MUSIC_KEEP))
            hd->musicMode = MUSIC_KEEP;
        ImGui::SetItemTooltip("The music from the scene before goes on (none: silence).");
        if (ImGui::Selectable("Silence", hd->musicMode == MUSIC_SILENT))
            hd->musicMode = MUSIC_SILENT;
        ImGui::Separator();
        for (const MusicRow& r : sRows)
        {
            bool sel = hd->musicMode == MUSIC_SET && r.file == hd->music;
            std::string label = r.title + "  (" + r.file + ")";
            if (ImGui::Selectable(label.c_str(), sel))
            {
                hd->musicMode = MUSIC_SET;
                snprintf(hd->music, sizeof(hd->music), "%s", r.file.c_str());
            }
        }
        if (sRows.empty())
            ImGui::TextDisabled("The music table is empty: Tools > Music");
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (hd->musicMode == MUSIC_SET && hd->music[0])
        PlayButton(hd->music);
    ImGui::SameLine();
    if (ImGui::SmallButton("Table..."))
        sOpen = true;
    ImGui::TextDisabled("The same song from the scene before goes on without restarting.");
}
