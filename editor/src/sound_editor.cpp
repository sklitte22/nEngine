/*
 * Sound Editor (Tools > Sound Editor): samples, instruments and songs of notes
 * for the engine's sequence player (src/audio/sequence.c, sequence.h). The
 * data, the importers and the compiler are in seq_song.cpp; this is the window.
 *
 * Everything is played by the engine's own audio, from memory:
 *   player 0  the song (rebuilt and restarted where it was when it changes)
 *   player 3  the instruments alone: the keyboard plays them (Seq_NoteOn)
 * Nothing is written to disk until Save.
 *
 * The SoundEditor_ functions are weak: a game's audio pack can bring its own
 * Sound Editor (.cpp files in an "editor" folder of its audio_ folder).
 */
#include "imgui.h"
#include "raylib.h"

#include "editor_sound.hpp"

#include "editor_seq_song.hpp"

extern "C"
{
#include "audio.h"
#include "sequence.h"
const char* Engine_GetAssetPath(const char* relative_path);
}

#include <nfd.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace SeqSong;

#define WEAK __attribute__((weak))

static const int kSongPlayer = SEQ_PLAYER_MUSIC;
static const int kKeysPlayer = SEQ_PLAYER_EXTRA;
static const int kBarTicks = 4 * kTicksPerBeat; // 4/4

/* ---- state ---------------------------------------------------------------- */

static bool sOpen = false;
static bool sAudioReady = false;
static bool sWantsKeys = false;

static Song sSong;
static bool sSongReady = false;
static std::string sSavedText;           // what was saved / opened: anything else is unsaved
static std::string sLastText;            // the song as of the last frame
static std::vector<std::string> sUndo, sRedo;
static std::vector<std::string> sSongNames;
static char sNameBuf[64];

struct SampleEntry
{
    std::string rel;
};
static std::vector<SampleEntry> sSamples;
static bool sSamplesScanned = false;
static std::map<std::string, WavInfo> sInfoCache;
static char sSampleFilter[64];

static int sSelSample = -1;
static int sSelInst = -1;
static int sSelTrack = -1;
static int sSelCmd = -1;
static bool sKeysPlaySample = false; // the keyboard plays the selected sample, not the instrument
static bool sAutoInstrument = true;  // importing a wav makes an instrument of it

static std::string sStatus;
static bool sStatusError = false;
static double sStatusTime = 0;

// playing the song
static bool sPlaying = false;
static int sPlayFrom = 0;
static int sPlayEnd = 0;
static bool sPlayLoop = false;
static std::string sPlayedText;
static int sPlayPos = -1; // tick, for the play head

// what the keyboard player has in memory
static std::vector<uint8_t> sLoadedKeys;
static std::string sAudition;

// keyboard
static int sOctave = 4;
static int sKeyChan[2][13]; // the notes the computer keys hold (Seq_NoteOn handles, -1 none)
static bool sPianoDown[128];
static int sPianoMouseNote = -1, sPianoMouseChan = -1;
struct TimedOff
{
    int handle;
    double at;
};
static std::vector<TimedOff> sTimedOff;
static bool sStepInput = false;
static int sStepLength = kTicksPerBeat;
static int sStepVelocity = 100;

// waveform of the selected sample
static std::string sWaveRel;
static std::vector<int16_t> sWave;
static int sLoopEdit[2] = {0, 0};
static bool sLoopOn = false;

static float sBeatPx = 24.0f; // time line zoom
static std::string sDroppedSf2;  // an .sf2 dropped on the window: its list opens

/* ---- small things ----------------------------------------------------------- */

static void Status(bool error, const char* fmt, ...)
{
    char buf[512];
    va_list a;
    va_start(a, fmt);
    vsnprintf(buf, sizeof buf, fmt, a);
    va_end(a);
    sStatus = buf;
    sStatusError = error;
    sStatusTime = GetTime();
}

static std::string Root()
{
    std::string r = Engine_GetAssetPath("");
    while (!r.empty() && r.back() == '/')
        r.pop_back();
    return r;
}

static std::string SafeName(const std::string& in)
{
    std::string o;
    for (char c : in)
    {
        if (isalnum((unsigned char)c) || c == '_' || c == '-')
            o += (char)tolower((unsigned char)c);
        else if (c == ' ')
            o += '_';
    }
    return o.substr(0, 40);
}

static const WavInfo& Info(const std::string& rel)
{
    auto it = sInfoCache.find(rel);
    if (it == sInfoCache.end())
        it = sInfoCache.emplace(rel, ReadWavInfo(SamplePath(rel))).first;
    return it->second;
}

static std::string LengthName(int ticks)
{
    static const struct
    {
        const char* name;
        int ticks;
    } k[] = {{"1/1", 192}, {"1/2.", 144}, {"1/2", 96}, {"1/4.", 72}, {"1/4", 48}, {"1/4t", 32}, {"1/8.", 36},
             {"1/8", 24},  {"1/8t", 16},  {"1/16", 12}, {"1/16t", 8}, {"1/32", 6}};
    for (auto& e : k)
        if (e.ticks == ticks)
            return e.name;
    if (ticks % kBarTicks == 0)
        return std::to_string(ticks / kBarTicks) + " bars";
    return std::to_string(ticks) + "t";
}

static std::string TimeName(int tick)
{
    char buf[32];
    snprintf(buf, sizeof buf, "%d.%d.%02d", tick / kBarTicks + 1, (tick % kBarTicks) / kTicksPerBeat + 1,
             tick % kTicksPerBeat);
    return buf;
}

/* a length: musical values, and the ticks to fine tune (48 = a beat) */
static bool LengthEdit(const char* id, int* ticks)
{
    static const int kVals[] = {192, 144, 96, 72, 48, 32, 36, 24, 16, 12, 8, 6};
    bool changed = false;
    ImGui::PushID(id);
    ImGui::SetNextItemWidth(62);
    if (ImGui::BeginCombo("##len", LengthName(*ticks).c_str(), ImGuiComboFlags_HeightLarge))
    {
        for (int v : kVals)
            if (ImGui::Selectable(LengthName(v).c_str(), v == *ticks))
                *ticks = v, changed = true;
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("length: 1/4 = a beat, . = dotted, t = triplet");
    ImGui::SameLine(0, 2);
    ImGui::SetNextItemWidth(44);
    if (ImGui::DragInt("##ticks", ticks, 0.3f, 1, 0x7FFF, "%dt"))
        changed = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("ticks: 48 a beat");
    *ticks = std::max(1, std::min(*ticks, 0x7FFF));
    ImGui::PopID();
    return changed;
}

static bool PitchEdit(const char* id, int* pitch, float width = 46)
{
    std::string name = NoteName(*pitch);
    ImGui::SetNextItemWidth(width);
    bool c = ImGui::DragInt(id, pitch, 0.15f, 0, kMaxPitch, name.c_str());
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("drag up / down to change (%s)", name.c_str());
    *pitch = std::max(0, std::min(*pitch, kMaxPitch));
    return c;
}

/* ---- songs and samples on disk ------------------------------------------------ */

static void ScanSamples()
{
    sSamples.clear();
    std::string dir = Root() + "/audio/samples";
    std::error_code ec;
    std::vector<std::string> top, sub;
    for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
    {
        if (!it->is_regular_file())
            continue;
        std::string ext = it->path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext != ".wav")
            continue;
        std::string rel = fs::relative(it->path(), dir, ec).generic_string();
        (rel.find('/') == std::string::npos ? top : sub).push_back(rel);
    }
    std::sort(top.begin(), top.end());
    std::sort(sub.begin(), sub.end());
    for (auto& r : top)
        sSamples.push_back({r});
    for (auto& r : sub)
        sSamples.push_back({r});
    sSamplesScanned = true;
}

static void ScanSongs()
{
    sSongNames.clear();
    std::error_code ec;
    for (auto& e : fs::directory_iterator(Root() + "/audio/songs", ec))
        if (e.path().extension() == ".nsong")
            sSongNames.push_back(e.path().stem().string());
    std::sort(sSongNames.begin(), sSongNames.end());
}

static void ResetHistory()
{
    sLastText = SongToText(sSong);
    sUndo.clear();
    sRedo.clear();
}

static void StopSong();

static void NewSong()
{
    StopSong();
    sSong = Song();
    int n = 1;
    while (std::find(sSongNames.begin(), sSongNames.end(), "song" + std::to_string(n)) != sSongNames.end())
        n++;
    sSong.name = "song" + std::to_string(n);
    Track t;
    t.name = "track 1";
    sSong.tracks.push_back(t);
    sSelTrack = 0;
    sSelCmd = -1;
    sSelInst = -1;
    snprintf(sNameBuf, sizeof sNameBuf, "%s", sSong.name.c_str());
    sSavedText.clear();
    ResetHistory();
    sSongReady = true;
}

static void OpenSong(const std::string& name)
{
    std::string err;
    Song s;
    if (!LoadSong(s, Root() + "/audio/songs/" + name + ".nsong", &err))
    {
        Status(true, "%s", err.c_str());
        return;
    }
    StopSong();
    s.name = name; // the file name rules
    sSong = s;
    snprintf(sNameBuf, sizeof sNameBuf, "%s", sSong.name.c_str());
    sSelTrack = sSong.tracks.empty() ? -1 : 0;
    sSelCmd = -1;
    sSelInst = sSong.instruments.empty() ? -1 : 0;
    sSavedText = SongToText(sSong);
    ResetHistory();
    sSongReady = true;
    Status(false, "opened %s", name.c_str());
}

static bool WriteBytes(const std::string& path, const std::vector<uint8_t>& b)
{
    FILE* f = fopen(path.c_str(), "wb");
    if (!f)
        return false;
    bool ok = fwrite(b.data(), 1, b.size(), f) == b.size();
    return (fclose(f) == 0) && ok;
}

static void SaveCurrent()
{
    std::string name = SafeName(sNameBuf);
    if (name.empty())
    {
        Status(true, "give the song a name (letters, numbers, _)");
        return;
    }
    std::error_code ec;
    sSong.name = name;
    snprintf(sNameBuf, sizeof sNameBuf, "%s", name.c_str());
    fs::create_directories(Root() + "/audio/songs", ec);
    std::string err;
    if (!SaveSong(sSong, Root() + "/audio/songs/" + name + ".nsong", &err))
    {
        Status(true, "%s", err.c_str());
        return;
    }
    sSavedText = SongToText(sSong);
    sLastText = sSavedText;
    ScanSongs();

    // what the game plays
    std::vector<uint8_t> seq;
    if (!BuildSeq(sSong, 0, "", seq, &err))
    {
        Status(true, "saved the song, but the game can't play it yet: %s", err.c_str());
        return;
    }
    fs::create_directories(Root() + "/audio/seq", ec);
    if (!WriteBytes(Root() + "/audio/seq/" + name + ".nseq", seq))
    {
        Status(true, "cannot write assets/audio/seq/%s.nseq", name.c_str());
        return;
    }
    Status(false, "saved. In the game: Music_Play(\"%s\", 0) (add it in Tools > Music) or Audio_PlaySequence(0, \"%s\")",
           name.c_str(), name.c_str());
}

/* ---- audio ------------------------------------------------------------------ */

static void EnsureAudio()
{
    if (sAudioReady)
        return;
    SetAssetRoot(Root());
    Audio_Init();
    sAudioReady = true;
    for (auto& row : sKeyChan)
        for (int& c : row)
            c = -1;
}

/* Puts the instruments (and the sample to try) on the keyboard's player;
 * again only when they changed. */
static bool LoadInstruments(bool force)
{
    EnsureAudio();
    std::string audition = (sSelSample >= 0 && sSelSample < (int)sSamples.size()) ? sSamples[sSelSample].rel : "";
    if (sSong.instruments.empty() && audition.empty())
        return false;
    std::vector<uint8_t> keys;
    std::string err;
    if (!BuildInstruments(sSong, audition, keys, &err))
    {
        Status(true, "%s", err.c_str());
        return false;
    }
    if (!force && keys == sLoadedKeys && Seq_Name(kKeysPlayer)[0])
        return true;
    if (!Seq_PlayData(kKeysPlayer, keys.data(), (u32)keys.size(), "keys", false))
    {
        Status(true, "the instruments could not load (see the log)");
        return false;
    }
    sLoadedKeys = keys;
    sAudition = audition;
    for (auto& row : sKeyChan)
        for (int& c : row)
            c = -1;
    return true;
}

static void ApplyMixer()
{
    bool anySolo = false;
    for (auto& t : sSong.tracks)
        anySolo |= t.solo;
    for (int i = 0; i < SEQ_TRACKS; i++)
    {
        float v = 1.0f;
        if (i < (int)sSong.tracks.size())
        {
            const Track& t = sSong.tracks[i];
            if (t.mute || (anySolo && !t.solo))
                v = 0.0f;
        }
        if (Audio_GetChannelVolume(kSongPlayer, (u8)i) != v)
            Audio_SetChannelVolume(kSongPlayer, (u8)i, v);
    }
}

static void PlaySong(int from)
{
    EnsureAudio();
    std::vector<uint8_t> seq;
    std::string err;
    from = std::max(0, from);
    // from the middle of a looping song: play to the end once, then the whole
    // song loops (Update starts it again from 0)
    Song s = sSong;
    if (from > 0)
        s.loop = false;
    if (!BuildSeq(s, from, "", seq, &err))
    {
        Status(true, "%s", err.c_str());
        sPlaying = false;
        return;
    }
    if (!Seq_PlayData(kSongPlayer, seq.data(), (u32)seq.size(), sSong.name.c_str(), true))
    {
        Status(true, "the song could not start (see the log)");
        return;
    }
    ApplyMixer();
    sPlaying = true;
    sPlayFrom = from;
    sPlayEnd = SongLength(sSong);
    sPlayLoop = s.loop;
    sPlayedText = sLastText;
    sPlayPos = from;
}

static void StopSong()
{
    if (sAudioReady)
        Audio_StopSequence(kSongPlayer);
    sPlaying = false;
    sPlayPos = -1;
}

/* ---- keyboard --------------------------------------------------------------- */

static int KeysInstrument()
{
    if (sKeysPlaySample && !sAudition.empty())
        return (int)sSong.instruments.size(); // the audition instrument
    if (sSelInst >= 0 && sSelInst < (int)sSong.instruments.size())
        return sSelInst;
    if (!sSong.instruments.empty())
        return 0;
    return sAudition.empty() ? -1 : (int)sSong.instruments.size();
}

static int NoteOn(int pitch, int velocity, int inst = -2)
{
    if (inst == -2)
        inst = KeysInstrument();
    if (inst < 0 || pitch < 0 || pitch > kMaxPitch)
        return -1;
    if (!LoadInstruments(false))
        return -1;
    int h = Seq_NoteOn(kKeysPlayer, inst, pitch, std::max(1, std::min(velocity, 127)));
    if (pitch >= 0 && pitch < 128)
        sPianoDown[pitch] = true;
    return h;
}

static void NoteOff(int handle, int pitch)
{
    if (pitch >= 0 && pitch < 128)
        sPianoDown[pitch] = false;
    if (handle >= 0 && sAudioReady)
        Seq_NoteOff(handle); // (a sample played whole goes on to its end)
}

/* plays a note for a moment (clicking a note in the list) */
static void Blip(const int* pitches, int n, int inst, int velocity)
{
    for (int i = 0; i < n; i++)
    {
        if (pitches[i] < 0)
            continue;
        int h = NoteOn(pitches[i], velocity, inst);
        if (h >= 0)
        {
            sPianoDown[pitches[i]] = false;
            sTimedOff.push_back({h, GetTime() + 0.35});
        }
    }
}

/* ---- editing helpers ------------------------------------------------------------- */

static Track* CurTrack()
{
    return (sSelTrack >= 0 && sSelTrack < (int)sSong.tracks.size()) ? &sSong.tracks[sSelTrack] : nullptr;
}

/* the instrument a track has at command i */
static int InstrumentAt(const Track& t, int i)
{
    int inst = t.instrument;
    for (int k = 0; k < i && k < (int)t.cmds.size(); k++)
        if (t.cmds[k].type == CMD_INSTRUMENT)
            inst = t.cmds[k].value;
    return inst;
}

static void InsertCmd(const Cmd& c)
{
    Track* t = CurTrack();
    if (!t)
        return;
    int at = (sSelCmd >= 0 && sSelCmd < (int)t->cmds.size()) ? sSelCmd + 1 : (int)t->cmds.size();
    t->cmds.insert(t->cmds.begin() + at, c);
    sSelCmd = at;
}

static Cmd NewCmd(int type)
{
    Cmd c;
    c.type = type;
    Track* t = CurTrack();
    // take after the nearest command of the same kind
    if (t)
    {
        int from = (sSelCmd >= 0 && sSelCmd < (int)t->cmds.size()) ? sSelCmd : (int)t->cmds.size() - 1;
        for (int i = from; i >= 0; i--)
        {
            const Cmd& o = t->cmds[i];
            if (o.type == type || (type == CMD_REST && o.type == CMD_NOTE))
            {
                c.length = o.length;
                if (type == o.type)
                    c = o;
                break;
            }
        }
    }
    switch (type)
    {
        case CMD_INSTRUMENT: c.value = std::max(0, sSelInst); break;
        case CMD_VOLUME: if (c.type != type || c.value == 0) c.value = 100; break;
        case CMD_PAN: if (c.value == 0 && c.type == type) break; c.value = 64; break;
        case CMD_TEMPO: if (c.value <= 0) c.value = sSong.tempo; break;
        case CMD_LOOP_START: c.value = std::max(2, c.value); break;
        case CMD_VIBRATO: if (c.value == 0) c.value = 40, c.value2 = 80; break;
        default: break;
    }
    if (type == CMD_NOTE && c.pitch[0] < 0)
        c.pitch[0] = kC4;
    return c;
}

static void AddInstrumentFromSample(const std::string& rel)
{
    Instrument in;
    in.sample = rel;
    in.name = fs::path(rel).stem().string();
    const WavInfo& wi = Info(rel);
    if (wi.baseNote >= 0)
        in.baseNote = wi.baseNote;
    in.fullSample = wi.loopStart < 0; // a one-shot sound plays out; a looped one stops when let go
    sSong.instruments.push_back(in);
    sSelInst = (int)sSong.instruments.size() - 1;
    sKeysPlaySample = false;
    // a song with one empty track takes it on
    if (sSong.tracks.size() == 1 && sSong.tracks[0].cmds.empty())
        sSong.tracks[0].instrument = sSelInst;
}

static void ImportFiles(const std::vector<std::string>& paths)
{
    std::error_code ec;
    std::string dir = Root() + "/audio/samples";
    fs::create_directories(dir, ec);
    int ok = 0;
    std::string lastRel, err;
    for (const std::string& src : paths)
    {
        std::string ext = fs::path(src).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext != ".wav")
        {
            Status(true, "%s: only .wav files", fs::path(src).filename().string().c_str());
            continue;
        }
        std::string stem = SafeName(fs::path(src).stem().string());
        if (stem.empty())
            stem = "sample";
        std::string rel = stem + ".wav";
        for (int n = 2; fs::exists(dir + "/" + rel, ec); n++)
            rel = stem + "_" + std::to_string(n) + ".wav";
        if (!ImportWav(src, dir + "/" + rel, &err))
        {
            Status(true, "%s: %s", fs::path(src).filename().string().c_str(), err.c_str());
            continue;
        }
        ok++;
        lastRel = rel;
        sInfoCache.erase(rel);
        if (sAutoInstrument && sSongReady)
            AddInstrumentFromSample(rel);
    }
    ScanSamples();
    if (ok)
    {
        for (int i = 0; i < (int)sSamples.size(); i++)
            if (sSamples[i].rel == lastRel)
                sSelSample = i;
        Status(false, "imported %d wav%s%s: play it with the keys (Z X C ... / Q W E ...)", ok, ok > 1 ? "s" : "",
               sAutoInstrument ? " as instrument" : "");
    }
}

static void ImportDialog()
{
    const nfdpathset_t* set = nullptr;
    nfdfilteritem_t filter = {"Wave", "wav"};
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

/* A .mid into the selected track (its commands are replaced; Cmd+Z brings them back).
 * No track selected: a new one. */
static int sMidiOctave = 0; // added to imported MIDI notes, in octaves

static void ImportMidiFile(const std::string& path)
{
    if (!sSongReady)
        return;
    std::string file = fs::path(path).filename().string();
    if (sSelTrack < 0 || sSelTrack >= (int)sSong.tracks.size())
    {
        if (sSong.tracks.size() >= (size_t)kMaxTracks)
        {
            Status(true, "%s: select a track to import into (16 tracks at most)", file.c_str());
            return;
        }
        Track t;
        t.name = "track " + std::to_string(sSong.tracks.size() + 1);
        t.instrument = std::max(0, sSelInst);
        sSong.tracks.push_back(t);
        sSelTrack = (int)sSong.tracks.size() - 1;
    }
    Track tmp = sSong.tracks[sSelTrack];
    int tempo = 0;
    std::string report, err;
    if (!ImportMidi(path, tmp, &tempo, &report, &err, sMidiOctave * 12))
    {
        Status(true, "%s: %s", file.c_str(), err.c_str());
        return;
    }
    if (tmp.name.rfind("track", 0) == 0) // still the default name: the file's
        tmp.name = fs::path(path).stem().string();
    bool othersEmpty = true;
    for (int i = 0; i < (int)sSong.tracks.size(); i++)
        if (i != sSelTrack && !sSong.tracks[i].cmds.empty())
            othersEmpty = false;
    if (tempo > 0 && tempo != sSong.tempo)
    {
        if (othersEmpty)
        {
            sSong.tempo = std::max(1, std::min(255, tempo));
            report += ", song tempo set to " + std::to_string(sSong.tempo);
        }
        else
            report += ", the file's tempo is " + std::to_string(tempo) + " (the song's " + std::to_string(sSong.tempo) + ")";
    }
    sSong.tracks[sSelTrack] = tmp;
    sSelCmd = -1;
    Status(false, "%s -> %s: %s", file.c_str(), tmp.name.c_str(), report.c_str());
}

static bool IsMidiPath(const std::string& path)
{
    std::string ext = fs::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return ext == ".mid" || ext == ".midi";
}

static void ImportMidiDialog()
{
    nfdchar_t* out = nullptr;
    nfdfilteritem_t filter = {"MIDI", "mid,midi"};
    if (NFD_OpenDialog(&out, &filter, 1, nullptr) != NFD_OKAY)
        return;
    std::string path = out;
    NFD_FreePath(out);
    ImportMidiFile(path);
}

/* ---- panels ------------------------------------------------------------------ */

static void DrawWave(const std::vector<int16_t>& w, int loopStart, int loopEnd, float height)
{
    ImVec2 size(ImGui::GetContentRegionAvail().x, height);
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##wave", size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, ImVec2(p0.x + size.x, p0.y + size.y), IM_COL32(20, 22, 28, 255));
    if (w.empty() || size.x < 4)
        return;
    float mid = p0.y + size.y * 0.5f;
    int cols = (int)size.x;
    for (int x = 0; x < cols; x++)
    {
        size_t a = (size_t)x * w.size() / cols, b = (size_t)(x + 1) * w.size() / cols;
        int lo = 0, hi = 0;
        for (size_t i = a; i < b && i < w.size(); i++)
            lo = std::min<int>(lo, w[i]), hi = std::max<int>(hi, w[i]);
        dl->AddLine(ImVec2(p0.x + x, mid - hi / 32768.0f * size.y * 0.5f),
                    ImVec2(p0.x + x, mid - lo / 32768.0f * size.y * 0.5f + 1), IM_COL32(110, 190, 255, 255));
    }
    if (loopStart >= 0)
    {
        float xs = p0.x + (float)loopStart / w.size() * size.x, xe = p0.x + (float)loopEnd / w.size() * size.x;
        dl->AddRectFilled(ImVec2(xs, p0.y), ImVec2(xe, p0.y + size.y), IM_COL32(255, 200, 60, 40));
        dl->AddLine(ImVec2(xs, p0.y), ImVec2(xs, p0.y + size.y), IM_COL32(255, 200, 60, 255));
        dl->AddLine(ImVec2(xe, p0.y), ImVec2(xe, p0.y + size.y), IM_COL32(255, 200, 60, 255));
    }
}

static void Piano()
{
    // two octaves from C of sOctave; click to play
    const int first = kC4 + (sOctave - 4) * 12;
    const int whites = 15;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float ww = std::max(12.0f, std::min(28.0f, avail.x / whites)), wh = 64, bw = ww * 0.6f, bh = 38;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##piano", ImVec2(ww * whites, wh));
    bool held = ImGui::IsItemActive();
    ImVec2 m = ImGui::GetIO().MousePos;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    static const int whiteSemis[7] = {0, 2, 4, 5, 7, 9, 11};
    static const int blackAfter[5] = {0, 1, 3, 4, 5}; // black key right of white key n (in an octave)
    static const int blackSemis[5] = {1, 3, 6, 8, 10};
    int hover = -1;
    // black keys first for hit testing
    for (int o = 0; o < 3 && hover < 0; o++)
        for (int k = 0; k < 5; k++)
        {
            int wi = o * 7 + blackAfter[k];
            if (wi >= whites - 1)
                continue;
            float x = p0.x + (wi + 1) * ww - bw / 2;
            if (m.x >= x && m.x < x + bw && m.y >= p0.y && m.y < p0.y + bh)
                hover = first + o * 12 + blackSemis[k];
        }
    for (int wi = 0; wi < whites && hover < 0; wi++)
    {
        float x = p0.x + wi * ww;
        if (m.x >= x && m.x < x + ww && m.y >= p0.y && m.y < p0.y + wh)
            hover = first + (wi / 7) * 12 + whiteSemis[wi % 7];
    }
    for (int wi = 0; wi < whites; wi++)
    {
        int pitch = first + (wi / 7) * 12 + whiteSemis[wi % 7];
        float x = p0.x + wi * ww;
        bool down = pitch >= 0 && pitch < 128 && sPianoDown[pitch];
        dl->AddRectFilled(ImVec2(x, p0.y), ImVec2(x + ww - 1, p0.y + wh), down ? IM_COL32(120, 200, 255, 255) : IM_COL32(235, 235, 235, 255));
        if (wi % 7 == 0)
            dl->AddText(ImVec2(x + 2, p0.y + wh - 15), IM_COL32(60, 60, 60, 255), NoteName(pitch).c_str());
    }
    for (int o = 0; o < 3; o++)
        for (int k = 0; k < 5; k++)
        {
            int wi = o * 7 + blackAfter[k];
            if (wi >= whites - 1)
                continue;
            int pitch = first + o * 12 + blackSemis[k];
            float x = p0.x + (wi + 1) * ww - bw / 2;
            bool down = pitch >= 0 && pitch < 128 && sPianoDown[pitch];
            dl->AddRectFilled(ImVec2(x, p0.y), ImVec2(x + bw, p0.y + bh), down ? IM_COL32(60, 140, 220, 255) : IM_COL32(25, 25, 25, 255));
        }
    // mouse playing: slide across the keys
    int want = held ? hover : -1;
    if (want != sPianoMouseNote)
    {
        if (sPianoMouseNote >= 0)
            NoteOff(sPianoMouseChan, sPianoMouseNote);
        sPianoMouseChan = want >= 0 ? NoteOn(want, sStepVelocity) : -1;
        sPianoMouseNote = want;
        if (want >= 0 && sStepInput && CurTrack())
        {
            Cmd c = NewCmd(CMD_NOTE);
            c.pitch[0] = want;
            c.pitch[1] = c.pitch[2] = c.pitch[3] = -1;
            c.length = sStepLength;
            c.velocity = sStepVelocity;
            InsertCmd(c);
        }
    }
}

static void KeyboardBar()
{
    ImGui::TextDisabled("Keys:");
    ImGui::SameLine();
    int inst = KeysInstrument();
    if (inst < 0)
        ImGui::TextDisabled("import a wav to play");
    else if (inst >= (int)sSong.instruments.size())
        ImGui::Text("sample %s", sAudition.c_str());
    else
        ImGui::Text("%s", sSong.instruments[inst].name.c_str());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::SliderInt("##oct", &sOctave, 0, 8, "octave %d");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Z S X D C V ... = this octave, Q 2 W 3 E ... = the one above. [ ] change it");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::SliderInt("##vel", &sStepVelocity, 1, 127, "vel %d");
    Piano();
}

static void SamplesPanel()
{
    if (!sSamplesScanned)
        ScanSamples();
    if (ImGui::Button("Import wav..."))
        ImportDialog();
    ImGui::SameLine();
    ImGui::Checkbox("as instrument", &sAutoInstrument);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Importing makes an instrument of each wav at once.");
    ImGui::SameLine();
    if (ImGui::SmallButton("Rescan"))
        ScanSamples(), sInfoCache.clear();
    ImGui::TextDisabled("or drop .wav files on the window");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##filter", "filter", sSampleFilter, sizeof sSampleFilter);

    ImGui::BeginChild("##samples", ImVec2(0, 170), ImGuiChildFlags_Borders);
    std::vector<int> shown;
    for (int i = 0; i < (int)sSamples.size(); i++)
        if (!sSampleFilter[0] || sSamples[i].rel.find(sSampleFilter) != std::string::npos)
            shown.push_back(i);
    ImGuiListClipper clip;
    clip.Begin((int)shown.size());
    while (clip.Step())
        for (int r = clip.DisplayStart; r < clip.DisplayEnd; r++)
        {
            int i = shown[r];
            ImGui::PushID(i);
            if (ImGui::SmallButton(">"))
            {
                sSelSample = i;
                sKeysPlaySample = true;
                LoadInstruments(false);
                int p = Info(sSamples[i].rel).baseNote >= 0 ? Info(sSamples[i].rel).baseNote : kC4;
                Blip(&p, 1, (int)sSong.instruments.size(), 100);
            }
            ImGui::SameLine();
            if (ImGui::Selectable(sSamples[i].rel.c_str(), sSelSample == i))
            {
                sSelSample = i;
                sKeysPlaySample = true;
            }
            if (ImGui::BeginDragDropSource())
            {
                // onto an instrument's low / normal / high sample
                ImGui::SetDragDropPayload("SND_SAMPLE", sSamples[i].rel.c_str(), sSamples[i].rel.size() + 1);
                ImGui::Text("%s", sSamples[i].rel.c_str());
                ImGui::EndDragDropSource();
            }
            ImGui::PopID();
        }
    ImGui::EndChild();

    if (sSelSample < 0 || sSelSample >= (int)sSamples.size())
        return;
    const std::string& rel = sSamples[sSelSample].rel;
    const WavInfo& wi = Info(rel);
    if (!wi.ok)
    {
        ImGui::TextColored(ImVec4(1, 0.4f, 0.3f, 1), "%s", wi.error.c_str());
        return;
    }
    if (sWaveRel != rel)
    {
        sWave.clear();
        ReadWavMono(SamplePath(rel), sWave);
        sWaveRel = rel;
        sLoopOn = wi.loopStart >= 0;
        sLoopEdit[0] = sLoopOn ? wi.loopStart : 0;
        sLoopEdit[1] = sLoopOn ? wi.loopEnd : (int)wi.frames;
    }
    ImGui::Text("%s", rel.c_str());
    ImGui::TextDisabled("%d Hz, %.2f s, base note %s", wi.rate, wi.frames / (float)std::max(1, wi.rate),
                       wi.baseNote >= 0 ? NoteName(wi.baseNote).c_str() : "- (C4)");
    DrawWave(sWave, sLoopOn ? sLoopEdit[0] : -1, sLoopEdit[1], 60);
    ImGui::Checkbox("Loop", &sLoopOn);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("A looped sound keeps sounding while the note is held (strings, pads, engines...).\n"
                          "Written into the wav: every instrument with this sample loops.");
    if (sLoopOn)
    {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(160);
        ImGui::DragInt2("##loop", sLoopEdit, std::max(1.0f, wi.frames / 400.0f), 0, (int)wi.frames, "%d");
        sLoopEdit[0] = std::max(0, std::min(sLoopEdit[0], (int)wi.frames - 1));
        sLoopEdit[1] = std::max(sLoopEdit[0] + 1, std::min(sLoopEdit[1], (int)wi.frames));
        ImGui::SameLine();
        if (ImGui::SmallButton("all"))
            sLoopEdit[0] = 0, sLoopEdit[1] = (int)wi.frames;
    }
    bool loopChanged = sLoopOn != (wi.loopStart >= 0) ||
                       (sLoopOn && (sLoopEdit[0] != wi.loopStart || sLoopEdit[1] != wi.loopEnd));
    ImGui::BeginDisabled(!loopChanged);
    if (ImGui::Button("Apply loop"))
    {
        std::string err;
        StopSong();
        Audio_UnloadAll(); // the sample is read again
        sLoadedKeys.clear();
        if (SetWavLoop(SamplePath(rel), sLoopOn ? sLoopEdit[0] : -1, sLoopEdit[1], &err))
            Status(false, "loop saved in %s", rel.c_str());
        else
            Status(true, "%s", err.c_str());
        sInfoCache.erase(rel);
        sWaveRel.clear();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Make instrument"))
    {
        AddInstrumentFromSample(rel);
        Status(false, "instrument \"%s\" made: play it with the keys", sSong.instruments.back().name.c_str());
    }
}

/* One of an instrument's samples: pick or drop one. range: the low sample's
 * rangeLo (notes below it) or the high one's rangeHi (notes above it). */
static void SampleSlot(const char* label, std::string& sample, int& base, int* range, bool optional, int normalBase = kC4)
{
    // a new low / high sample: split half way between it and the normal one
    auto firstSplit = [&]() {
        if (range && sample.size() && (*range == 0 || *range >= kMaxPitch))
            *range = label[0] == 'l' ? (base + normalBase) / 2 + 1 : (base + normalBase) / 2;
    };
    ImGui::PushID(label);
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%-6s", label);
    ImGui::SameLine(60);
    float w = ImGui::GetContentRegionAvail().x - (range ? 170 : 100);
    ImGui::SetNextItemWidth(std::max(80.0f, w));
    const char* shown = sample.empty() ? "(none: drop a sample here)" : sample.c_str();
    if (ImGui::BeginCombo("##s", shown, ImGuiComboFlags_HeightLarge))
    {
        if (optional && ImGui::Selectable("(none)", sample.empty()))
            sample.clear();
        for (auto& s : sSamples)
            if (ImGui::Selectable(s.rel.c_str(), s.rel == sample))
            {
                bool was = sample.empty();
                sample = s.rel;
                const WavInfo& wi = Info(sample);
                if (optional && wi.ok && wi.baseNote >= 0)
                    base = wi.baseNote;
                if (was)
                    firstSplit();
            }
        ImGui::EndCombo();
    }
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("SND_SAMPLE"))
        {
            bool was = sample.empty();
            sample = (const char*)pl->Data;
            const WavInfo& wi = Info(sample);
            if (wi.ok && wi.baseNote >= 0)
                base = wi.baseNote;
            if (was)
                firstSplit();
        }
        ImGui::EndDragDropTarget();
    }
    if (sample.empty())
    {
        ImGui::PopID();
        return;
    }
    ImGui::SameLine();
    PitchEdit("##base", &base, 44);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("base note: the note this sample sounds at as it is recorded");
    if (range)
    {
        ImGui::SameLine();
        PitchEdit("##range", range, 44);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(label[0] == 'l' ? "the normal sample from this note up; below it, this one"
                                              : "the normal sample up to this note; above it, this one");
    }
    if (optional)
    {
        ImGui::SameLine();
        if (ImGui::SmallButton("x"))
            sample.clear();
    }
    ImGui::PopID();
}

/* which sample plays where on the keyboard */
static void KeySplitBar(const Instrument& in)
{
    ImVec2 size(ImGui::GetContentRegionAvail().x, 14);
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##split", size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float k = size.x / (kMaxPitch + 1);
    static const ImU32 kCols[4] = {IM_COL32(70, 140, 220, 255), IM_COL32(120, 90, 200, 255), IM_COL32(220, 150, 60, 255),
                                   IM_COL32(80, 180, 120, 255)};
    std::vector<Zone> zs = ZonesOf(in);
    for (size_t z = 0; z < zs.size(); z++)
    {
        int lo = std::max(0, zs[z].lo), hi = std::min(kMaxPitch, zs[z].hi);
        if (hi >= lo)
            dl->AddRectFilled(ImVec2(p0.x + lo * k, p0.y), ImVec2(p0.x + (hi + 1) * k, p0.y + size.y), kCols[z % 4]);
    }
    for (int n = 12; n <= kMaxPitch; n += 12) // C0, C1, ...
        dl->AddLine(ImVec2(p0.x + n * k, p0.y), ImVec2(p0.x + n * k, p0.y + size.y), IM_COL32(0, 0, 0, 120));
    if (ImGui::IsItemHovered())
    {
        int n = (int)((ImGui::GetIO().MousePos.x - p0.x) / k);
        n = std::max(0, std::min(n, kMaxPitch));
        ImGui::SetTooltip("%s: %s", NoteName(n).c_str(), SampleForNote(in, n).c_str());
    }
}

/* ---- soundfonts (.sf2) ---- */
static std::string sSf2Path;
static std::vector<Sf2Preset> sSf2Presets;
static char sSf2Filter[64];

static void OpenSf2(const std::string& path)
{
    std::string err;
    std::vector<Sf2Preset> list;
    if (!ReadSf2Presets(path, list, &err))
    {
        Status(true, "%s: %s", fs::path(path).filename().string().c_str(), err.c_str());
        return;
    }
    sSf2Path = path;
    sSf2Presets = list;
    sSf2Filter[0] = '\0';
    ImGui::OpenPopup("##sf2");
}

static void Sf2Dialog()
{
    nfdchar_t* out = nullptr;
    nfdfilteritem_t filter = {"SoundFont", "sf2"};
    if (NFD_OpenDialog(&out, &filter, 1, nullptr) != NFD_OKAY)
        return;
    std::string path = out;
    NFD_FreePath(out);
    OpenSf2(path);
}

static void Sf2Popup()
{
    if (!ImGui::BeginPopup("##sf2"))
        return;
    std::string font = fs::path(sSf2Path).stem().string();
    ImGui::Text("%s", fs::path(sSf2Path).filename().string().c_str());
    ImGui::TextDisabled("pick an instrument: its samples are copied to assets/audio/samples/%s/", SafeName(font).c_str());
    ImGui::SetNextItemWidth(260);
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##f", "filter", sSf2Filter, sizeof sSf2Filter);
    ImGui::BeginChild("##presets", ImVec2(360, 320), ImGuiChildFlags_Borders);
    std::string filter = sSf2Filter;
    std::transform(filter.begin(), filter.end(), filter.begin(), ::tolower);
    for (const Sf2Preset& pr : sSf2Presets)
    {
        std::string name = pr.name;
        std::transform(name.begin(), name.end(), name.begin(), ::tolower);
        if (!filter.empty() && name.find(filter) == std::string::npos)
            continue;
        char label[96];
        snprintf(label, sizeof label, "%s%3d  %s", pr.bank == 128 ? "drums " : "", pr.program, pr.name.c_str());
        ImGui::PushID(pr.index);
        if (ImGui::Selectable(label))
        {
            Instrument in;
            std::string err;
            if (ImportSf2Preset(sSf2Path, pr.index, SafeName(font), in, &err))
            {
                sSong.instruments.push_back(in);
                sSelInst = (int)sSong.instruments.size() - 1;
                sKeysPlaySample = false;
                if (sSong.tracks.size() == 1 && sSong.tracks[0].cmds.empty())
                    sSong.tracks[0].instrument = sSelInst;
                ScanSamples();
                sInfoCache.clear();
                Status(false, "instrument \"%s\" (%d samples) from %s: play it with the keys", in.name.c_str(),
                       (int)in.zones.size(), font.c_str());
                ImGui::CloseCurrentPopup();
            }
            else
                Status(true, "%s: %s", pr.name.c_str(), err.c_str());
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::EndPopup();
}

/* a soundfont instrument's zones: a sample each over a range of notes */
static void ZonesTable(Instrument& in)
{
    ImGui::TextDisabled("%d zones (from a soundfont)", (int)in.zones.size());
    ImGui::SameLine();
    if (ImGui::SmallButton("use one sample instead"))
    {
        in.sample = SampleForNote(in, kC4, &in.baseNote, &in.fine);
        in.zones.clear();
        return;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("the zone that plays C4 becomes the normal sample (with low / high to add)");
    if (!ImGui::BeginTable("##zones", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit,
                           ImVec2(0, std::min(150.0f, 24.0f + 22.0f * in.zones.size()))))
        return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("sample", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("from", ImGuiTableColumnFlags_WidthFixed, 46);
    ImGui::TableSetupColumn("to", ImGuiTableColumnFlags_WidthFixed, 46);
    ImGui::TableSetupColumn("base", ImGuiTableColumnFlags_WidthFixed, 46);
    ImGui::TableSetupColumn("cents", ImGuiTableColumnFlags_WidthFixed, 50);
    ImGui::TableHeadersRow();
    for (size_t z = 0; z < in.zones.size(); z++)
    {
        Zone& zo = in.zones[z];
        ImGui::PushID((int)z);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(fs::path(zo.sample).filename().string().c_str());
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", zo.sample.c_str());
        ImGui::TableNextColumn();
        PitchEdit("##lo", &zo.lo);
        ImGui::TableNextColumn();
        PitchEdit("##hi", &zo.hi);
        ImGui::TableNextColumn();
        PitchEdit("##base", &zo.base);
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::DragInt("##fine", &zo.fine, 0.5f, -1200, 1200);
        ImGui::PopID();
    }
    ImGui::EndTable();
}

static void InstrumentsPanel()
{
    if (!sDroppedSf2.empty())
    {
        OpenSf2(sDroppedSf2);
        sDroppedSf2.clear();
    }
    if (ImGui::Button("+ from sample") && sSelSample >= 0 && sSelSample < (int)sSamples.size())
        AddInstrumentFromSample(sSamples[sSelSample].rel);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("the sample selected under Samples");
    ImGui::SameLine();
    if (ImGui::Button("+ from .sf2..."))
        Sf2Dialog();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("an instrument from a SoundFont 2 file (.sf2): its samples, key zones, tuning\n"
                          "and envelope. You can also drop an .sf2 on the window.");
    Sf2Popup();
    ImGui::SameLine();
    ImGui::BeginDisabled(sSelInst < 0);
    if (ImGui::Button("Duplicate") && sSelInst >= 0)
    {
        sSong.instruments.insert(sSong.instruments.begin() + sSelInst + 1, sSong.instruments[sSelInst]);
        sSong.instruments[sSelInst + 1].name += " 2";
        sSelInst++;
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete") && sSelInst >= 0)
    {
        // tracks and commands after it move down one
        int gone = sSelInst;
        for (Track& t : sSong.tracks)
        {
            if (t.instrument > gone)
                t.instrument--;
            else if (t.instrument == gone)
                t.instrument = 0;
            for (Cmd& c : t.cmds)
                if (c.type == CMD_INSTRUMENT)
                    c.value = c.value > gone ? c.value - 1 : (c.value == gone ? 0 : c.value);
        }
        sSong.instruments.erase(sSong.instruments.begin() + gone);
        sSelInst = std::min(gone, (int)sSong.instruments.size() - 1);
    }
    ImGui::EndDisabled();

    ImGui::BeginChild("##insts", ImVec2(0, 110), ImGuiChildFlags_Borders);
    for (int i = 0; i < (int)sSong.instruments.size(); i++)
    {
        ImGui::PushID(i);
        char label[96];
        snprintf(label, sizeof label, "%2d  %s", i, sSong.instruments[i].name.c_str());
        if (ImGui::Selectable(label, sSelInst == i))
        {
            sSelInst = i;
            sKeysPlaySample = false;
        }
        ImGui::PopID();
    }
    ImGui::EndChild();

    if (sSelInst < 0 || sSelInst >= (int)sSong.instruments.size())
    {
        ImGui::TextDisabled("Import a wav, or pick a sample and press \"+ from sample\",\nor take one from a soundfont (+ from .sf2...).");
        return;
    }
    Instrument& in = sSong.instruments[sSelInst];
    char name[64];
    snprintf(name, sizeof name, "%s", in.name.c_str());
    ImGui::SetNextItemWidth(-90);
    if (ImGui::InputText("name", name, sizeof name))
        in.name = name;
    if (!in.zones.empty())
        ZonesTable(in);
    else
    {
        SampleSlot("normal", in.sample, in.baseNote, nullptr, false);
        SampleSlot("low", in.sampleLo, in.baseLo, &in.rangeLo, true, in.baseNote);
        SampleSlot("high", in.sampleHi, in.baseHi, &in.rangeHi, true, in.baseNote);
        if (!in.sampleLo.empty() && !in.sampleHi.empty() && in.rangeLo > in.rangeHi + 1)
            ImGui::TextColored(ImVec4(1, 0.7f, 0.2f, 1), "the low sample's range goes over the high one's");
    }
    KeySplitBar(in);
    ImGui::Checkbox("Play the whole sample", &in.fullSample);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("On: the sound always plays to its end (drums, effects, voices).\n"
                          "Off: it stops (with the release) when the note ends.");
    ImGui::BeginDisabled(in.fullSample);
    ImGui::SetNextItemWidth(-90);
    ImGui::SliderInt("release", &in.releaseMs, 5, 3000, "%d ms", ImGuiSliderFlags_Logarithmic);
    ImGui::EndDisabled();
    ImGui::SetNextItemWidth(-90);
    ImGui::SliderInt("attack", &in.attackMs, 0, 3000, "%d ms", ImGuiSliderFlags_Logarithmic);
    ImGui::SetNextItemWidth(-90);
    ImGui::SliderInt("decay", &in.decayMs, 0, 5000, "%d ms", ImGuiSliderFlags_Logarithmic);
    ImGui::SetNextItemWidth(-90);
    ImGui::SliderInt("sustain", &in.sustain, 0, 100, "%d %%");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("the level it falls to (in the decay time) while the note is held");
    const WavInfo& wi = Info(SampleForNote(in, kC4));
    if (!wi.ok)
        ImGui::TextColored(ImVec4(1, 0.4f, 0.3f, 1), "%s", wi.error.c_str());
}

/* the commands' first tick (loops unrolled: their first time through) */
static std::vector<int> CmdTicks(const Track& t, const std::vector<Event>& ev)
{
    std::vector<int> ticks(t.cmds.size(), -1);
    for (const Event& e : ev)
        if (ticks[e.cmd] < 0)
            ticks[e.cmd] = e.tick;
    int next = ev.empty() ? 0 : ev.back().tick + ev.back().length;
    for (int i = (int)t.cmds.size() - 1; i >= 0; i--)
    {
        if (ticks[i] < 0)
            ticks[i] = next;
        next = ticks[i];
    }
    return ticks;
}

static int PlayingCmd(const std::vector<Event>& ev)
{
    if (sPlayPos < 0)
        return -1;
    // the last timed event that started at or before the play head
    int found = -1;
    for (const Event& e : ev)
    {
        if (e.tick > sPlayPos)
            break;
        if (e.length > 0 && sPlayPos < e.tick + e.length)
            found = e.cmd;
    }
    return found;
}

static void TracksPanel()
{
    if (ImGui::BeginTable("##tracks", 7, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
    {
        ImGui::TableSetupColumn("track", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("instrument", ImGuiTableColumnFlags_WidthFixed, 130);
        ImGui::TableSetupColumn("vol", ImGuiTableColumnFlags_WidthFixed, 44);
        ImGui::TableSetupColumn("pan", ImGuiTableColumnFlags_WidthFixed, 44);
        ImGui::TableSetupColumn("M");
        ImGui::TableSetupColumn("S");
        ImGui::TableSetupColumn("");
        ImGui::TableHeadersRow();
        int remove = -1;
        for (int i = 0; i < (int)sSong.tracks.size(); i++)
        {
            Track& t = sSong.tracks[i];
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (sPlaying && Audio_IsChannelEnabled(kSongPlayer, (u8)i))
                ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, IM_COL32(40, 90, 40, 120));
            char name[48];
            snprintf(name, sizeof name, "%s", t.name.c_str());
            if (ImGui::Selectable("##sel", sSelTrack == i, ImGuiSelectableFlags_AllowOverlap, ImVec2(14, 0)))
            {
                if (sSelTrack != i)
                    sSelCmd = -1;
                sSelTrack = i;
                sSelInst = t.instrument;
                sKeysPlaySample = false;
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::InputText("##name", name, sizeof name))
                t.name = name;
            if (ImGui::IsItemActivated())
                sSelTrack = i;
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            const char* iname = (t.instrument >= 0 && t.instrument < (int)sSong.instruments.size()) ? sSong.instruments[t.instrument].name.c_str() : "(none)";
            if (ImGui::BeginCombo("##inst", iname))
            {
                for (int k = 0; k < (int)sSong.instruments.size(); k++)
                    if (ImGui::Selectable(sSong.instruments[k].name.c_str(), k == t.instrument))
                        t.instrument = k;
                ImGui::EndCombo();
            }
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::DragInt("##vol", &t.volume, 0.5f, 0, 127);
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::DragInt("##pan", &t.pan, 0.5f, 0, 127, t.pan == 64 ? "C" : (t.pan < 64 ? "L%d" : "R%d"));
            ImGui::TableNextColumn();
            ImGui::Checkbox("##m", &t.mute);
            ImGui::TableNextColumn();
            ImGui::Checkbox("##s", &t.solo);
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("x"))
                remove = i;
            ImGui::PopID();
        }
        ImGui::EndTable();
        if (remove >= 0)
        {
            sSong.tracks.erase(sSong.tracks.begin() + remove);
            if (sSelTrack >= (int)sSong.tracks.size())
                sSelTrack = (int)sSong.tracks.size() - 1;
            sSelCmd = -1;
        }
    }
    ImGui::BeginDisabled(sSong.tracks.size() >= (size_t)kMaxTracks);
    if (ImGui::Button("+ Track"))
    {
        Track t;
        t.name = "track " + std::to_string(sSong.tracks.size() + 1);
        t.instrument = std::max(0, sSelInst);
        sSong.tracks.push_back(t);
        sSelTrack = (int)sSong.tracks.size() - 1;
        sSelCmd = -1;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Import MIDI..."))
        ImportMidiDialog();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("a .mid into the selected track (its commands are replaced; Cmd+Z undoes it).\n"
                          "No track selected: a new one. You can also drop .mid files on the window.\n"
                          "Notes keep their own length, so they may overlap; 4 can start together.");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::SliderInt("##midioct", &sMidiOctave, -3, 3, sMidiOctave ? "oct %+d" : "oct 0");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("octaves added to the notes of the next MIDI import.\n"
                          "MIDI note 60 is C4 here, \"C3\" in Ableton: a sample rooted at Ableton's C3\n"
                          "has base note C4 here. Sounds an octave too high? Try -1, or raise the base note.");
}

static void Timeline(const std::vector<std::vector<Event>>& all, int songLen)
{
    ImGui::SetNextItemWidth(120);
    ImGui::SliderFloat("zoom", &sBeatPx, 4.0f, 80.0f, "%.0f px/beat");
    const float row = 18.0f;
    float width = std::max(ImGui::GetContentRegionAvail().x, (songLen / (float)kTicksPerBeat + 4) * sBeatPx);
    float height = row * std::max<size_t>(1, all.size()) + 4;
    ImGui::BeginChild("##timeline", ImVec2(0, height + 18), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##tl", ImVec2(width, height));
    bool clicked = ImGui::IsItemClicked();
    ImVec2 m = ImGui::GetIO().MousePos;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float tickPx = sBeatPx / kTicksPerBeat;
    for (int b = 0; b * kTicksPerBeat * tickPx < width; b++)
    {
        float x = p0.x + b * kTicksPerBeat * tickPx;
        dl->AddLine(ImVec2(x, p0.y), ImVec2(x, p0.y + height), b % 4 ? IM_COL32(60, 60, 70, 255) : IM_COL32(110, 110, 130, 255));
    }
    for (size_t ti = 0; ti < all.size(); ti++)
    {
        float y = p0.y + ti * row + 2;
        if ((int)ti == sSelTrack)
            dl->AddRectFilled(ImVec2(p0.x, y - 1), ImVec2(p0.x + width, y + row - 1), IM_COL32(255, 255, 255, 18));
        for (const Event& e : all[ti])
        {
            if (e.c.type != CMD_NOTE)
                continue;
            float x0 = p0.x + e.tick * tickPx, x1 = p0.x + (e.tick + e.length) * tickPx - 1;
            bool sel = (int)ti == sSelTrack && e.cmd == sSelCmd;
            ImU32 col = sel ? IM_COL32(255, 200, 80, 255) : IM_COL32(90, 160, 240, 255);
            dl->AddRectFilled(ImVec2(x0, y), ImVec2(std::max(x0 + 2, x1), y + row - 3), col, 2);
            int ring = 0;
            for (int r = 0; r < kMaxChord; r++)
                if (e.c.pitch[r] >= 0)
                    ring = std::max(ring, e.c.ring[r]);
            if (ring > e.length) // sounds on over the next steps: a thin tail
                dl->AddRectFilled(ImVec2(x1, y + row - 6), ImVec2(p0.x + (e.tick + ring) * tickPx, y + row - 4), col);
            if (x1 - x0 > 22)
                dl->AddText(ImVec2(x0 + 2, y), IM_COL32(10, 10, 20, 255), NoteName(e.c.pitch[0]).c_str());
            if (clicked && m.x >= x0 && m.x <= x1 && m.y >= y && m.y < y + row)
            {
                sSelTrack = (int)ti;
                sSelCmd = e.cmd;
            }
        }
    }
    if (clicked && m.y >= p0.y && m.y < p0.y + height)
    {
        int ti = (int)((m.y - p0.y) / row);
        if (ti >= 0 && ti < (int)all.size() && ti != sSelTrack)
            sSelTrack = ti, sSelCmd = -1;
    }
    if (sPlayPos >= 0)
    {
        float x = p0.x + sPlayPos * tickPx;
        dl->AddLine(ImVec2(x, p0.y), ImVec2(x, p0.y + height), IM_COL32(255, 80, 80, 255), 2);
        float left = ImGui::GetWindowPos().x, right = left + ImGui::GetWindowWidth() - 20;
        if (sPlaying && (x < left || x > right))
            ImGui::SetScrollX(std::max(0.0f, x - p0.x - 40));
    }
    ImGui::EndChild();
}

static void CommandRow(Track& t, int i, int tick, int playing)
{
    Cmd& c = t.cmds[i];
    ImGui::PushID(i);
    ImGui::TableNextRow();
    if (i == playing)
        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(40, 110, 40, 160));

    ImGui::TableNextColumn();
    char label[16];
    snprintf(label, sizeof label, "%d", i + 1);
    if (ImGui::Selectable(label, sSelCmd == i, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap))
    {
        sSelCmd = i;
        if (c.type == CMD_NOTE)
            Blip(c.pitch, kMaxChord, InstrumentAt(t, i), c.velocity);
    }
    if (ImGui::BeginPopupContextItem("##row"))
    {
        sSelCmd = i;
        if (ImGui::MenuItem("Play from here"))
            PlaySong(tick);
        if (ImGui::MenuItem("Duplicate", "Cmd+D"))
            t.cmds.insert(t.cmds.begin() + i + 1, c), sSelCmd = i + 1;
        if (ImGui::MenuItem("Delete", "Del"))
        {
            t.cmds.erase(t.cmds.begin() + i);
            sSelCmd = std::min(i, (int)t.cmds.size() - 1);
            ImGui::EndPopup();
            ImGui::PopID();
            return;
        }
        ImGui::EndPopup();
    }

    ImGui::TableNextColumn();
    ImGui::TextDisabled("%s", TimeName(tick).c_str());

    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##type", CmdName(c.type), ImGuiComboFlags_HeightLarge))
    {
        for (int k = 0; k < CMD_COUNT; k++)
            if (ImGui::Selectable(CmdName(k), k == c.type))
            {
                Cmd n = c;
                n.type = k;
                if (k == CMD_VOLUME && (n.value < 0 || n.value > 127))
                    n.value = 100;
                if (k == CMD_PAN)
                    n.value = 64;
                if (k == CMD_TEMPO)
                    n.value = sSong.tempo;
                if (k == CMD_LOOP_START)
                    n.value = 2;
                c = n;
            }
        ImGui::EndCombo();
    }

    ImGui::TableNextColumn();
    switch (c.type)
    {
        case CMD_NOTE:
        {
            int inst = InstrumentAt(t, i);
            for (int k = 0; k < kMaxChord; k++)
            {
                if (c.pitch[k] < 0)
                    continue;
                ImGui::PushID(k);
                if (PitchEdit("##p", &c.pitch[k]))
                    Blip(&c.pitch[k], 1, inst, c.velocity);
                if (ImGui::BeginPopupContextItem("##pm"))
                {
                    int count = 0;
                    for (int q = 0; q < kMaxChord; q++)
                        count += c.pitch[q] >= 0;
                    if (ImGui::MenuItem("Remove from chord", nullptr, false, count > 1))
                        c.pitch[k] = -1;
                    ImGui::EndPopup();
                }
                ImGui::SameLine(0, 3);
                ImGui::PopID();
            }
            int count = 0;
            for (int q = 0; q < kMaxChord; q++)
                count += c.pitch[q] >= 0;
            if (count < kMaxChord)
            {
                if (ImGui::SmallButton("+"))
                {
                    int top2 = -1;
                    for (int q = 0; q < kMaxChord; q++)
                        top2 = std::max(top2, c.pitch[q]);
                    for (int q = 0; q < kMaxChord; q++)
                        if (c.pitch[q] < 0)
                        {
                            c.pitch[q] = std::min(kMaxPitch, top2 + 4);
                            break;
                        }
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("add a note to play at the same time (chord); right click a note to remove it");
                ImGui::SameLine();
            }
            LengthEdit("len", &c.length);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(54);
            ImGui::DragInt("##vel", &c.velocity, 0.5f, 0, 127, "vel %d");
            ImGui::SameLine();
            if (HasRing(c))
            {
                // each note's own length (from MIDI): it may sound over the next steps
                for (int k = 0; k < kMaxChord; k++)
                {
                    if (c.pitch[k] < 0)
                        continue;
                    ImGui::PushID(100 + k);
                    ImGui::SetNextItemWidth(52);
                    ImGui::DragInt("##ring", &c.ring[k], 0.5f, 1, 0x7FFF, "~%d");
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("how long %s sounds, in ticks (48 = a beat); it may ring over the next steps",
                                          NoteName(c.pitch[k]).c_str());
                    ImGui::PopID();
                    ImGui::SameLine(0, 2);
                }
                ImGui::NewLine();
            }
            else
            {
                ImGui::SetNextItemWidth(62);
                ImGui::DragInt("##hold", &c.hold, 0.5f, 1, 100, "hold %d%%");
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("how much of the length the key is held: 100%% = legato, 50%% = staccato");
            }
            break;
        }
        case CMD_REST:
            LengthEdit("len", &c.length);
            break;
        case CMD_INSTRUMENT:
        {
            ImGui::SetNextItemWidth(160);
            const char* nm = (c.value >= 0 && c.value < (int)sSong.instruments.size()) ? sSong.instruments[c.value].name.c_str() : "(missing)";
            if (ImGui::BeginCombo("##inst", nm))
            {
                for (int k = 0; k < (int)sSong.instruments.size(); k++)
                    if (ImGui::Selectable(sSong.instruments[k].name.c_str(), k == c.value))
                        c.value = k;
                ImGui::EndCombo();
            }
            break;
        }
        case CMD_VOLUME:
            ImGui::SetNextItemWidth(160);
            ImGui::SliderInt("##v", &c.value, 0, 127);
            break;
        case CMD_PAN:
            ImGui::SetNextItemWidth(160);
            ImGui::SliderInt("##v", &c.value, 0, 127, c.value == 64 ? "center" : (c.value < 64 ? "left %d" : "right %d"));
            break;
        case CMD_TRANSPOSE:
            ImGui::SetNextItemWidth(160);
            ImGui::SliderInt("##v", &c.value, -48, 48, "%+d semitones");
            break;
        case CMD_VIBRATO:
            ImGui::SetNextItemWidth(100);
            ImGui::SliderInt("##d", &c.value, 0, 255, c.value ? "depth %d" : "off");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100);
            ImGui::SliderInt("##r", &c.value2, 0, 255, "speed %d");
            break;
        case CMD_BEND:
            ImGui::SetNextItemWidth(160);
            ImGui::SliderInt("##v", &c.value, -127, 127, "%d (127 = +2 semitones)");
            break;
        case CMD_TEMPO:
            ImGui::SetNextItemWidth(160);
            ImGui::SliderInt("##v", &c.value, 1, 255, "%d bpm");
            break;
        case CMD_LOOP_START:
            ImGui::SetNextItemWidth(100);
            ImGui::SliderInt("##v", &c.value, 1, 64, "play %dx");
            ImGui::SameLine();
            ImGui::TextDisabled("up to Loop End");
            break;
        case CMD_LOOP_END:
            ImGui::TextDisabled("back to Loop Start");
            break;
    }
    ImGui::PopID();
}

static void CommandsPanel(const std::vector<Event>& ev)
{
    Track* t = CurTrack();
    if (!t)
    {
        ImGui::TextDisabled("Add a track (+ Track) to write notes.");
        return;
    }
    ImGui::Text("%s", t->name.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("(%d commands, %s)", (int)t->cmds.size(), TimeName(TrackLength(*t)).c_str());

    static const int kAdd[] = {CMD_NOTE, CMD_REST, CMD_INSTRUMENT, CMD_VOLUME, CMD_PAN, CMD_TRANSPOSE, CMD_VIBRATO, CMD_BEND, CMD_TEMPO};
    for (int type : kAdd)
    {
        char label[32];
        snprintf(label, sizeof label, "+%s", CmdName(type));
        if (ImGui::SmallButton(label))
            InsertCmd(NewCmd(type));
        ImGui::SameLine();
    }
    if (ImGui::SmallButton("+Loop"))
    {
        // around the selected command (or at the end)
        Cmd ls = NewCmd(CMD_LOOP_START), le;
        le.type = CMD_LOOP_END;
        if (sSelCmd >= 0 && sSelCmd < (int)t->cmds.size())
        {
            t->cmds.insert(t->cmds.begin() + sSelCmd + 1, le);
            t->cmds.insert(t->cmds.begin() + sSelCmd, ls);
            sSelCmd++;
        }
        else
        {
            t->cmds.push_back(ls);
            t->cmds.push_back(le);
            sSelCmd = (int)t->cmds.size() - 1;
        }
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("repeats the selected command; move more commands in between with Alt+Up/Down");

    bool hasSel = sSelCmd >= 0 && sSelCmd < (int)t->cmds.size();
    ImGui::BeginDisabled(!hasSel);
    if (ImGui::SmallButton("Up") && hasSel && sSelCmd > 0)
        std::swap(t->cmds[sSelCmd], t->cmds[sSelCmd - 1]), sSelCmd--;
    ImGui::SameLine();
    if (ImGui::SmallButton("Down") && hasSel && sSelCmd + 1 < (int)t->cmds.size())
        std::swap(t->cmds[sSelCmd], t->cmds[sSelCmd + 1]), sSelCmd++;
    ImGui::SameLine();
    if (ImGui::SmallButton("Duplicate") && hasSel)
        t->cmds.insert(t->cmds.begin() + sSelCmd + 1, t->cmds[sSelCmd]), sSelCmd++;
    ImGui::SameLine();
    if (ImGui::SmallButton("Delete") && hasSel)
    {
        t->cmds.erase(t->cmds.begin() + sSelCmd);
        sSelCmd = std::min(sSelCmd, (int)t->cmds.size() - 1);
    }
    ImGui::SameLine();
    std::vector<int> ticks = CmdTicks(*t, ev);
    if (ImGui::SmallButton("Play from here") && hasSel)
        PlaySong(ticks[sSelCmd]);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::Checkbox("Write with keys", &sStepInput);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Each key you play (computer keys or the piano) adds a note after the selected one.");
    if (sStepInput)
    {
        ImGui::SameLine();
        LengthEdit("steplen", &sStepLength);
    }

    ticks = CmdTicks(*t, ev);
    int playing = PlayingCmd(ev);
    if (ImGui::BeginTable("##cmds", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit,
                          ImVec2(0, std::max(120.0f, ImGui::GetContentRegionAvail().y))))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 34);
        ImGui::TableSetupColumn("bar.beat", ImGuiTableColumnFlags_WidthFixed, 60);
        ImGui::TableSetupColumn("command", ImGuiTableColumnFlags_WidthFixed, 96);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin((int)t->cmds.size());
        if (sPlaying && playing >= 0)
            clip.IncludeItemByIndex(playing);
        if (sSelCmd >= 0 && sSelCmd < (int)t->cmds.size())
            clip.IncludeItemByIndex(sSelCmd);
        while (clip.Step())
            for (int i = clip.DisplayStart; i < clip.DisplayEnd && i < (int)t->cmds.size(); i++)
                CommandRow(*t, i, ticks[i], playing);
        if (t->cmds.empty())
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            ImGui::TextDisabled("Empty: press +Note, or turn on \"Write with keys\" and play.");
        }
        ImGui::EndTable();
    }
}

/* ---- the computer keyboard as a piano, and shortcuts ------------------------------ */

static void HandleKeys()
{
    static const int kLow[13] = {KEY_Z, KEY_S, KEY_X, KEY_D, KEY_C, KEY_V, KEY_G, KEY_B, KEY_H, KEY_N, KEY_J, KEY_M, KEY_COMMA};
    static const int kHigh[13] = {KEY_Q, KEY_TWO, KEY_W, KEY_THREE, KEY_E, KEY_R, KEY_FIVE, KEY_T, KEY_SIX, KEY_Y, KEY_SEVEN, KEY_U, KEY_I};
    ImGuiIO& io = ImGui::GetIO();
    bool mod = io.KeyCtrl || io.KeySuper;
    if (!sWantsKeys)
    {
        // let go of anything held when the window loses the keys
        for (int r = 0; r < 2; r++)
            for (int k = 0; k < 13; k++)
                if (sKeyChan[r][k] >= 0)
                {
                    NoteOff(sKeyChan[r][k], kC4 + (sOctave - 4 + r) * 12 + k);
                    sKeyChan[r][k] = -1;
                }
        return;
    }
    if (!mod)
    {
        for (int r = 0; r < 2; r++)
            for (int k = 0; k < 13; k++)
            {
                int key = r ? kHigh[k] : kLow[k];
                int pitch = kC4 + (sOctave - 4 + r) * 12 + k;
                if (IsKeyPressed(key) && sKeyChan[r][k] < 0)
                {
                    sKeyChan[r][k] = NoteOn(pitch, sStepVelocity);
                    if (sStepInput && CurTrack() && sKeyChan[r][k] >= -1)
                    {
                        Cmd c = NewCmd(CMD_NOTE);
                        c.pitch[0] = pitch;
                        c.pitch[1] = c.pitch[2] = c.pitch[3] = -1;
                        c.length = sStepLength;
                        c.velocity = sStepVelocity;
                        InsertCmd(c);
                    }
                }
                if (IsKeyReleased(key) && sKeyChan[r][k] >= 0)
                {
                    NoteOff(sKeyChan[r][k], pitch);
                    sKeyChan[r][k] = -1;
                }
            }
        if (IsKeyPressed(KEY_LEFT_BRACKET))
            sOctave = std::max(0, sOctave - 1);
        if (IsKeyPressed(KEY_RIGHT_BRACKET))
            sOctave = std::min(8, sOctave + 1);
        if (IsKeyPressed(KEY_SPACE))
        {
            if (sPlaying)
                StopSong();
            else
                PlaySong(0);
        }
        Track* t = CurTrack();
        if (t && sSelCmd >= 0 && sSelCmd < (int)t->cmds.size())
        {
            if (io.KeyAlt && IsKeyPressed(KEY_UP) && sSelCmd > 0)
                std::swap(t->cmds[sSelCmd], t->cmds[sSelCmd - 1]), sSelCmd--;
            else if (io.KeyAlt && IsKeyPressed(KEY_DOWN) && sSelCmd + 1 < (int)t->cmds.size())
                std::swap(t->cmds[sSelCmd], t->cmds[sSelCmd + 1]), sSelCmd++;
            else if (!io.KeyAlt && IsKeyPressed(KEY_UP) && sSelCmd > 0)
                sSelCmd--;
            else if (!io.KeyAlt && IsKeyPressed(KEY_DOWN) && sSelCmd + 1 < (int)t->cmds.size())
                sSelCmd++;
            else if (IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE))
            {
                t->cmds.erase(t->cmds.begin() + sSelCmd);
                sSelCmd = std::min(sSelCmd, (int)t->cmds.size() - 1);
            }
        }
    }
    else
    {
        if (IsKeyPressed(KEY_Z))
        {
            bool redo = io.KeyShift;
            auto& from = redo ? sRedo : sUndo;
            auto& to = redo ? sUndo : sRedo;
            if (!from.empty())
            {
                to.push_back(sLastText);
                std::string err;
                SongFromText(sSong, from.back(), &err);
                sLastText = from.back();
                from.pop_back();
                if (sSelTrack >= (int)sSong.tracks.size())
                    sSelTrack = (int)sSong.tracks.size() - 1;
                if (sSelInst >= (int)sSong.instruments.size())
                    sSelInst = (int)sSong.instruments.size() - 1;
                sSelCmd = -1;
            }
        }
        if (IsKeyPressed(KEY_S))
            SaveCurrent();
        Track* t = CurTrack();
        if (IsKeyPressed(KEY_D) && t && sSelCmd >= 0 && sSelCmd < (int)t->cmds.size())
            t->cmds.insert(t->cmds.begin() + sSelCmd + 1, t->cmds[sSelCmd]), sSelCmd++;
    }
}

/* ---- the window --------------------------------------------------------------------- */

WEAK void SoundEditor_Toggle(void) { sOpen = !sOpen; }
WEAK bool SoundEditor_IsOpen(void) { return sOpen; }
WEAK bool SoundEditor_WantsKeys(void) { return sOpen && sWantsKeys; }

static void Update()
{
    if (!sAudioReady)
        return;
    double now = GetTime();
    for (size_t i = 0; i < sTimedOff.size();)
    {
        if (now >= sTimedOff[i].at)
        {
            Seq_NoteOff(sTimedOff[i].handle);
            sTimedOff.erase(sTimedOff.begin() + i);
        }
        else
            i++;
    }
    if (sPlaying)
    {
        if (!Audio_IsSequencePlaying(kSongPlayer))
        {
            sPlaying = false;
            sPlayPos = -1;
        }
        else
        {
            u32 t = Audio_GetSequenceTick(kSongPlayer);
            int span = std::max(1, sPlayEnd - sPlayFrom);
            if (!sPlayLoop && sSong.loop && t >= (u32)span)
            {
                PlaySong(0);
                Audio_Update();
                return;
            }
            sPlayPos = sPlayFrom + (int)(sPlayLoop ? t % (u32)span : std::min<u32>(t, (u32)span));
            ApplyMixer();
        }
    }
    Audio_Update();
}

/* Tools > Music: plays assets/audio/seq/<name>.nseq on the music player, through the same audio as here. */
WEAK bool SoundEditor_PreviewSequence(const char* name)
{
    EnsureAudio();
    sPlaying = false; // the Sound Editor's own song is not the one playing now
    return Audio_PlaySequence(kSongPlayer, name);
}

WEAK void SoundEditor_StopPreview(void)
{
    if (sAudioReady)
        Audio_StopSequence(kSongPlayer);
}

WEAK bool SoundEditor_IsPreviewPlaying(void)
{
    return sAudioReady && Audio_IsSequencePlaying(kSongPlayer);
}

WEAK bool SoundEditor_AudioRunning(void) { return sAudioReady; }

WEAK void SoundEditor_Draw(void)
{
    Update();
    if (!sOpen)
    {
        sWantsKeys = false;
        return;
    }
    EnsureAudio();
    if (!sSongReady)
    {
        ScanSongs();
        NewSong();
    }

    // wavs dropped on the editor window
    if (IsFileDropped())
    {
        FilePathList files = LoadDroppedFiles();
        std::vector<std::string> paths;
        for (unsigned i = 0; i < files.count; i++)
            paths.push_back(files.paths[i]);
        UnloadDroppedFiles(files);
        std::vector<std::string> wavs;
        for (const std::string& f : paths)
        {
            std::string ext = fs::path(f).extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (IsMidiPath(f))
                ImportMidiFile(f); // into the selected track
            else if (ext == ".sf2")
                sDroppedSf2 = f; // opened inside the window (a popup)
            else
                wavs.push_back(f);
        }
        if (!wavs.empty())
            ImportFiles(wavs);
    }

    ImGui::SetNextWindowSize(ImVec2(1180, 720), ImGuiCond_FirstUseEver);
    bool dirty = SongToText(sSong) != sSavedText;
    char title[128];
    snprintf(title, sizeof title, "Sound Editor - %s%s###SoundEditor", sSong.name.c_str(), dirty ? " *" : "");
    if (!ImGui::Begin(title, &sOpen))
    {
        sWantsKeys = false;
        ImGui::End();
        return;
    }
    sWantsKeys = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput;

    // ---- song bar
    ImGui::SetNextItemWidth(140);
    if (ImGui::BeginCombo("##songs", "Open...", ImGuiComboFlags_HeightLarge))
    {
        ScanSongs();
        if (sSongNames.empty())
            ImGui::TextDisabled("no songs saved yet");
        for (auto& n : sSongNames)
            if (ImGui::Selectable(n.c_str(), n == sSong.name))
                OpenSong(n);
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("New"))
    {
        ScanSongs();
        NewSong();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(140);
    ImGui::InputText("##name", sNameBuf, sizeof sNameBuf);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The song's name: assets/audio/seq/<name>.nseq. The game plays it with\n"
                          "Music_Play(\"name\", 0) (add it in Tools > Music) or Audio_PlaySequence(player, \"name\")");
    ImGui::SameLine();
    if (ImGui::Button(dirty ? "Save *" : "Save"))
        SaveCurrent();
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    if (ImGui::Button(sPlaying ? "Stop (Space)" : "Play (Space)"))
    {
        if (sPlaying)
            StopSong();
        else
            PlaySong(0);
    }
    ImGui::SameLine();
    ImGui::Checkbox("Loop", &sSong.loop);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90);
    ImGui::SliderInt("##tempo", &sSong.tempo, 20, 255, "%d bpm");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90);
    ImGui::SliderInt("##svol", &sSong.volume, 0, 127, "vol %d");
    ImGui::SameLine();
    int len = SongLength(sSong);
    ImGui::Text("%s / %s", sPlayPos >= 0 ? TimeName(sPlayPos).c_str() : "-", TimeName(len).c_str());

    if (!sStatus.empty() && GetTime() - sStatusTime < 12.0)
        ImGui::TextColored(sStatusError ? ImVec4(1, 0.45f, 0.35f, 1) : ImVec4(0.6f, 0.9f, 0.6f, 1), "%s", sStatus.c_str());
    else
        ImGui::TextDisabled("Space: play / stop   keys Z..M / Q..I: piano   [ ]: octave   Cmd+Z: undo   Cmd+S: save");

    // ---- body
    if (ImGui::BeginTable("##body", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV))
    {
        ImGui::TableSetupColumn("sounds", ImGuiTableColumnFlags_WidthStretch, 0.34f);
        ImGui::TableSetupColumn("song", ImGuiTableColumnFlags_WidthStretch, 0.66f);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::BeginChild("##left");
        if (ImGui::BeginTabBar("##lefttabs"))
        {
            if (ImGui::BeginTabItem("Instruments"))
            {
                InstrumentsPanel();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Samples"))
            {
                SamplesPanel();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::Separator();
        KeyboardBar();
        ImGui::EndChild();

        ImGui::TableSetColumnIndex(1);
        ImGui::BeginChild("##right");
        std::vector<std::vector<Event>> all;
        for (const Track& t : sSong.tracks)
            all.push_back(Expand(t));
        TracksPanel();
        Timeline(all, len);
        CommandsPanel(sSelTrack >= 0 && sSelTrack < (int)all.size() ? all[sSelTrack] : std::vector<Event>());
        ImGui::EndChild();
        ImGui::EndTable();
    }
    HandleKeys();
    ImGui::End();

    // ---- undo history, and hearing changes at once
    std::string text = SongToText(sSong);
    if (text != sLastText && !ImGui::IsAnyItemActive())
    {
        sUndo.push_back(sLastText);
        if (sUndo.size() > 200)
            sUndo.erase(sUndo.begin());
        sRedo.clear();
        sLastText = text;
    }
    if (sPlaying && sLastText != sPlayedText && !ImGui::IsAnyItemActive())
        PlaySong(sPlayPos >= 0 ? sPlayPos : 0); // where it was, with the change
}
