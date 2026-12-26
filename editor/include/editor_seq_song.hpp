#pragma once

/* The Sound Editor's data: a song (instruments + tracks of commands) and how it
 * becomes what the game plays (an .nseq, played by src/audio/sequence.c).
 * No ImGui here, so it can be tested on its own.
 *
 * Files (the user never opens them by hand):
 *   assets/audio/songs/<name>.nsong   the song as the editor keeps it (text)
 *   assets/audio/seq/<name>.nseq      what the game plays
 *   assets/audio/samples/<x>.wav      the sounds (imported, 16-bit mono)
 */

#include <cstdint>
#include <string>
#include <vector>

namespace SeqSong
{

constexpr int kTicksPerBeat = 48;
constexpr int kMaxTracks = 16;  // SEQ_TRACKS
constexpr int kMaxChord = 4;    // notes starting together in one step
constexpr int kMaxPitch = 127;  // MIDI numbers: 60 = C4, 21 = A0
constexpr int kC4 = 60;

enum CmdType
{
    CMD_NOTE,       // pitch[0..3] (-1 = none), length, velocity, hold
    CMD_REST,       // length
    CMD_INSTRUMENT, // value = instrument
    CMD_VOLUME,     // value 0-127
    CMD_PAN,        // value 0 (left) - 64 - 127 (right)
    CMD_TRANSPOSE,  // value semitones
    CMD_VIBRATO,    // value depth 0-255 (0 = off), value2 speed 0-255
    CMD_BEND,       // value -127..127 = -2..+2 semitones
    CMD_TEMPO,      // value bpm (the whole song)
    CMD_LOOP_START, // value: times to play what follows, up to its Loop End
    CMD_LOOP_END,
    CMD_COUNT
};

const char* CmdName(int type);

struct Cmd
{
    int type = CMD_NOTE;
    int pitch[kMaxChord] = {kC4, -1, -1, -1};
    int length = kTicksPerBeat;
    int velocity = 100;
    int hold = 90; // % of the length the key is held (100 = to the next note)
    // Ticks each note of the chord sounds, 0 = use hold. It may outlast length:
    // the next steps then play over it. MIDI imports set it.
    int ring[kMaxChord] = {0, 0, 0, 0};
    int value = 0;
    int value2 = 0;
};

/* a sample over a range of notes (soundfont instruments have many) */
struct Zone
{
    std::string sample;
    int lo = 0, hi = 127; // notes it plays
    int base = kC4;       // the note at which it sounds as recorded
    int fine = 0;         // cents on top
};

struct Instrument
{
    std::string name = "instrument";
    std::string sample;    // path under assets/audio/samples/
    int baseNote = kC4;    // the note at which the sample sounds as recorded
    int attackMs = 0;
    int decayMs = 0;       // to sustain
    int sustain = 100;     // % level held
    int releaseMs = 150;   // after the key is let go
    bool fullSample = false; // ignore release: the sample always plays to its end
    int fine = 0;          // cents on top of baseNote

    // Key split: notes below rangeLo play sampleLo, notes above rangeHi play
    // sampleHi (empty = the normal sample there too).
    std::string sampleLo, sampleHi;
    int baseLo = kC4, baseHi = kC4;
    int fineLo = 0, fineHi = 0;
    int rangeLo = 0;    // lowest note of the normal sample
    int rangeHi = 127;  // highest note of the normal sample

    // From a soundfont: its own zones, used instead of the samples above.
    std::vector<Zone> zones;
};

/* the zones an instrument plays (its own, or made of normal / low / high) */
std::vector<Zone> ZonesOf(const Instrument& in);
/* the sample a note plays, its base note and cents */
std::string SampleForNote(const Instrument& in, int pitch, int* base = nullptr, int* fine = nullptr);

struct Track
{
    std::string name = "track";
    int instrument = 0;
    int volume = 100;
    int pan = 64;
    bool mute = false;
    bool solo = false;
    std::vector<Cmd> cmds;
};

struct Song
{
    std::string name = "song";
    int tempo = 120;
    int volume = 100;
    bool loop = false;
    std::vector<Instrument> instruments;
    std::vector<Track> tracks;
};

/* ---- where things are ---- */
void SetAssetRoot(const std::string& root); // the assets folder (absolute)
std::string AssetPath(const std::string& rel); // e.g. "audio/songs/x.nsong"
std::string SamplePath(const std::string& rel); // under audio/samples/

/* ---- notes ---- */
std::string NoteName(int pitch); // "C4", "A#3"
int ParseNote(const std::string& s); // -1 if not a note
float NoteHz(int pitch);

/* ---- wav files ---- */
struct WavInfo
{
    bool ok = false;
    std::string error;
    int rate = 0, channels = 0, bits = 0;
    uint32_t frames = 0;
    int loopStart = -1;  // frames; -1 = no loop
    int loopEnd = 0;     // exclusive
    int baseNote = -1;   // from the wav (inst / smpl chunk), -1 = none
};
WavInfo ReadWavInfo(const std::string& path);
bool ReadWavMono(const std::string& path, std::vector<int16_t>& out, WavInfo* info = nullptr);
/* any PCM / float wav -> 16-bit mono wav at dst (keeps rate, loop, base note) */
bool ImportWav(const std::string& src, const std::string& dst, std::string* err);
/* sets (start >= 0) or removes (start < 0) the loop of a wav; end exclusive */
bool SetWavLoop(const std::string& path, int start, int end, std::string* err);
/* 16-bit mono samples -> a wav file (loopStart < 0: none; baseNote < 0: none) */
bool WriteWav16(const std::string& path, const std::vector<int16_t>& pcm, int rate, int loopStart, int loopEnd,
                int baseNote, std::string* err);

/* ---- song files ---- */
bool SaveSong(const Song& song, const std::string& path, std::string* err);
bool LoadSong(Song& song, const std::string& path, std::string* err);
std::string SongToText(const Song& song);
bool SongFromText(Song& song, const std::string& text, std::string* err);

/* ---- what it sounds like: time line of each track (loops unrolled) ---- */
struct Event
{
    int tick = 0;    // start
    int length = 0;  // notes and rests; 0 for the rest
    int cmd = 0;     // index in the track's cmds
    Cmd c;
};
std::vector<Event> Expand(const Track& track, std::string* err = nullptr);
int TrackLength(const Track& track); // ticks
int SongLength(const Song& song);

/* ---- soundfonts (.sf2) ---- */
struct Sf2Preset
{
    int bank = 0, program = 0; // bank 128: drum kits
    std::string name;
    int index = 0;             // in the file (for ImportSf2Preset)
};
/* the presets (instruments) of a .sf2 file */
bool ReadSf2Presets(const std::string& path, std::vector<Sf2Preset>& out, std::string* err);
/* one preset (Sf2Preset::index) -> an instrument; its samples are written as
 * wavs to assets/audio/samples/<folder>/ (folder: e.g. the font's name) */
bool ImportSf2Preset(const std::string& path, int index, const std::string& folder, Instrument& out, std::string* err);

/* ---- MIDI ---- */
/* A Standard MIDI File (format 0 or 1, all its tracks and channels together)
 * -> the commands of one track: notes that start together become a chord step
 * (4 at most), each note keeps its own length (ring), so notes that overlap
 * play over each other. Volume (CC7), pan (CC10), sustain pedal (CC64) and
 * pitch bend (+-2 semitones) come along. The track's commands are replaced.
 * tempo = the file's first tempo, 0 if none. report: what was done, for the
 * status line. transpose: semitones added to every note (-12 = an octave down). */
bool ImportMidi(const std::string& path, Track& track, int* tempo, std::string* report, std::string* err,
                int transpose = 0);
bool HasRing(const Cmd& c);

/* ---- building what the game plays ---- */
/* The .nseq, from startTick on (what came before sets instrument, volume...).
 * auditionSample: one more instrument (number instruments.size()) that plays
 * that sample as it is, for trying it out. */
bool BuildSeq(const Song& song, int startTick, const std::string& auditionSample, std::vector<uint8_t>& out,
              std::string* err);
/* only the instruments (no notes): for playing them with the keyboard */
bool BuildInstruments(const Song& song, const std::string& auditionSample, std::vector<uint8_t>& out, std::string* err);

} // namespace SeqSong
