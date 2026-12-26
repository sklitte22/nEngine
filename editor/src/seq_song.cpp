/*
 * Sound Editor data: songs, wav files, MIDI and soundfont import, and the
 * compiler from a song to what the game plays (an .nseq, see the top of
 * src/audio/sequence.c for its layout). See editor_seq_song.hpp.
 *
 * The .nseq is the song's time line written out: loops unrolled, transpose
 * added to the notes, each note with the time it is held. The engine only
 * walks through it.
 */
#include "editor_seq_song.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <sstream>

namespace SeqSong
{

static const char* const kCmdNames[CMD_COUNT] = {
    "Note", "Rest", "Instrument", "Volume", "Pan", "Transpose", "Vibrato", "Bend", "Tempo", "Loop Start", "Loop End",
};
static const char* const kCmdKeys[CMD_COUNT] = {
    "note", "rest", "instrument", "volume", "pan", "transpose", "vibrato", "bend", "tempo", "loop", "endloop",
};

const char* CmdName(int type)
{
    return (type >= 0 && type < CMD_COUNT) ? kCmdNames[type] : "?";
}

static int Clamp(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }

/* ---- notes ---------------------------------------------------------------- */

static const char* const kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

std::string NoteName(int pitch)
{
    if (pitch < 0)
        return "-";
    int midi = pitch;
    char buf[8];
    snprintf(buf, sizeof buf, "%s%d", kNoteNames[midi % 12], midi / 12 - 1);
    return buf;
}

int ParseNote(const std::string& in)
{
    std::string s;
    for (char c : in)
        if (c != ' ')
            s += (char)toupper((unsigned char)c);
    if (s.empty())
        return -1;
    static const int base[7] = {9, 11, 0, 2, 4, 5, 7}; // A B C D E F G
    if (s[0] < 'A' || s[0] > 'G')
        return -1;
    int semi = base[s[0] - 'A'];
    size_t i = 1;
    if (i < s.size() && (s[i] == '#' || s[i] == 'S'))
        semi++, i++;
    else if (i < s.size() && s[i] == 'B' && i + 1 < s.size())
        semi--, i++;
    if (i >= s.size())
        return -1;
    char* end = nullptr;
    long octave = strtol(s.c_str() + i, &end, 10);
    if (*end)
        return -1;
    int pitch = (int)(octave + 1) * 12 + semi;
    return (pitch >= 0 && pitch <= kMaxPitch) ? pitch : -1;
}

float NoteHz(int pitch)
{
    return 440.0f * powf(2.0f, (pitch - 69) / 12.0f);
}

/* ---- little helpers ------------------------------------------------------- */

static bool ReadFile(const std::string& path, std::vector<uint8_t>& out)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
        return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? (size_t)n : 0);
    bool ok = n <= 0 || fread(out.data(), 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    return ok;
}

static bool WriteFile(const std::string& path, const std::vector<uint8_t>& data)
{
    FILE* f = fopen(path.c_str(), "wb");
    if (!f)
        return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = (fclose(f) == 0) && ok;
    return ok;
}

static uint32_t LE32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t LE16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static void Put16(std::vector<uint8_t>& o, int v) { o.push_back(v & 0xFF); o.push_back((v >> 8) & 0xFF); }
static void Put32(std::vector<uint8_t>& o, uint32_t v)
{
    for (int i = 0; i < 4; i++)
        o.push_back((v >> (8 * i)) & 0xFF);
}
static void PutStr(std::vector<uint8_t>& o, const std::string& s)
{
    size_t n = std::min<size_t>(s.size(), 255);
    o.push_back((uint8_t)n);
    o.insert(o.end(), s.begin(), s.begin() + n);
}
static void PutTag(std::vector<uint8_t>& o, const char* tag) { o.insert(o.end(), tag, tag + 4); }

/* ---- wav ------------------------------------------------------------------- */

struct WavChunks
{
    int format = 0, channels = 0, rate = 0, bits = 0, block = 0;
    const uint8_t* data = nullptr;
    uint32_t dataBytes = 0;
    int loopStart = -1, loopEnd = 0;
    int unity = -1, instNote = -1;
};

static bool ParseWav(const std::vector<uint8_t>& d, WavChunks& w, std::string* err)
{
    if (d.size() < 12 || memcmp(d.data(), "RIFF", 4) != 0 || memcmp(d.data() + 8, "WAVE", 4) != 0)
    {
        if (err)
            *err = "not a wav file";
        return false;
    }
    size_t pos = 12;
    while (pos + 8 <= d.size())
    {
        const uint8_t* c = d.data() + pos;
        uint32_t size = LE32(c + 4);
        const uint8_t* body = c + 8;
        uint32_t avail = (uint32_t)std::min<size_t>(size, d.size() - pos - 8);
        if (!memcmp(c, "fmt ", 4) && avail >= 16)
        {
            w.format = LE16(body);
            w.channels = LE16(body + 2);
            w.rate = (int)LE32(body + 4);
            w.block = LE16(body + 12);
            w.bits = LE16(body + 14);
            if (w.format == 0xFFFE && avail >= 26) // WAVE_FORMAT_EXTENSIBLE: the real format in the GUID
                w.format = LE16(body + 24);
        }
        else if (!memcmp(c, "data", 4))
        {
            w.data = body;
            w.dataBytes = avail;
        }
        else if (!memcmp(c, "smpl", 4) && avail >= 36)
        {
            w.unity = (int)LE32(body + 12);
            uint32_t loops = LE32(body + 28);
            if (loops > 0 && avail >= 36 + 24)
            {
                w.loopStart = (int)LE32(body + 36 + 8);
                w.loopEnd = (int)LE32(body + 36 + 12) + 1; // smpl end is inclusive
            }
        }
        else if (!memcmp(c, "inst", 4) && avail >= 1)
        {
            w.instNote = body[0];
        }
        pos += 8 + (size_t)size + (size & 1);
    }
    bool pcm = (w.format == 1 && (w.bits == 8 || w.bits == 16 || w.bits == 24 || w.bits == 32)) ||
               (w.format == 3 && (w.bits == 32 || w.bits == 64));
    if (!w.data || !pcm || w.channels < 1 || w.rate <= 0)
    {
        if (err)
            *err = w.data ? "only PCM (8/16/24/32-bit) or float wavs" : "the wav has no sound data";
        return false;
    }
    if (w.block <= 0)
        w.block = w.channels * w.bits / 8;
    return true;
}

static int WavBaseNote(const WavChunks& w)
{
    int midi = w.instNote >= 0 ? w.instNote : w.unity;
    if (midi < 0 || midi > 127)
        return -1;
    return midi;
}

WavInfo ReadWavInfo(const std::string& path)
{
    // only the chunk headers and the small chunks: the sound data is skipped
    WavInfo info;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
    {
        info.error = "cannot read " + path;
        return info;
    }
    std::vector<uint8_t> d(12);
    if (fread(d.data(), 1, 12, f) != 12 || memcmp(d.data(), "RIFF", 4) != 0 || memcmp(d.data() + 8, "WAVE", 4) != 0)
    {
        fclose(f);
        info.error = "not a wav file";
        return info;
    }
    // rebuild a small wav of the header chunks with an empty data chunk of the
    // right size, so ParseWav reads it the same way
    uint32_t dataBytes = 0;
    bool hasData = false;
    for (;;)
    {
        uint8_t h[8];
        if (fread(h, 1, 8, f) != 8)
            break;
        uint32_t size = LE32(h + 4);
        if (!memcmp(h, "data", 4))
        {
            hasData = true;
            dataBytes = size;
            if (fseek(f, (long)size + (size & 1), SEEK_CUR) != 0)
                break;
            continue;
        }
        if (size > (1u << 20))
        {
            if (fseek(f, (long)size + (size & 1), SEEK_CUR) != 0)
                break;
            continue;
        }
        size_t at = d.size();
        d.insert(d.end(), h, h + 8);
        d.resize(at + 8 + size + (size & 1));
        if (fread(d.data() + at + 8, 1, size + (size & 1), f) < size)
        {
            d.resize(at + 8 + size);
            break;
        }
    }
    long fileEnd = ftell(f);
    fclose(f);
    (void)fileEnd;
    if (!hasData)
    {
        info.error = "the wav has no sound data";
        return info;
    }
    WavChunks w;
    // a data chunk of 0 bytes would fail the checks: parse, then put the size in
    d.insert(d.end(), {'d', 'a', 't', 'a', 0, 0, 0, 0});
    if (!ParseWav(d, w, &info.error))
    {
        if (info.error == "the wav has no sound data")
            info.error = "unreadable wav";
        if (!w.data || w.rate <= 0)
            return info;
    }
    if (w.block <= 0)
    {
        info.error = "unreadable wav";
        return info;
    }
    info.error.clear();
    info.ok = true;
    info.rate = w.rate;
    info.channels = w.channels;
    info.bits = w.bits;
    info.frames = dataBytes / (uint32_t)w.block;
    if (w.loopStart >= 0 && w.loopEnd > w.loopStart && (uint32_t)w.loopStart < info.frames)
    {
        info.loopStart = w.loopStart;
        info.loopEnd = std::min<int>(w.loopEnd, (int)info.frames);
    }
    info.baseNote = WavBaseNote(w);
    return info;
}

static float SampleAt(const WavChunks& w, uint32_t frame, int ch)
{
    const uint8_t* q = w.data + (size_t)frame * w.block + (size_t)ch * (w.bits / 8);
    if (w.format == 3)
    {
        if (w.bits == 32)
        {
            float f;
            memcpy(&f, q, 4);
            return f;
        }
        double dd;
        memcpy(&dd, q, 8);
        return (float)dd;
    }
    switch (w.bits)
    {
        case 8: return ((int)q[0] - 128) / 128.0f;
        case 16: return (int16_t)(q[0] | (q[1] << 8)) / 32768.0f;
        case 24: return (int32_t)((q[0] << 8) | (q[1] << 16) | ((uint32_t)q[2] << 24)) / 2147483648.0f;
        default: return (int32_t)LE32(q) / 2147483648.0f;
    }
}

static void ToMono16(const WavChunks& w, std::vector<int16_t>& out)
{
    uint32_t frames = w.dataBytes / (uint32_t)w.block;
    out.resize(frames);
    for (uint32_t i = 0; i < frames; i++)
    {
        float sum = 0;
        for (int c = 0; c < w.channels; c++)
            sum += SampleAt(w, i, c);
        float v = sum / w.channels * 32767.0f;
        v = std::max(-32768.0f, std::min(32767.0f, v));
        out[i] = (int16_t)lrintf(v);
    }
}

bool ReadWavMono(const std::string& path, std::vector<int16_t>& out, WavInfo* info)
{
    std::vector<uint8_t> d;
    WavChunks w;
    if (!ReadFile(path, d) || !ParseWav(d, w, nullptr))
        return false;
    ToMono16(w, out);
    if (info)
        *info = ReadWavInfo(path);
    return true;
}

static std::vector<uint8_t> MakeWav16(const std::vector<int16_t>& pcm, int rate, int loopStart, int loopEnd, int baseNote)
{
    std::vector<uint8_t> o;
    PutTag(o, "RIFF");
    Put32(o, 0); // size, below
    PutTag(o, "WAVE");
    PutTag(o, "fmt ");
    Put32(o, 16);
    Put16(o, 1);
    Put16(o, 1);
    Put32(o, (uint32_t)rate);
    Put32(o, (uint32_t)rate * 2);
    Put16(o, 2);
    Put16(o, 16);
    if (loopStart >= 0 || baseNote >= 0)
    {
        // smpl: unity note (MIDI) and the loop; the engine reads both
        PutTag(o, "smpl");
        Put32(o, 36 + (loopStart >= 0 ? 24 : 0));
        Put32(o, 0);                                     // manufacturer
        Put32(o, 0);                                     // product
        Put32(o, (uint32_t)(1000000000.0 / rate));       // sample period (ns)
        Put32(o, (uint32_t)(baseNote >= 0 ? baseNote : 60)); // unity note
        Put32(o, 0);                                     // pitch fraction
        Put32(o, 0);                                     // SMPTE format
        Put32(o, 0);                                     // SMPTE offset
        Put32(o, loopStart >= 0 ? 1 : 0);                // loops
        Put32(o, 0);                                     // sampler data
        if (loopStart >= 0)
        {
            Put32(o, 0);                     // cue id
            Put32(o, 0);                     // forward
            Put32(o, (uint32_t)loopStart);
            Put32(o, (uint32_t)(loopEnd - 1)); // inclusive
            Put32(o, 0);                     // fraction
            Put32(o, 0);                     // play count: forever
        }
    }
    PutTag(o, "data");
    Put32(o, (uint32_t)pcm.size() * 2);
    for (int16_t s : pcm)
        Put16(o, s);
    uint32_t riff = (uint32_t)o.size() - 8;
    memcpy(o.data() + 4, &riff, 4); // little endian host (mac / pc)
    return o;
}

bool WriteWav16(const std::string& path, const std::vector<int16_t>& pcm, int rate, int loopStart, int loopEnd,
                int baseNote, std::string* err)
{
    if (!WriteFile(path, MakeWav16(pcm, rate, loopStart, loopEnd, baseNote)))
    {
        if (err)
            *err = "cannot write " + path;
        return false;
    }
    return true;
}

bool ImportWav(const std::string& src, const std::string& dst, std::string* err)
{
    std::vector<uint8_t> d;
    if (!ReadFile(src, d))
    {
        if (err)
            *err = "cannot read " + src;
        return false;
    }
    WavChunks w;
    if (!ParseWav(d, w, err))
        return false;
    std::vector<int16_t> pcm;
    ToMono16(w, pcm);
    if (pcm.empty())
    {
        if (err)
            *err = "the wav is empty";
        return false;
    }
    int ls = -1, le = 0;
    if (w.loopStart >= 0 && w.loopEnd > w.loopStart && (size_t)w.loopStart < pcm.size())
    {
        ls = w.loopStart;
        le = std::min<int>(w.loopEnd, (int)pcm.size());
    }
    if (!WriteFile(dst, MakeWav16(pcm, w.rate, ls, le, WavBaseNote(w))))
    {
        if (err)
            *err = "cannot write " + dst;
        return false;
    }
    return true;
}

bool SetWavLoop(const std::string& path, int start, int end, std::string* err)
{
    std::vector<uint8_t> d;
    if (!ReadFile(path, d))
    {
        if (err)
            *err = "cannot read " + path;
        return false;
    }
    WavChunks w;
    if (!ParseWav(d, w, err))
        return false;
    std::vector<int16_t> pcm;
    ToMono16(w, pcm);
    int n = (int)pcm.size();
    if (start >= 0)
    {
        start = std::max(0, std::min(start, n - 1));
        end = std::max(start + 1, std::min(end, n));
    }
    // (an imported wav is 16-bit mono already: nothing is lost by writing it again)
    if (!WriteFile(path, MakeWav16(pcm, w.rate, start, end, WavBaseNote(w))))
    {
        if (err)
            *err = "cannot write " + path;
        return false;
    }
    return true;
}

/* ---- song files: one thing per line, "quoted" names ------------------------ */

static std::string Quote(const std::string& s)
{
    std::string o = "\"";
    for (char c : s)
    {
        if (c == '"' || c == '\\')
            o += '\\';
        if (c != '\n' && c != '\r')
            o += c;
    }
    return o + "\"";
}

static std::vector<std::string> Tokens(const std::string& line)
{
    std::vector<std::string> t;
    size_t i = 0;
    while (i < line.size())
    {
        while (i < line.size() && isspace((unsigned char)line[i]))
            i++;
        if (i >= line.size() || line[i] == '#')
            break;
        std::string tok;
        if (line[i] == '"')
        {
            i++;
            while (i < line.size() && line[i] != '"')
            {
                if (line[i] == '\\' && i + 1 < line.size())
                    i++;
                tok += line[i++];
            }
            i++;
        }
        else
        {
            while (i < line.size() && !isspace((unsigned char)line[i]))
                tok += line[i++];
        }
        t.push_back(tok);
    }
    return t;
}

/* "key value" pairs after the first words */
static int Field(const std::vector<std::string>& t, const char* key, int def)
{
    for (size_t i = 0; i + 1 < t.size(); i++)
        if (t[i] == key)
            return atoi(t[i + 1].c_str());
    return def;
}

std::string SongToText(const Song& song)
{
    std::ostringstream o;
    o << "nsong 2\n"; // 2: notes are MIDI numbers (60 = C4); 1 had 39 = C4
    o << "# made by the nengine editor (Sound Editor). Edit it there.\n";
    o << "name " << Quote(song.name) << "\n";
    o << "tempo " << song.tempo << "\nvolume " << song.volume << "\nloop " << (song.loop ? 1 : 0) << "\n";
    for (const Instrument& in : song.instruments)
    {
        o << "instrument " << Quote(in.name) << " " << Quote(in.sample) << " base " << in.baseNote << " attack "
          << in.attackMs << " decay " << in.decayMs << " sustain " << in.sustain << " release " << in.releaseMs
          << " full " << (in.fullSample ? 1 : 0);
        if (in.fine)
            o << " fine " << in.fine;
        if (!in.sampleLo.empty())
            o << " lo " << Quote(in.sampleLo) << " lobase " << in.baseLo << " lofine " << in.fineLo << " rlo " << in.rangeLo;
        if (!in.sampleHi.empty())
            o << " hi " << Quote(in.sampleHi) << " hibase " << in.baseHi << " hifine " << in.fineHi << " rhi " << in.rangeHi;
        o << "\n";
        for (const Zone& z : in.zones)
            o << "  zone " << Quote(z.sample) << " lo " << z.lo << " hi " << z.hi << " base " << z.base << " fine " << z.fine
              << "\n";
    }
    for (const Track& tr : song.tracks)
    {
        o << "track " << Quote(tr.name) << " inst " << tr.instrument << " vol " << tr.volume << " pan " << tr.pan
          << " mute " << (tr.mute ? 1 : 0) << " solo " << (tr.solo ? 1 : 0) << "\n";
        for (const Cmd& c : tr.cmds)
        {
            o << "  " << kCmdKeys[c.type];
            switch (c.type)
            {
                case CMD_NOTE:
                    o << " " << c.pitch[0] << " " << c.pitch[1] << " " << c.pitch[2] << " " << c.pitch[3] << " len "
                      << c.length << " vel " << c.velocity << " hold " << c.hold;
                    if (HasRing(c))
                        o << " ring " << c.ring[0] << " " << c.ring[1] << " " << c.ring[2] << " " << c.ring[3];
                    break;
                case CMD_REST:
                    o << " len " << c.length;
                    break;
                case CMD_VIBRATO:
                    o << " " << c.value << " " << c.value2;
                    break;
                case CMD_LOOP_END:
                    break;
                default:
                    o << " " << c.value;
                    break;
            }
            o << "\n";
        }
        o << "end\n";
    }
    return o.str();
}

bool SaveSong(const Song& song, const std::string& path, std::string* err)
{
    std::string text = SongToText(song);
    std::vector<uint8_t> bytes(text.begin(), text.end());
    if (!WriteFile(path, bytes))
    {
        if (err)
            *err = "cannot write " + path;
        return false;
    }
    return true;
}

bool LoadSong(Song& song, const std::string& path, std::string* err)
{
    std::vector<uint8_t> bytes;
    if (!ReadFile(path, bytes))
    {
        if (err)
            *err = "cannot read " + path;
        return false;
    }
    return SongFromText(song, std::string(bytes.begin(), bytes.end()), err);
}

bool SongFromText(Song& song, const std::string& text, std::string* err)
{
    std::istringstream f(text);
    Song s;
    s.instruments.clear();
    s.tracks.clear();
    std::string line;
    int ln = 0;
    Track* tr = nullptr;
    int version = 2;
    while (std::getline(f, line))
    {
        ln++;
        std::vector<std::string> t = Tokens(line);
        if (t.empty())
            continue;
        const std::string& k = t[0];
        if (k == "nsong")
        {
            version = t.size() > 1 ? atoi(t[1].c_str()) : 1;
            continue;
        }
        if (k == "zone" && t.size() >= 2 && !tr && !s.instruments.empty())
        {
            Zone z;
            z.sample = t[1];
            z.lo = Field(t, "lo", 0);
            z.hi = Field(t, "hi", 127);
            z.base = Field(t, "base", kC4);
            z.fine = Field(t, "fine", 0);
            s.instruments.back().zones.push_back(z);
            continue;
        }
        if (k == "name" && t.size() > 1 && !tr)
            s.name = t[1];
        else if (k == "tempo" && t.size() > 1 && !tr)
            s.tempo = atoi(t[1].c_str());
        else if (k == "volume" && t.size() > 1 && !tr)
            s.volume = atoi(t[1].c_str());
        else if (k == "loop" && t.size() > 1 && !tr)
            s.loop = atoi(t[1].c_str()) != 0;
        else if (k == "instrument" && t.size() >= 3 && !tr)
        {
            Instrument in;
            in.name = t[1];
            in.sample = t[2];
            in.baseNote = Field(t, "base", kC4);
            in.attackMs = Field(t, "attack", 0);
            in.decayMs = Field(t, "decay", 0);
            in.sustain = Field(t, "sustain", 100);
            in.releaseMs = Field(t, "release", 150);
            in.fullSample = Field(t, "full", 0) != 0;
            in.fine = Field(t, "fine", 0);
            for (size_t q = 3; q + 1 < t.size(); q++)
            {
                if (t[q] == "lo")
                    in.sampleLo = t[q + 1];
                else if (t[q] == "hi")
                    in.sampleHi = t[q + 1];
            }
            in.baseLo = Field(t, "lobase", kC4);
            in.fineLo = Field(t, "lofine", 0);
            in.rangeLo = Field(t, "rlo", 0);
            in.baseHi = Field(t, "hibase", kC4);
            in.fineHi = Field(t, "hifine", 0);
            in.rangeHi = Field(t, "rhi", 127);
            s.instruments.push_back(in);
        }
        else if (k == "track" && t.size() >= 2)
        {
            s.tracks.emplace_back();
            tr = &s.tracks.back();
            tr->name = t[1];
            tr->instrument = Field(t, "inst", 0);
            tr->volume = Field(t, "vol", 100);
            tr->pan = Field(t, "pan", 64);
            tr->mute = Field(t, "mute", 0) != 0;
            tr->solo = Field(t, "solo", 0) != 0;
        }
        else if (k == "end")
            tr = nullptr;
        else if (tr)
        {
            int type = -1;
            for (int i = 0; i < CMD_COUNT; i++)
                if (k == kCmdKeys[i])
                    type = i;
            if (type < 0)
            {
                if (err)
                    *err = "line " + std::to_string(ln) + ": unknown command " + k;
                return false;
            }
            Cmd c;
            c.type = type;
            switch (type)
            {
                case CMD_NOTE:
                    for (int i = 0; i < kMaxChord; i++)
                        c.pitch[i] = (t.size() > (size_t)i + 1) ? atoi(t[i + 1].c_str()) : -1;
                    c.length = Field(t, "len", kTicksPerBeat);
                    c.velocity = Field(t, "vel", 100);
                    c.hold = Field(t, "hold", 90);
                    for (size_t q = 0; q + 4 < t.size(); q++)
                        if (t[q] == "ring")
                            for (int r = 0; r < kMaxChord; r++)
                                c.ring[r] = std::max(0, atoi(t[q + 1 + r].c_str()));
                    break;
                case CMD_REST:
                    c.length = Field(t, "len", kTicksPerBeat);
                    break;
                case CMD_VIBRATO:
                    c.value = t.size() > 1 ? atoi(t[1].c_str()) : 0;
                    c.value2 = t.size() > 2 ? atoi(t[2].c_str()) : 0;
                    break;
                case CMD_LOOP_END:
                    break;
                default:
                    c.value = t.size() > 1 ? atoi(t[1].c_str()) : 0;
                    break;
            }
            tr->cmds.push_back(c);
        }
    }
    if (version < 2)
    {
        // the first songs counted notes from A0 = 0 (C4 = 39): to MIDI numbers
        auto up = [](int& p) {
            if (p >= 0)
                p = std::min(kMaxPitch, p + 21);
        };
        for (Instrument& in : s.instruments)
        {
            up(in.baseNote), up(in.baseLo), up(in.baseHi);
            if (!in.sampleLo.empty())
                up(in.rangeLo);
            if (!in.sampleHi.empty())
                up(in.rangeHi);
        }
        for (Track& tr2 : s.tracks)
            for (Cmd& c : tr2.cmds)
                if (c.type == CMD_NOTE)
                    for (int& p : c.pitch)
                        up(p);
    }
    song = s;
    return true;
}

/* ---- time line --------------------------------------------------------------- */

static bool IsTimed(int type) { return type == CMD_NOTE || type == CMD_REST; }

static int NotePitchCount(const Cmd& c)
{
    int n = 0;
    for (int i = 0; i < kMaxChord; i++)
        n += c.pitch[i] >= 0;
    return n;
}

bool HasRing(const Cmd& c)
{
    if (c.type != CMD_NOTE)
        return false;
    for (int i = 0; i < kMaxChord; i++)
        if (c.pitch[i] >= 0 && c.ring[i] > 0)
            return true;
    return false;
}

std::vector<Event> Expand(const Track& track, std::string* err)
{
    std::vector<Event> out;
    int tick = 0;
    // run the commands from..to (exclusive), unrolling loops
    struct Frame
    {
        int start, count;
    };
    std::vector<Frame> stack;
    const int kMaxEvents = 200000;
    size_t i = 0;
    while (i < track.cmds.size())
    {
        const Cmd& c = track.cmds[i];
        if (c.type == CMD_LOOP_START)
        {
            stack.push_back({(int)i + 1, std::max(1, c.value) - 1});
            i++;
            continue;
        }
        if (c.type == CMD_LOOP_END)
        {
            if (!stack.empty())
            {
                if (stack.back().count > 0)
                {
                    stack.back().count--;
                    i = (size_t)stack.back().start;
                    continue;
                }
                stack.pop_back();
            }
            i++;
            continue;
        }
        Event e;
        e.tick = tick;
        e.cmd = (int)i;
        e.c = c;
        e.length = IsTimed(c.type) ? std::max(1, c.length) : 0;
        if (c.type == CMD_NOTE && NotePitchCount(c) == 0)
            e.c.type = CMD_REST; // a note without pitches is a rest
        tick += e.length;
        out.push_back(e);
        if ((int)out.size() > kMaxEvents)
        {
            if (err)
                *err = "too long (loops?)";
            break;
        }
        i++;
    }
    return out;
}

int TrackLength(const Track& track)
{
    std::vector<Event> ev = Expand(track);
    return ev.empty() ? 0 : ev.back().tick + ev.back().length;
}

int SongLength(const Song& song)
{
    int len = 0;
    for (const Track& t : song.tracks)
        len = std::max(len, TrackLength(t));
    return len;
}

/* ---- zones ------------------------------------------------------------------------ */

std::vector<Zone> ZonesOf(const Instrument& in)
{
    if (!in.zones.empty())
        return in.zones;
    // normal / low / high: below rangeLo the low sample, above rangeHi the high one
    std::vector<Zone> z;
    int lo = in.sampleLo.empty() ? 0 : Clamp(in.rangeLo, 0, 128);
    int hi = in.sampleHi.empty() ? 127 : Clamp(in.rangeHi, lo - 1, 127);
    if (!in.sampleLo.empty() && lo > 0)
        z.push_back({in.sampleLo, 0, lo - 1, in.baseLo, in.fineLo});
    if (hi >= lo)
        z.push_back({in.sample, lo, hi, in.baseNote, in.fine});
    if (!in.sampleHi.empty() && hi < 127)
        z.push_back({in.sampleHi, hi + 1, 127, in.baseHi, in.fineHi});
    return z;
}

std::string SampleForNote(const Instrument& in, int pitch, int* base, int* fine)
{
    // as the engine: the zone with the note, else the nearest
    std::vector<Zone> zs = ZonesOf(in);
    const Zone* best = nullptr;
    int bestDist = 1000;
    for (const Zone& z : zs)
    {
        int d = pitch < z.lo ? z.lo - pitch : (pitch > z.hi ? pitch - z.hi : 0);
        if (d < bestDist)
            bestDist = d, best = &z;
    }
    if (!best)
        return in.sample;
    if (base)
        *base = best->base;
    if (fine)
        *fine = best->fine;
    return best->sample;
}

/* ---- the .nseq ---------------------------------------------------------------------- */

enum
{
    EV_NOTE,
    EV_INSTRUMENT,
    EV_VOLUME,
    EV_PAN,
    EV_BEND,
    EV_VIBRATO,
};

struct OutEvent
{
    int tick, type, a, b, len;
};

static bool PutInstruments(std::vector<uint8_t>& o, const std::vector<Instrument>& ins, std::string* err)
{
    for (const Instrument& in : ins)
    {
        std::vector<Zone> zs = ZonesOf(in);
        if (zs.empty() || (in.sample.empty() && in.zones.empty()))
        {
            if (err)
                *err = "instrument \"" + in.name + "\" has no sample";
            return false;
        }
        if (zs.size() > 255)
        {
            if (err)
                *err = "instrument \"" + in.name + "\" has too many zones (255 at most)";
            return false;
        }
        for (const Zone& z : zs)
        {
            WavInfo wi = ReadWavInfo(SamplePath(z.sample));
            if (!wi.ok)
            {
                if (err)
                    *err = "instrument \"" + in.name + "\": " + z.sample + ": " + wi.error;
                return false;
            }
            if (z.sample.size() > 255)
            {
                if (err)
                    *err = z.sample + ": the path is too long";
                return false;
            }
        }
        Put16(o, Clamp(in.attackMs, 0, 65535));
        Put16(o, Clamp(in.decayMs, 0, 65535));
        Put16(o, Clamp(in.releaseMs, 0, 65535));
        o.push_back((uint8_t)Clamp(in.sustain, 0, 100));
        o.push_back(in.fullSample ? 1 : 0);
        o.push_back((uint8_t)zs.size());
        o.push_back(0), o.push_back(0), o.push_back(0);
        for (const Zone& z : zs)
        {
            o.push_back((uint8_t)Clamp(z.lo, 0, 127));
            o.push_back((uint8_t)Clamp(z.hi, 0, 127));
            o.push_back((uint8_t)Clamp(z.base, 0, 127));
            o.push_back(0);
            Put16(o, Clamp(z.fine, -32768, 32767) & 0xFFFF);
            PutStr(o, z.sample);
        }
    }
    return true;
}

/* the song's instruments, and the audition one */
static std::vector<Instrument> AllInstruments(const Song& song, const std::string& auditionSample)
{
    std::vector<Instrument> ins = song.instruments;
    if (!auditionSample.empty())
    {
        Instrument a;
        a.name = "audition";
        a.sample = auditionSample;
        a.fullSample = true;
        a.releaseMs = 60;
        WavInfo wi = ReadWavInfo(SamplePath(auditionSample));
        if (wi.ok && wi.baseNote >= 0)
            a.baseNote = wi.baseNote;
        ins.push_back(a);
    }
    return ins;
}

static void PutHeader(std::vector<uint8_t>& o, int tempo, int volume, bool loop, int length, int insts, int tracks,
                      const std::vector<std::pair<int, int>>& tempos)
{
    PutTag(o, "NSQ1");
    Put16(o, Clamp(tempo, 1, 999));
    o.push_back((uint8_t)Clamp(volume, 0, 127));
    o.push_back(loop ? 1 : 0);
    Put32(o, (uint32_t)std::max(0, length));
    Put16(o, insts);
    Put16(o, tracks);
    Put16(o, (int)tempos.size());
    Put16(o, 0);
    for (auto& t : tempos)
    {
        Put32(o, (uint32_t)t.first);
        Put16(o, Clamp(t.second, 1, 999));
        Put16(o, 0);
    }
}

bool BuildInstruments(const Song& song, const std::string& auditionSample, std::vector<uint8_t>& out, std::string* err)
{
    std::vector<Instrument> ins = AllInstruments(song, auditionSample);
    if (ins.empty())
    {
        if (err)
            *err = "add an instrument first";
        return false;
    }
    std::vector<uint8_t> o;
    PutHeader(o, song.tempo, 127, false, 0, (int)ins.size(), 0, {});
    if (!PutInstruments(o, ins, err))
        return false;
    out = o;
    return true;
}

bool BuildSeq(const Song& song, int startTick, const std::string& auditionSample, std::vector<uint8_t>& out,
              std::string* err)
{
    if (song.tracks.size() > (size_t)kMaxTracks)
    {
        if (err)
            *err = "16 tracks at most";
        return false;
    }
    std::vector<Instrument> ins = AllInstruments(song, auditionSample);
    if (song.instruments.empty())
    {
        if (err)
            *err = "add an instrument first";
        return false;
    }
    startTick = std::max(0, startTick);

    struct T
    {
        int inst, volume, pan, transpose = 0, bend = 0, vibDepth = 0, vibRate = 0;
        std::vector<OutEvent> ev;
        int length = 0; // where its steps end
    };
    std::vector<T> tracks(song.tracks.size());
    int tempo = song.tempo, tempoTick = -1;
    std::vector<std::pair<int, int>> tempos; // (tick from start, bpm)
    int songLen = 0, ringEnd = 0;

    for (size_t ti = 0; ti < song.tracks.size(); ti++)
    {
        const Track& tr = song.tracks[ti];
        T& t = tracks[ti];
        t.inst = tr.instrument;
        t.volume = tr.volume;
        t.pan = tr.pan;
        std::string e2;
        std::vector<Event> all = Expand(tr, &e2);
        if (!e2.empty())
        {
            if (err)
                *err = "track \"" + tr.name + "\": " + e2;
            return false;
        }
        bool started = false;
        for (Event e : all)
        {
            const Cmd& c = e.c;
            if (c.type == CMD_INSTRUMENT && (c.value < 0 || c.value >= (int)song.instruments.size()))
            {
                if (err)
                    *err = "track \"" + tr.name + "\" uses instrument " + std::to_string(c.value) + ", which is not there";
                return false;
            }
            bool before = e.tick < startTick && (e.tick + e.length <= startTick || e.length == 0);
            if (before)
            {
                // before the start: only what it leaves set
                switch (c.type)
                {
                    case CMD_INSTRUMENT: t.inst = c.value; break;
                    case CMD_VOLUME: t.volume = c.value; break;
                    case CMD_PAN: t.pan = c.value; break;
                    case CMD_TRANSPOSE: t.transpose = c.value; break;
                    case CMD_VIBRATO: t.vibDepth = c.value, t.vibRate = c.value2; break;
                    case CMD_BEND: t.bend = c.value; break;
                    case CMD_TEMPO:
                        if (e.tick >= tempoTick)
                            tempo = c.value, tempoTick = e.tick;
                        break;
                    default: break;
                }
                continue;
            }
            if (!started)
            {
                // what was set before the start, at the start
                started = true;
                if (t.bend)
                    t.ev.push_back({0, EV_BEND, Clamp(t.bend, -127, 127) & 0xFF, 0, 0});
                if (t.vibDepth)
                    t.ev.push_back({0, EV_VIBRATO, Clamp(t.vibDepth, 0, 255), Clamp(t.vibRate, 0, 255), 0});
            }
            if (e.tick < startTick) // a note / rest going over the start: what is left of it
            {
                int cut = startTick - e.tick;
                e.length -= cut;
                e.c.length = e.length;
                for (int r = 0; r < kMaxChord; r++)
                    if (e.c.ring[r] > 0)
                        e.c.ring[r] = std::max(1, e.c.ring[r] - cut);
                e.tick = startTick;
            }
            int at = e.tick - startTick;
            switch (c.type)
            {
                case CMD_NOTE:
                    for (int r = 0; r < kMaxChord; r++)
                    {
                        if (e.c.pitch[r] < 0)
                            continue;
                        int p = e.c.pitch[r] + t.transpose;
                        if (p < 0 || p > 127)
                            continue;
                        int held = e.c.ring[r] > 0 ? e.c.ring[r] : std::max(1, e.length * Clamp(c.hold, 1, 100) / 100);
                        t.ev.push_back({at, EV_NOTE, p, Clamp(c.velocity, 0, 127), held});
                        ringEnd = std::max(ringEnd, at + held);
                    }
                    break;
                case CMD_INSTRUMENT: t.ev.push_back({at, EV_INSTRUMENT, c.value, 0, 0}); break;
                case CMD_VOLUME: t.ev.push_back({at, EV_VOLUME, Clamp(c.value, 0, 127), 0, 0}); break;
                case CMD_PAN: t.ev.push_back({at, EV_PAN, Clamp(c.value, 0, 127), 0, 0}); break;
                case CMD_BEND: t.ev.push_back({at, EV_BEND, Clamp(c.value, -127, 127) & 0xFF, 0, 0}); break;
                case CMD_VIBRATO:
                    t.ev.push_back({at, EV_VIBRATO, Clamp(c.value, 0, 255), Clamp(c.value2, 0, 255), 0});
                    break;
                case CMD_TRANSPOSE: t.transpose = c.value; break;
                case CMD_TEMPO: tempos.push_back({at, c.value}); break;
                default: break;
            }
            t.length = std::max(t.length, at + e.length);
        }
        songLen = std::max(songLen, t.length);
        if (t.inst < 0 || t.inst >= (int)song.instruments.size())
        {
            if (err)
                *err = "track \"" + tr.name + "\" uses instrument " + std::to_string(t.inst) + ", which is not there";
            return false;
        }
    }
    if (songLen <= 0)
    {
        if (err)
            *err = startTick > 0 ? "nothing after this point" : "nothing to play: add a note";
        return false;
    }
    std::stable_sort(tempos.begin(), tempos.end());

    // a song that loops starts again where its steps end (notes ringing on go
    // on over the start); one that does not ends when its last note is let go
    int length = song.loop ? songLen : std::max(songLen, ringEnd);
    std::vector<uint8_t> o;
    PutHeader(o, tempo, song.volume, song.loop, length, (int)ins.size(), (int)tracks.size(), tempos);
    if (!PutInstruments(o, ins, err))
        return false;
    for (T& t : tracks)
    {
        std::stable_sort(t.ev.begin(), t.ev.end(), [](const OutEvent& a, const OutEvent& b) { return a.tick < b.tick; });
        o.push_back((uint8_t)Clamp(t.inst, 0, 255));
        o.push_back((uint8_t)Clamp(t.volume, 0, 127));
        o.push_back((uint8_t)Clamp(t.pan, 0, 127));
        o.push_back(0);
        Put32(o, (uint32_t)t.ev.size());
        for (const OutEvent& e : t.ev)
        {
            Put32(o, (uint32_t)e.tick);
            o.push_back((uint8_t)e.type);
            o.push_back((uint8_t)e.a);
            o.push_back((uint8_t)e.b);
            o.push_back(0);
            Put32(o, (uint32_t)std::max(0, e.len));
        }
    }
    out = o;
    return true;
}

static std::string sAssetRoot = "assets";

/* ---- soundfonts (.sf2) ---------------------------------------------------------------- */

namespace
{
struct Sf2Gen
{
    int oper;
    uint16_t amount;
};
struct Sf2Phdr
{
    std::string name;
    int preset, bank, bag;
};
struct Sf2Inst
{
    std::string name;
    int bag;
};
struct Sf2Shdr
{
    std::string name;
    uint32_t start, end, loopStart, loopEnd, rate;
    int pitch, correction, type;
};
struct Sf2File
{
    std::string path;
    std::vector<uint8_t> bytes;
    const uint8_t* smpl = nullptr;
    uint32_t smplBytes = 0;
    std::vector<Sf2Phdr> phdr;
    std::vector<int> pbag, ibag; // first generator of each zone
    std::vector<Sf2Gen> pgen, igen;
    std::vector<Sf2Inst> inst;
    std::vector<Sf2Shdr> shdr;
};

std::string Sf2Name(const uint8_t* p)
{
    std::string s;
    for (int i = 0; i < 20 && p[i]; i++)
        s += (char)p[i];
    while (!s.empty() && s.back() == ' ')
        s.pop_back();
    return s;
}

/* the last font read (they can be big: read once) */
Sf2File sSf2;

bool LoadSf2(const std::string& path, std::string* err)
{
    if (sSf2.path == path && !sSf2.phdr.empty())
        return true;
    sSf2 = Sf2File();
    Sf2File& f = sSf2;
    if (!ReadFile(path, f.bytes))
    {
        if (err)
            *err = "cannot read " + path;
        return false;
    }
    const std::vector<uint8_t>& d = f.bytes;
    if (d.size() < 12 || memcmp(d.data(), "RIFF", 4) != 0 || memcmp(d.data() + 8, "sfbk", 4) != 0)
    {
        if (err)
            *err = "not a SoundFont 2 file (.sf2)";
        return false;
    }
    const uint8_t *phdr = nullptr, *pbag = nullptr, *pgen = nullptr, *inst = nullptr, *ibag = nullptr,
                  *igen = nullptr, *shdr = nullptr;
    uint32_t nPhdr = 0, nPbag = 0, nPgen = 0, nInst = 0, nIbag = 0, nIgen = 0, nShdr = 0;
    size_t pos = 12;
    while (pos + 8 <= d.size())
    {
        uint32_t size = LE32(&d[pos + 4]);
        size_t body = pos + 8;
        size_t end = std::min(d.size(), body + size);
        if (memcmp(&d[pos], "LIST", 4) == 0 && body + 4 <= end)
        {
            for (size_t q = body + 4; q + 8 <= end;)
            {
                uint32_t sz = LE32(&d[q + 4]);
                const uint8_t* c = &d[q + 8];
                uint32_t avail = (uint32_t)std::min<size_t>(sz, end - q - 8);
                if (!memcmp(&d[q], "smpl", 4))
                    f.smpl = c, f.smplBytes = avail;
                else if (!memcmp(&d[q], "phdr", 4))
                    phdr = c, nPhdr = avail / 38;
                else if (!memcmp(&d[q], "pbag", 4))
                    pbag = c, nPbag = avail / 4;
                else if (!memcmp(&d[q], "pgen", 4))
                    pgen = c, nPgen = avail / 4;
                else if (!memcmp(&d[q], "inst", 4))
                    inst = c, nInst = avail / 22;
                else if (!memcmp(&d[q], "ibag", 4))
                    ibag = c, nIbag = avail / 4;
                else if (!memcmp(&d[q], "igen", 4))
                    igen = c, nIgen = avail / 4;
                else if (!memcmp(&d[q], "shdr", 4))
                    shdr = c, nShdr = avail / 46;
                q += 8 + (size_t)sz + (sz & 1);
            }
        }
        pos = body + (size_t)size + (size & 1);
    }
    if (!phdr || !pbag || !pgen || !inst || !ibag || !igen || !shdr || !f.smpl || nPhdr < 2 || nInst < 2)
    {
        if (err)
            *err = "the soundfont is missing parts (or is a .sf3, which is not read)";
        f.path.clear();
        return false;
    }
    for (uint32_t i = 0; i < nPhdr; i++)
    {
        const uint8_t* p = phdr + i * 38;
        f.phdr.push_back({Sf2Name(p), LE16(p + 20), LE16(p + 22), LE16(p + 24)});
    }
    for (uint32_t i = 0; i < nPbag; i++)
        f.pbag.push_back(LE16(pbag + i * 4));
    for (uint32_t i = 0; i < nPgen; i++)
        f.pgen.push_back({LE16(pgen + i * 4), LE16(pgen + i * 4 + 2)});
    for (uint32_t i = 0; i < nInst; i++)
        f.inst.push_back({Sf2Name(inst + i * 22), LE16(inst + i * 22 + 20)});
    for (uint32_t i = 0; i < nIbag; i++)
        f.ibag.push_back(LE16(ibag + i * 4));
    for (uint32_t i = 0; i < nIgen; i++)
        f.igen.push_back({LE16(igen + i * 4), LE16(igen + i * 4 + 2)});
    for (uint32_t i = 0; i < nShdr; i++)
    {
        const uint8_t* p = shdr + i * 46;
        f.shdr.push_back({Sf2Name(p), LE32(p + 20), LE32(p + 24), LE32(p + 28), LE32(p + 32), LE32(p + 36), p[40],
                          (int8_t)p[41], LE16(p + 44)});
    }
    f.path = path;
    return true;
}

enum
{
    G_START = 0, G_END = 1, G_LOOP_START = 2, G_LOOP_END = 3, G_START_COARSE = 4, G_END_COARSE = 12,
    G_ATTACK = 34, G_HOLD = 35, G_DECAY = 36, G_SUSTAIN = 37, G_RELEASE = 38, G_INSTRUMENT = 41,
    G_KEYRANGE = 43, G_VELRANGE = 44, G_LOOP_START_COARSE = 45, G_LOOP_END_COARSE = 50, G_COARSE = 51,
    G_FINE = 52, G_SAMPLE = 53, G_MODES = 54, G_ROOT = 58, G_COUNT = 61
};

/* the generators of a zone, over its global zone's */
struct Gens
{
    bool set[G_COUNT] = {};
    uint16_t v[G_COUNT] = {};
    void Apply(const std::vector<Sf2Gen>& g, int from, int to)
    {
        for (int i = from; i < to && i < (int)g.size(); i++)
            if (g[i].oper >= 0 && g[i].oper < G_COUNT)
                set[g[i].oper] = true, v[g[i].oper] = g[i].amount;
    }
    int S(int op, int def) const { return set[op] ? (int16_t)v[op] : def; }
    int Lo(int op) const { return set[op] ? (v[op] & 0xFF) : 0; }
    int Hi(int op) const { return set[op] ? (v[op] >> 8) : 127; }
};

int TimecentsMs(int tc)
{
    if (tc <= -12000)
        return 0;
    double ms = 1000.0 * pow(2.0, tc / 1200.0);
    return (int)std::min(60000.0, ms + 0.5);
}

std::string SafeFile(const std::string& in)
{
    std::string o;
    for (char c : in)
    {
        if (isalnum((unsigned char)c) || c == '_' || c == '-')
            o += (char)tolower((unsigned char)c);
        else if (c == ' ' || c == '.')
            o += '_';
    }
    return o.empty() ? "sample" : o.substr(0, 40);
}
} // namespace

bool ReadSf2Presets(const std::string& path, std::vector<Sf2Preset>& out, std::string* err)
{
    out.clear();
    if (!LoadSf2(path, err))
        return false;
    for (size_t i = 0; i + 1 < sSf2.phdr.size(); i++) // the last one ends the list
        out.push_back({sSf2.phdr[i].bank, sSf2.phdr[i].preset, sSf2.phdr[i].name, (int)i});
    std::stable_sort(out.begin(), out.end(), [](const Sf2Preset& a, const Sf2Preset& b) {
        return a.bank != b.bank ? a.bank < b.bank : a.program < b.program;
    });
    return true;
}

bool ImportSf2Preset(const std::string& path, int index, const std::string& folder, Instrument& out, std::string* err)
{
    if (!LoadSf2(path, err))
        return false;
    const Sf2File& f = sSf2;
    if (index < 0 || index + 1 >= (int)f.phdr.size())
    {
        if (err)
            *err = "no such preset";
        return false;
    }
    std::string dir = SamplePath(folder);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);

    Instrument in;
    in.name = f.phdr[index].name;
    in.sample.clear();
    bool envSet = false;
    std::map<int, std::string> written; // sample header -> its wav

    // the preset's zones: each names an instrument and the keys it plays
    int pb0 = f.phdr[index].bag, pb1 = f.phdr[index + 1].bag;
    Gens pglobal;
    for (int pb = pb0; pb < pb1 && pb + 1 < (int)f.pbag.size(); pb++)
    {
        Gens pg = pglobal;
        pg.Apply(f.pgen, f.pbag[pb], f.pbag[pb + 1]);
        if (!pg.set[G_INSTRUMENT])
        {
            if (pb == pb0)
                pglobal = pg; // the global zone
            continue;
        }
        int ii = pg.v[G_INSTRUMENT];
        if (ii + 1 >= (int)f.inst.size())
            continue;
        int ib0 = f.inst[ii].bag, ib1 = f.inst[ii + 1].bag;
        Gens iglobal;
        for (int ib = ib0; ib < ib1 && ib + 1 < (int)f.ibag.size(); ib++)
        {
            Gens g = iglobal;
            g.Apply(f.igen, f.ibag[ib], f.ibag[ib + 1]);
            if (!g.set[G_SAMPLE])
            {
                if (ib == ib0)
                    iglobal = g;
                continue;
            }
            // one velocity layer (the one a normal note plays), left / mono samples
            if (g.set[G_VELRANGE] && (100 < g.Lo(G_VELRANGE) || 100 > g.Hi(G_VELRANGE)))
                continue;
            int si = g.v[G_SAMPLE];
            if (si >= (int)f.shdr.size())
                continue;
            const Sf2Shdr& sh = f.shdr[si];
            if ((sh.type & 0x8000) || (sh.type & 2)) // in ROM / the right side of a stereo pair
                continue;
            Zone z;
            z.lo = std::max(g.Lo(G_KEYRANGE), pg.Lo(G_KEYRANGE));
            z.hi = std::min(g.Hi(G_KEYRANGE), pg.Hi(G_KEYRANGE));
            if (z.lo > z.hi)
                continue;
            int root = g.S(G_ROOT, -1);
            z.base = root >= 0 && root <= 127 ? root : (sh.pitch <= 127 ? sh.pitch : 60);
            z.fine = sh.correction + g.S(G_FINE, 0) + pg.S(G_FINE, 0) + 100 * (g.S(G_COARSE, 0) + pg.S(G_COARSE, 0));

            auto wit = written.find(si);
            if (wit == written.end())
            {
                int64_t start = (int64_t)sh.start + g.S(G_START, 0) + 32768LL * g.S(G_START_COARSE, 0);
                int64_t end = (int64_t)sh.end + g.S(G_END, 0) + 32768LL * g.S(G_END_COARSE, 0);
                int64_t ls = (int64_t)sh.loopStart + g.S(G_LOOP_START, 0) + 32768LL * g.S(G_LOOP_START_COARSE, 0);
                int64_t le = (int64_t)sh.loopEnd + g.S(G_LOOP_END, 0) + 32768LL * g.S(G_LOOP_END_COARSE, 0);
                int64_t total = f.smplBytes / 2;
                start = std::max<int64_t>(0, std::min(start, total));
                end = std::max(start, std::min(end, total));
                if (end - start < 2)
                    continue;
                std::vector<int16_t> pcm((size_t)(end - start));
                for (int64_t k = start; k < end; k++)
                    pcm[(size_t)(k - start)] = (int16_t)LE16(f.smpl + k * 2);
                int mode = g.S(G_MODES, 0) & 3;
                int loopS = -1, loopE = 0;
                if ((mode == 1 || mode == 3) && le > ls && ls >= start && le <= end)
                    loopS = (int)(ls - start), loopE = (int)(le - start);
                std::string file = SafeFile(sh.name);
                std::string rel = folder + "/" + file + ".wav";
                for (auto& w : written) // two samples with one name
                    if (w.second == rel)
                        rel = folder + "/" + file + "_" + std::to_string(si) + ".wav";
                if (!WriteWav16(SamplePath(rel), pcm, (int)sh.rate, loopS, loopE, z.base, err))
                    return false;
                wit = written.emplace(si, rel).first;
            }
            z.sample = wit->second;
            in.zones.push_back(z);

            if (!envSet) // the first zone's envelope for the whole instrument
            {
                envSet = true;
                in.attackMs = TimecentsMs(g.S(G_ATTACK, -12000)) + TimecentsMs(g.S(G_HOLD, -12000));
                in.decayMs = TimecentsMs(g.S(G_DECAY, -12000));
                int cb = Clamp(g.S(G_SUSTAIN, 0), 0, 1440);
                in.sustain = (int)lrint(100.0 * pow(10.0, -cb / 200.0));
                if (in.decayMs == 0)
                    in.sustain = std::max(in.sustain, 1);
                in.releaseMs = std::max(10, TimecentsMs(g.S(G_RELEASE, -12000)));
            }
        }
    }
    if (in.zones.empty())
    {
        if (err)
            *err = "\"" + in.name + "\" has no samples this player can use";
        return false;
    }
    std::stable_sort(in.zones.begin(), in.zones.end(), [](const Zone& a, const Zone& b) { return a.lo < b.lo; });
    in.sample = in.zones[0].sample;
    in.baseNote = in.zones[0].base;
    out = in;
    return true;
}

/* ---- MIDI import ------------------------------------------------------------------ */

namespace
{
struct MidiNote
{
    int on, off; // MIDI ticks
    int chan, key, vel;
};
struct MidiCtrl
{
    int tick;
    int type; // CMD_VOLUME, CMD_PAN, CMD_BEND
    int value;
};

uint32_t BE32(const uint8_t* p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
uint16_t BE16(const uint8_t* p) { return (uint16_t)((p[0] << 8) | p[1]); }

bool ReadVarLen(const uint8_t* d, size_t end, size_t& i, uint32_t& v)
{
    v = 0;
    for (int n = 0; n < 4; n++)
    {
        if (i >= end)
            return false;
        uint8_t b = d[i++];
        v = (v << 7) | (b & 0x7F);
        if (!(b & 0x80))
            return true;
    }
    return false;
}
} // namespace

bool ImportMidi(const std::string& path, Track& track, int* tempo, std::string* report, std::string* err, int transpose)
{
    std::vector<uint8_t> d;
    if (!ReadFile(path, d))
    {
        if (err)
            *err = "cannot read " + path;
        return false;
    }
    if (d.size() < 14 || memcmp(d.data(), "MThd", 4) != 0)
    {
        if (err)
            *err = "not a MIDI file";
        return false;
    }
    uint32_t hlen = BE32(&d[4]);
    int ntracks = BE16(&d[10]);
    int division = BE16(&d[12]);
    if (division & 0x8000)
    {
        if (err)
            *err = "SMPTE time in the MIDI file: export it with beats (PPQ)";
        return false;
    }
    int ppq = std::max(1, division);
    if (tempo)
        *tempo = 0;

    std::vector<MidiNote> notes;
    std::vector<MidiCtrl> ctrls;
    int firstTempoTick = -1;

    size_t pos = 8 + hlen;
    for (int tr = 0; tr < ntracks && pos + 8 <= d.size(); tr++)
    {
        if (memcmp(&d[pos], "MTrk", 4) != 0)
        {
            pos += 8 + BE32(&d[pos + 4]); // an unknown chunk
            tr--;
            continue;
        }
        size_t end = std::min(d.size(), pos + 8 + BE32(&d[pos + 4]));
        size_t i = pos + 8;
        pos = end;
        uint32_t tick = 0;
        uint8_t status = 0;
        // per channel: notes sounding (key -> index), held by the pedal
        std::vector<int> open[16];
        for (auto& o : open)
            o.assign(128, -1);
        bool pedal[16] = {};
        std::vector<int> held[16]; // notes let go while the pedal was down

        auto endNote = [&](int ch, int key, int at) {
            int n = open[ch][key];
            if (n >= 0)
            {
                notes[n].off = at;
                open[ch][key] = -1;
            }
        };
        while (i < end)
        {
            uint32_t delta;
            if (!ReadVarLen(d.data(), end, i, delta))
                break;
            tick += delta;
            if (i >= end)
                break;
            uint8_t b = d[i];
            if (b & 0x80)
            {
                status = b;
                i++;
            }
            if (status == 0xFF) // meta
            {
                if (i >= end)
                    break;
                uint8_t type = d[i++];
                uint32_t len;
                if (!ReadVarLen(d.data(), end, i, len) || i + len > end)
                    break;
                if (type == 0x51 && len == 3 && (firstTempoTick < 0 || (int)tick < firstTempoTick))
                {
                    uint32_t us = (d[i] << 16) | (d[i + 1] << 8) | d[i + 2];
                    if (us && tempo)
                        *tempo = (int)lrintf(60000000.0f / us);
                    firstTempoTick = (int)tick;
                }
                i += len;
                if (type == 0x2F)
                    break;
                status = 0; // meta and sysex end running status
                continue;
            }
            if (status == 0xF0 || status == 0xF7) // sysex
            {
                uint32_t len;
                if (!ReadVarLen(d.data(), end, i, len))
                    break;
                i += len;
                status = 0;
                continue;
            }
            int hi = status & 0xF0, ch = status & 0x0F;
            int nargs = (hi == 0xC0 || hi == 0xD0) ? 1 : 2;
            if (hi < 0x80 || i + nargs > end)
                break; // no status: broken file
            int a = d[i], c2 = nargs > 1 ? d[i + 1] : 0;
            i += nargs;
            if (hi == 0x90 && c2 > 0)
            {
                endNote(ch, a, (int)tick); // the same key again: the old one stops
                open[ch][a] = (int)notes.size();
                notes.push_back({(int)tick, -1, ch, a, c2});
            }
            else if (hi == 0x80 || hi == 0x90)
            {
                if (pedal[ch] && open[ch][a] >= 0)
                {
                    held[ch].push_back(open[ch][a]);
                    open[ch][a] = -1;
                }
                else
                    endNote(ch, a, (int)tick);
            }
            else if (hi == 0xB0)
            {
                if (a == 64)
                {
                    bool down = c2 >= 64;
                    if (pedal[ch] && !down)
                    {
                        for (int n : held[ch])
                            if (notes[n].off < 0)
                                notes[n].off = (int)tick;
                        held[ch].clear();
                    }
                    pedal[ch] = down;
                }
                else if (a == 7)
                    ctrls.push_back({(int)tick, CMD_VOLUME, c2});
                else if (a == 10)
                    ctrls.push_back({(int)tick, CMD_PAN, c2});
            }
            else if (hi == 0xE0)
            {
                int v = ((c2 << 7) | a) - 8192;
                ctrls.push_back({(int)tick, CMD_BEND, Clamp((int)lrintf(v * 127.0f / 8192.0f), -127, 127)});
            }
        }
        // what never ended: at the end of the track
        for (int ch = 0; ch < 16; ch++)
        {
            for (int key = 0; key < 128; key++)
                endNote(ch, key, (int)tick);
            for (int n : held[ch])
                if (notes[n].off < 0)
                    notes[n].off = (int)tick;
        }
    }
    if (notes.empty())
    {
        if (err)
            *err = "no notes in the MIDI file";
        return false;
    }

    // MIDI ticks -> ours (48 a beat)
    auto Q = [&](int t) { return (int)lrint((double)t * kTicksPerBeat / ppq); };
    struct N
    {
        int tick, len, pitch, vel;
    };
    std::vector<N> ns;
    int outOfRange = 0;
    for (const MidiNote& m : notes)
    {
        int p = m.key + transpose; // MIDI 60 = C4 (Ableton's "C3")
        if (p < 0 || p > kMaxPitch)
        {
            outOfRange++;
            continue;
        }
        int on = Q(m.on);
        int len = std::max(1, Q(std::max(m.off, m.on)) - on);
        ns.push_back({on, len, p, m.vel});
    }
    std::stable_sort(ns.begin(), ns.end(), [](const N& a, const N& b) {
        return a.tick != b.tick ? a.tick < b.tick : a.pitch < b.pitch;
    });

    // Any number may sound at once; a step starts at most 4 together (the
    // highest are left out).
    int dropped = 0;
    std::vector<N> kept;
    for (size_t i = 0; i < ns.size(); i++)
    {
        int together = 0;
        for (size_t k = kept.size(); k-- > 0 && kept[k].tick == ns[i].tick;)
            together++;
        if (together >= kMaxChord)
        {
            dropped++;
            continue;
        }
        kept.push_back(ns[i]);
    }

    // controllers: on our grid, the last at a tick wins, no repeats
    std::stable_sort(ctrls.begin(), ctrls.end(), [](const MidiCtrl& a, const MidiCtrl& b) { return a.tick < b.tick; });
    std::vector<MidiCtrl> cs;
    int lastVal[CMD_COUNT];
    for (int& v : lastVal)
        v = -1000;
    for (MidiCtrl c : ctrls)
    {
        c.tick = Q(c.tick);
        bool replaced = false;
        for (int k = (int)cs.size() - 1; k >= 0 && cs[k].tick == c.tick; k--)
            if (cs[k].type == c.type)
            {
                cs[k].value = c.value;
                replaced = true;
                break;
            }
        if (!replaced)
            cs.push_back(c);
    }
    std::vector<MidiCtrl> cs2;
    for (const MidiCtrl& c : cs)
    {
        if (lastVal[c.type] == c.value)
            continue;
        // the value at this tick, after any later one at the same tick replaced it
        lastVal[c.type] = c.value;
        cs2.push_back(c);
    }

    // the step list: one stop at each tick where notes start or a controller changes
    std::vector<int> stops;
    for (const N& n : kept)
        stops.push_back(n.tick);
    for (const MidiCtrl& c : cs2)
        stops.push_back(c.tick);
    std::sort(stops.begin(), stops.end());
    stops.erase(std::unique(stops.begin(), stops.end()), stops.end());

    std::vector<Cmd> cmds;
    int lastTimed = -1, lastStart = 0, endTick = 0;
    size_t ni = 0, ci = 0;
    int chords = 0;
    for (int at : stops)
    {
        if (lastTimed >= 0)
            cmds[lastTimed].length = std::max(1, at - lastStart);
        else if (at > 0)
        {
            Cmd r;
            r.type = CMD_REST;
            r.length = at;
            cmds.push_back(r);
        }
        for (; ci < cs2.size() && cs2[ci].tick == at; ci++)
        {
            Cmd c;
            c.type = cs2[ci].type;
            c.value = cs2[ci].value;
            cmds.push_back(c);
        }
        Cmd step;
        int n = 0;
        for (int r = 0; r < kMaxChord; r++)
            step.pitch[r] = -1;
        step.velocity = 0;
        step.hold = 100;
        for (; ni < kept.size() && kept[ni].tick == at; ni++)
        {
            if (n < kMaxChord) // (more cannot start at once: left out above)
            {
                step.pitch[n] = kept[ni].pitch;
                step.ring[n] = kept[ni].len;
                step.velocity = std::max(step.velocity, kept[ni].vel);
                n++;
            }
            endTick = std::max(endTick, kept[ni].tick + kept[ni].len);
        }
        if (n > 0)
        {
            step.type = CMD_NOTE;
            chords += n > 1;
        }
        else
        {
            step.type = CMD_REST;
            step.velocity = 100;
        }
        step.length = 1;
        lastTimed = (int)cmds.size();
        lastStart = at;
        cmds.push_back(step);
    }
    if (lastTimed >= 0)
        cmds[lastTimed].length = std::max(1, endTick - lastStart);

    track.cmds = cmds;
    if (report)
    {
        char buf[256];
        snprintf(buf, sizeof buf, "%d notes (%d chords)%s", (int)kept.size(), chords, cs2.empty() ? "" : ", with controllers");
        std::string r = buf;
        if (dropped)
            r += ", " + std::to_string(dropped) + " left out (over 4 starting together)";
        if (outOfRange)
            r += ", " + std::to_string(outOfRange) + " out of range (MIDI 0-127)";
        *report = r;
    }
    return true;
}

void SetAssetRoot(const std::string& root) { sAssetRoot = root; }
std::string AssetPath(const std::string& rel) { return sAssetRoot + "/" + rel; }
std::string SamplePath(const std::string& rel) { return AssetPath("audio/samples/" + rel); }

} // namespace SeqSong
