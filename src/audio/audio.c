/*
 * The engine's own audio (audio.h): sounds and music from .wav files, mixed
 * here, sent to the speakers by audio_platform.c. A game's own sound system
 * (audio_pack.h) is mixed first and the engine's sounds go on top.
 */
#include "audio_internal.h"
#include "sequence.h"
#include "wav.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* No pack unless the game has one (a strong Game_AudioPack of its own). */
__attribute__((weak)) const AudioPack* Game_AudioPack(void)
{
    return NULL;
}

/* ---- wav files ----------------------------------------------------------- */

#define SOUND_MAX_SAMPLES 128

static SndSample sSamples[SOUND_MAX_SAMPLES];
static u32 sLoadFailures;
static u32 sLastLoadMs;
static char sLastLoad[32];

void Audio_NoteLoad(const char* name, u32 ms)
{
    sLastLoadMs = ms;
    snprintf(sLastLoad, sizeof(sLastLoad), "%s", name);
}

static u32 Le32(const u8* p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u16 Le16(const u8* p)
{
    return (u16)(p[0] | (p[1] << 8));
}

static u8* ReadFile(const char* rel, u32* size)
{
    FILE* f = fopen(Engine_GetAssetPath(rel), "rb");
    if (f == NULL)
    {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8* data = n > 0 ? (u8*)malloc((size_t)n) : NULL;
    if (data != NULL && fread(data, 1, (size_t)n, f) != (size_t)n)
    {
        free(data);
        data = NULL;
    }
    fclose(f);
    *size = data ? (u32)n : 0;
    return data;
}

/* RIFF WAVE, PCM 8/16-bit, mono/stereo, loop from "smpl" */
static bool ParseWav(const char* rel, const u8* d, u32 size, SndSample* s)
{
    if (size < 12 || memcmp(d, "RIFF", 4) != 0 || memcmp(d + 8, "WAVE", 4) != 0)
    {
        Debug_Error("sound %s: not a .wav file", rel);
        return false;
    }
    u16 format = 0, channels = 0, bits = 0;
    u32 rate = 0;
    const u8* pcm = NULL;
    u32 pcmSize = 0;
    s32 loopStart = -1;
    u32 loopEnd = 0;

    for (u32 at = 12; at + 8 <= size;)
    {
        u32 len = Le32(d + at + 4);
        const u8* c = d + at + 8;
        if (len > size - at - 8)
        {
            len = size - at - 8; // a cut-off last chunk: take what is there
        }
        if (memcmp(d + at, "fmt ", 4) == 0 && len >= 16)
        {
            format = Le16(c);
            channels = Le16(c + 2);
            rate = Le32(c + 4);
            bits = Le16(c + 14);
        }
        else if (memcmp(d + at, "data", 4) == 0)
        {
            pcm = c;
            pcmSize = len;
        }
        else if (memcmp(d + at, "smpl", 4) == 0 && len >= 36 + 24 && Le32(c + 28) > 0)
        {
            loopStart = (s32)Le32(c + 36 + 8);
            loopEnd = Le32(c + 36 + 12) + 1; // the file's end is the last frame in the loop
        }
        at += 8 + len + (len & 1);
    }

    if (format != 1 || (bits != 8 && bits != 16) || (channels != 1 && channels != 2) || pcm == NULL || rate == 0)
    {
        Debug_Error("sound %s: only 8/16-bit PCM .wav, mono or stereo", rel);
        return false;
    }
    u32 frames = pcmSize / (channels * (bits / 8));
    if (frames == 0)
    {
        Debug_Error("sound %s: no sound in it", rel);
        return false;
    }
    s->data = (s16*)malloc((size_t)(frames + 1) * channels * sizeof(s16));
    if (s->data == NULL)
    {
        Debug_Error("sound %s: out of memory (%u frames)", rel, (unsigned)frames);
        return false;
    }
    for (u32 i = 0; i < frames * channels; i++)
    {
        s->data[i] = bits == 16 ? (s16)Le16(pcm + i * 2) : (s16)(((s32)pcm[i] - 128) << 8);
    }
    for (u32 c = 0; c < channels; c++)
    {
        s->data[frames * channels + c] = s->data[(frames - 1) * channels + c]; // for interpolation at the end
    }
    s->frames = frames;
    s->channels = (u8)channels;
    s->rate = rate;
    if (loopStart >= 0 && (u32)loopStart < frames && loopEnd > (u32)loopStart && loopEnd <= frames)
    {
        s->loopStart = loopStart;
        s->loopEnd = loopEnd;
    }
    else
    {
        s->loopStart = -1;
        s->loopEnd = frames;
    }
    return true;
}

static void FreeSample(SndSample* s)
{
    free(s->data);
    memset(s, 0, sizeof(*s));
}

/* a .wav for another part of the audio (sequence.c's samples) */
bool Audio_ReadWav(const char* rel, SndSample* s)
{
    memset(s, 0, sizeof(*s));
    u32 size = 0;
    u8* file = ReadFile(rel, &size);
    if (file == NULL)
    {
        Debug_Error("sound %s: missing", rel);
        sLoadFailures++;
        return false;
    }
    bool ok = ParseWav(rel, file, size, s);
    free(file);
    if (!ok)
    {
        sLoadFailures++;
    }
    return ok;
}

void Audio_FreeWav(SndSample* s)
{
    FreeSample(s);
}

static SndSample* FindSample(const char* name, bool music)
{
    for (int i = 0; i < SOUND_MAX_SAMPLES; i++)
    {
        if (sSamples[i].name[0] && sSamples[i].music == music && strcmp(sSamples[i].name, name) == 0)
        {
            return &sSamples[i];
        }
    }
    return NULL;
}

static SndSample* LoadSample(const char* name, bool music)
{
    if (name == NULL || name[0] == '\0')
    {
        return NULL;
    }
    SndSample* s = FindSample(name, music);
    if (s != NULL)
    {
        return s;
    }
    for (int i = 0; i < SOUND_MAX_SAMPLES && s == NULL; i++)
    {
        if (sSamples[i].name[0] == '\0')
        {
            s = &sSamples[i];
        }
    }
    if (s == NULL)
    {
        Debug_Error("sound %s: too many different sounds (%d)", name, SOUND_MAX_SAMPLES);
        sLoadFailures++;
        return NULL;
    }

    char rel[128];
    snprintf(rel, sizeof(rel), "audio/%s/%s.wav", music ? "music" : "sounds", name);
    u64 t0 = AudioPlatform_TimeUs();
    u32 size = 0;
    u8* file = ReadFile(rel, &size);
    if (file == NULL)
    {
        if (!music) // a song may be a pack's: music.c tells if no one has it
        {
            Debug_Error("sound %s: missing", rel);
        }
        sLoadFailures++;
        return NULL;
    }
    bool ok = ParseWav(rel, file, size, s);
    free(file);
    if (!ok)
    {
        sLoadFailures++;
        return NULL;
    }
    snprintf(s->name, sizeof(s->name), "%s", name);
    s->music = music;
    sLastLoadMs = (u32)((AudioPlatform_TimeUs() - t0) / 1000);
    snprintf(sLastLoad, sizeof(sLastLoad), "%s", name);
    return s;
}

/* ---- voices -------------------------------------------------------------- */

typedef struct
{
    SndSample* sample; // NULL: free
    u32 pos;           // frame
    f32 frac;          // between frames
    f32 step;          // frames of the wav per output frame
    f32 volume;
    const Vec3f* src;  // NULL: everywhere
    bool loop;
    bool music;
    f32 fade;          // 0..1, times volume
    f32 fadeStep;      // per output frame (< 0: fading out, stops at 0)
    f32 reverb;        // 0..1: how much of it goes into the room
    MusicStream* stream; // streamed music (sample is the stream's info)
    s16 sCur[2], sNext[2]; // a stream's two frames around the play position
} SndVoice;

/* streams open (playing or fading out); closed on the main thread once no
 * voice plays them (Audio_Update) */
#define MAX_STREAMS 3
static MusicStream* sStreams[MAX_STREAMS];
static u32 sStreamUnderruns;
static void CloseUnusedStreams(void);

static SndVoice sVoices[SOUND_MAX_VOICES];
static f32 sMusicVolume = 1.0f;
static bool sInitialized;
static const AudioPack* sPack;

static Vec3f sEye;
static Vec3f sRight = { 1.0f, 0.0f, 0.0f };

// stats
static u32 sClipped, sSteals;
static u8 sVoicesPeak, sVoicesPeakShown;
static u64 sMixUs, sMixFrames, sWindowFrames;
static u32 sPeakUs, sPeakShownUs;
static f32 sCpuShown, sCpuPeakShown;

static SndVoice* FreeVoice(void)
{
    SndVoice* quietest = NULL;
    for (int i = 0; i < SOUND_MAX_VOICES; i++)
    {
        SndVoice* v = &sVoices[i];
        if (v->sample == NULL)
        {
            return v;
        }
        if (!v->music && (quietest == NULL || v->volume < quietest->volume))
        {
            quietest = v;
        }
    }
    if (quietest != NULL)
    {
        sSteals++; // full: the quietest sound makes room
    }
    return quietest;
}

static void StopVoice(SndVoice* v)
{
    memset(v, 0, sizeof(*v));
}

/* left / right gain of a voice: distance and side from the listener */
static void VoiceGains(const SndVoice* v, f32* l, f32* r)
{
    f32 g = v->volume * v->fade * (v->music ? sMusicVolume : 1.0f);
    if (v->src == NULL)
    {
        *l = *r = g;
        return;
    }
    f32 dx = v->src->x - sEye.x, dy = v->src->y - sEye.y, dz = v->src->z - sEye.z;
    f32 dist = sqrtf(dx * dx + dy * dy + dz * dz);
    // full up to 150 units (about a door), nothing past 2000
    f32 att = dist <= 150.0f ? 1.0f : 1.0f - (dist - 150.0f) / (2000.0f - 150.0f);
    if (att < 0.0f)
    {
        att = 0.0f;
    }
    f32 pan = dist > 0.001f ? (dx * sRight.x + dy * sRight.y + dz * sRight.z) / dist : 0.0f;
    pan *= 0.8f; // never all on one side
    f32 a = (pan + 1.0f) * 0.78539816f; // 0..pi/2, equal power
    *l = g * att * cosf(a) * 1.41421356f;
    *r = g * att * sinf(a) * 1.41421356f;
    if (*l > g)
    {
        *l = g;
    }
    if (*r > g)
    {
        *r = g;
    }
}

/* ---- reverb: a small room, mixed on top of the voices --------------------
 * Parallel comb filters (the echoes of the walls, damped: high sounds die
 * first) and then allpass filters (they smear the echoes into a tail), a set
 * per side, the right one a little longer so the room is wide. It only runs
 * while a sound with reverb plays and for the tail after it. */

#define REV_COMBS 4
#define REV_ALLPASSES 2
#define REV_SPREAD 17   // the right side's extra length
#define REV_CHUNK 512   // frames mixed at a time
#define REV_COMB_MAX (984 + REV_SPREAD)
#define REV_AP_MAX (403 + REV_SPREAD)
#define REV_TAIL_FRAMES (AUDIO_SAMPLE_RATE * 5) // runs on this long after the last sound

static const u16 kCombLen[REV_COMBS] = { 810, 862, 927, 984 }; // about 25..31 ms
static const u16 kAllpassLen[REV_ALLPASSES] = { 403, 320 };

typedef struct
{
    f32 buf[REV_COMB_MAX];
    u16 len, pos;
    f32 lowpass;
} RevComb;

typedef struct
{
    f32 buf[REV_AP_MAX];
    u16 len, pos;
} RevAllpass;

static RevComb sComb[2][REV_COMBS];
static RevAllpass sAllpass[2][REV_ALLPASSES];
static f32 sRevIn[REV_CHUNK];
static f32 sRevFeedback = 0.84f; // Audio_SetReverb: room
static f32 sRevDamp = 0.3f;
static u32 sRevTail;             // frames left to run

static void ReverbReset(void)
{
    memset(sComb, 0, sizeof(sComb));
    memset(sAllpass, 0, sizeof(sAllpass));
    for (int side = 0; side < 2; side++)
    {
        for (int i = 0; i < REV_COMBS; i++)
        {
            sComb[side][i].len = (u16)(kCombLen[i] + side * REV_SPREAD);
        }
        for (int i = 0; i < REV_ALLPASSES; i++)
        {
            sAllpass[side][i].len = (u16)(kAllpassLen[i] + side * REV_SPREAD);
        }
    }
    sRevTail = 0;
}

static f32 ReverbSide(int side, f32 in)
{
    f32 sum = 0.0f;
    for (int i = 0; i < REV_COMBS; i++)
    {
        RevComb* c = &sComb[side][i];
        f32 o = c->buf[c->pos];
        c->lowpass = o * (1.0f - sRevDamp) + c->lowpass * sRevDamp;
        c->buf[c->pos] = in + c->lowpass * sRevFeedback;
        if (++c->pos >= c->len)
        {
            c->pos = 0;
        }
        sum += o;
    }
    for (int i = 0; i < REV_ALLPASSES; i++)
    {
        RevAllpass* a = &sAllpass[side][i];
        f32 b = a->buf[a->pos];
        a->buf[a->pos] = sum + b * 0.5f;
        if (++a->pos >= a->len)
        {
            a->pos = 0;
        }
        sum = b - sum;
    }
    return sum;
}

static void ReverbMix(s16* out, u32 frames, bool fed)
{
    if (fed)
    {
        sRevTail = REV_TAIL_FRAMES;
    }
    if (sRevTail == 0)
    {
        return;
    }
    for (u32 f = 0; f < frames; f++)
    {
        f32 in = sRevIn[f] * 0.06f; // the combs add up: keep the tail as loud as the sound
        s32 L = out[f * 2] + (s32)ReverbSide(0, in);
        s32 R = out[f * 2 + 1] + (s32)ReverbSide(1, in);
        out[f * 2] = (s16)(L > 32767 ? 32767 : L < -32768 ? -32768 : L);
        out[f * 2 + 1] = (s16)(R > 32767 ? 32767 : R < -32768 ? -32768 : R);
    }
    sRevTail = sRevTail > frames ? sRevTail - frames : 0;
    if (sRevTail == 0)
    {
        ReverbReset(); // the tail is gone: start quiet next time
    }
}

void Audio_SetReverb(f32 room, f32 damping)
{
    room = room < 0.0f ? 0.0f : room > 1.0f ? 1.0f : room;
    damping = damping < 0.0f ? 0.0f : damping > 1.0f ? 1.0f : damping;
    AudioPlatform_Lock();
    sRevFeedback = 0.70f + room * 0.27f; // 0: a small room, 1: a big hall (about 4 s)
    sRevDamp = damping * 0.6f;
    AudioPlatform_Unlock();
}

/* frames <= REV_CHUNK */
static void MixVoices(s16* out, u32 frames)
{
    bool fed = false;
    memset(sRevIn, 0, frames * sizeof(f32));
    u8 active = 0;
    for (int i = 0; i < SOUND_MAX_VOICES; i++)
    {
        SndVoice* v = &sVoices[i];
        if (v->sample == NULL)
        {
            continue;
        }
        active++;
        const SndSample* s = v->sample;
        f32 gl, gr;
        VoiceGains(v, &gl, &gr);
        u32 loopEnd = v->loop ? s->loopEnd : s->frames;
        u32 loopStart = (v->loop && s->loopStart >= 0) ? (u32)s->loopStart : 0;

        for (u32 f = 0; f < frames; f++)
        {
            if (v->stream == NULL && v->pos >= loopEnd)
            {
                if (!v->loop)
                {
                    StopVoice(v);
                    break;
                }
                v->pos = loopStart + (v->pos - loopEnd);
            }
            if (v->fadeStep != 0.0f)
            {
                v->fade += v->fadeStep;
                if (v->fade >= 1.0f && v->fadeStep > 0.0f)
                {
                    v->fade = 1.0f;
                    v->fadeStep = 0.0f;
                }
                else if (v->fade <= 0.0f)
                {
                    StopVoice(v);
                    break;
                }
                if ((f & 31) == 0)
                {
                    VoiceGains(v, &gl, &gr);
                }
            }
            f32 a, b;
            const s16* p = v->stream ? NULL : &s->data[v->pos * s->channels];
            if (v->stream != NULL) // the stream's own loop: it never ends
            {
                a = v->sCur[0] + (v->sNext[0] - v->sCur[0]) * v->frac;
                b = v->sCur[1] + (v->sNext[1] - v->sCur[1]) * v->frac;
            }
            else if (s->channels == 2)
            {
                a = p[0] + (p[2] - p[0]) * v->frac;
                b = p[1] + (p[3] - p[1]) * v->frac;
            }
            else
            {
                a = b = p[0] + (p[1] - p[0]) * v->frac;
            }
            s32 L = out[f * 2] + (s32)(a * gl);
            s32 R = out[f * 2 + 1] + (s32)(b * gr);
            if (v->reverb > 0.0f)
            {
                sRevIn[f] += (a * gl + b * gr) * 0.5f * v->reverb;
                fed = true;
            }
            if (L > 32767 || L < -32768 || R > 32767 || R < -32768)
            {
                sClipped++;
            }
            out[f * 2] = (s16)(L > 32767 ? 32767 : L < -32768 ? -32768 : L);
            out[f * 2 + 1] = (s16)(R > 32767 ? 32767 : R < -32768 ? -32768 : R);

            v->frac += v->step;
            if (v->stream != NULL)
            {
                while (v->frac >= 1.0f)
                {
                    v->sCur[0] = v->sNext[0];
                    v->sCur[1] = v->sNext[1];
                    Stream_NextFrame(v->stream, v->sNext);
                    v->frac -= 1.0f;
                }
                continue;
            }
            u32 whole = (u32)v->frac;
            v->pos += whole;
            v->frac -= (f32)whole;
        }
    }
    if (active > sVoicesPeak)
    {
        sVoicesPeak = active;
    }
    ReverbMix(out, frames, fed);
}

void Audio_Mix(s16* out, u32 frames)
{
    AudioPlatform_Lock();
    u64 t0 = AudioPlatform_TimeUs();
    if (sPack != NULL && sPack->mix != NULL)
    {
        sPack->mix(out, frames);
    }
    else
    {
        memset(out, 0, frames * 2 * sizeof(s16));
    }
    Seq_Mix(out, frames); // the engine's sequenced music
    for (u32 done = 0; done < frames; done += REV_CHUNK)
    {
        u32 n = frames - done < REV_CHUNK ? frames - done : REV_CHUNK;
        MixVoices(out + done * 2, n);
    }

    u32 us = (u32)(AudioPlatform_TimeUs() - t0);
    sMixUs += us;
    sMixFrames += frames;
    if (us > sPeakUs)
    {
        sPeakUs = us;
    }
    sWindowFrames += frames;
    if (sWindowFrames >= AUDIO_SAMPLE_RATE) // a second of sound: show it
    {
        f32 soundUs = (f32)sMixFrames * 1000000.0f / AUDIO_SAMPLE_RATE;
        sCpuShown = soundUs > 0.0f ? (f32)sMixUs * 100.0f / soundUs : 0.0f;
        f32 chunkUs = (f32)frames * 1000000.0f / AUDIO_SAMPLE_RATE;
        sCpuPeakShown = chunkUs > 0.0f ? (f32)sPeakUs * 100.0f / chunkUs : 0.0f;
        sPeakShownUs = sPeakUs;
        sVoicesPeakShown = sVoicesPeak;
        sMixUs = sMixFrames = sWindowFrames = 0;
        sPeakUs = 0;
        sVoicesPeak = 0;
    }
    AudioPlatform_Unlock();
}

/* ---- API ----------------------------------------------------------------- */

void Audio_Init(void)
{
    if (sInitialized)
    {
        return;
    }
    memset(sVoices, 0, sizeof(sVoices));
    ReverbReset();
    sPack = Game_AudioPack();
    if (sPack != NULL && sPack->init != NULL)
    {
        AudioPlatform_Lock();
        sPack->init();
        AudioPlatform_Unlock();
    }
    AudioPlatform_Init();
    sInitialized = true;
}

void Audio_Update(void)
{
    if (!sInitialized)
    {
        return;
    }
    if (sPack != NULL && sPack->update != NULL)
    {
        AudioPlatform_Lock();
        sPack->update();
        AudioPlatform_Unlock();
    }
    CloseUnusedStreams();
    Seq_Update();
    for (int k = 0; k < MAX_STREAMS; k++)
    {
        Stream_Fill(sStreams[k]); // the songs read ahead (no voice stops them: only this thread closes)
    }
    AudioPlatform_Update();
}

void Audio_Shutdown(void)
{
    if (!sInitialized)
    {
        return;
    }
    AudioPlatform_Shutdown();
    if (sPack != NULL && sPack->shutdown != NULL)
    {
        sPack->shutdown();
    }
    memset(sVoices, 0, sizeof(sVoices));
    CloseUnusedStreams();
    Seq_UnloadAll();
    for (int i = 0; i < SOUND_MAX_SAMPLES; i++)
    {
        FreeSample(&sSamples[i]);
    }
    sInitialized = false;
}

void Audio_SetListener(const Vec3f* eye, const Vec3f* at, const Vec3f* up)
{
    if (eye == NULL || at == NULL || up == NULL)
    {
        return;
    }
    AudioPlatform_Lock();
    sEye = *eye;
    // right = forward x up
    f32 fx = at->x - eye->x, fy = at->y - eye->y, fz = at->z - eye->z;
    f32 rx = fy * up->z - fz * up->y, ry = fz * up->x - fx * up->z, rz = fx * up->y - fy * up->x;
    f32 l = sqrtf(rx * rx + ry * ry + rz * rz);
    if (l > 0.0001f)
    {
        sRight = (Vec3f){ rx / l, ry / l, rz / l };
    }
    if (sPack != NULL && sPack->setListener != NULL)
    {
        sPack->setListener(eye, at, up);
    }
    AudioPlatform_Unlock();
}

void Sound_Start(const char* name, const Vec3f* pos, f32 volume, f32 pitch, f32 reverb, int loop)
{
    AudioPlatform_Lock();
    SndSample* s = LoadSample(name, false);
    SndVoice* v = s ? FreeVoice() : NULL;
    if (v != NULL)
    {
        memset(v, 0, sizeof(*v));
        v->sample = s;
        v->step = (f32)s->rate / AUDIO_SAMPLE_RATE * (pitch > 0.01f ? pitch : 1.0f);
        v->volume = volume;
        v->src = pos;
        v->loop = loop < 0 ? s->loopStart >= 0 : loop > 0;
        v->fade = 1.0f;
        v->reverb = reverb < 0.0f ? 0.0f : reverb > 1.0f ? 1.0f : reverb;
    }
    AudioPlatform_Unlock();
}

void Sound_PlayEx(const char* name, const Vec3f* pos, f32 volume, f32 pitch)
{
    Sound_Start(name, pos, volume, pitch, 0.0f, -1);
}

/* ---- wavs: the game's table (wav.h) ---------------------------------------- */

typedef struct
{
    const char* file;
    f32 volume;
    bool loop;
} WavEntry;

static const WavEntry sWavs[WAV_MAX + 1] = {
#if __has_include("tables/wav_table.h")
#define DEFINE_WAV(id, file, volume, loop) { #file, volume, loop },
#include "tables/wav_table.h"
#undef DEFINE_WAV
#endif
    { NULL, 0.0f, false },
};

const char* Wav_File(WavId id)
{
    return ((int)id >= 0 && id < WAV_MAX) ? sWavs[id].file : NULL;
}

static const WavEntry* WavGet(WavId id)
{
    if ((int)id < 0 || id >= WAV_MAX)
    {
        Debug_Error("Wav_Play: %d is not in tables/wav_table.h (%d wavs)", (int)id, (int)WAV_MAX);
        return NULL;
    }
    return &sWavs[id];
}

void Wav_PlayEx(const Vec3f* pos, f32 reverb, WavId id, f32 volume, f32 pitch)
{
    const WavEntry* w = WavGet(id);
    if (w != NULL)
    {
        Sound_Start(w->file, pos, w->volume * volume, pitch, reverb, w->loop ? 1 : 0);
    }
}

void Wav_Play(const Vec3f* pos, f32 reverb, WavId id)
{
    Wav_PlayEx(pos, reverb, id, 1.0f, 1.0f);
}

void Wav_Stop(WavId id)
{
    const char* f = Wav_File(id);
    if (f != NULL)
    {
        Sound_Stop(f);
    }
}

bool Wav_IsPlaying(WavId id)
{
    const char* f = Wav_File(id);
    return f != NULL && Sound_IsPlaying(f);
}

void Wav_Preload(WavId id)
{
    const WavEntry* w = WavGet(id);
    if (w != NULL)
    {
        AudioPlatform_Lock();
        LoadSample(w->file, false);
        AudioPlatform_Unlock();
    }
}

void Sound_Play(const char* name)
{
    Sound_PlayEx(name, NULL, 1.0f, 1.0f);
}

void Sound_PlayAt(const char* name, const Vec3f* pos)
{
    Sound_PlayEx(name, pos, 1.0f, 1.0f);
}

void Sound_Stop(const char* name)
{
    AudioPlatform_Lock();
    for (int i = 0; i < SOUND_MAX_VOICES; i++)
    {
        SndVoice* v = &sVoices[i];
        if (v->sample && !v->music && strcmp(v->sample->name, name) == 0)
        {
            StopVoice(v);
        }
    }
    AudioPlatform_Unlock();
}

void Sound_StopAt(const Vec3f* pos)
{
    AudioPlatform_Lock();
    for (int i = 0; i < SOUND_MAX_VOICES; i++)
    {
        if (sVoices[i].sample && sVoices[i].src == pos)
        {
            StopVoice(&sVoices[i]);
        }
    }
    AudioPlatform_Unlock();
}

void Sound_StopAll(void)
{
    AudioPlatform_Lock();
    for (int i = 0; i < SOUND_MAX_VOICES; i++)
    {
        if (sVoices[i].sample && !sVoices[i].music)
        {
            StopVoice(&sVoices[i]);
        }
    }
    AudioPlatform_Unlock();
}

bool Sound_IsPlaying(const char* name)
{
    bool r = false;
    AudioPlatform_Lock();
    for (int i = 0; i < SOUND_MAX_VOICES && !r; i++)
    {
        r = sVoices[i].sample && !sVoices[i].music && strcmp(sVoices[i].sample->name, name) == 0;
    }
    AudioPlatform_Unlock();
    return r;
}

void Audio_SourceGone(const Vec3f* pos)
{
    AudioPlatform_Lock();
    Sound_StopAt(pos);
    if (sPack != NULL && sPack->sourceGone != NULL)
    {
        sPack->sourceGone(pos);
    }
    AudioPlatform_Unlock();
}

/* ---- music --------------------------------------------------------------- */

static SndVoice* MusicVoice(void)
{
    for (int i = 0; i < SOUND_MAX_VOICES; i++)
    {
        if (sVoices[i].sample && sVoices[i].music && sVoices[i].fadeStep >= 0.0f)
        {
            return &sVoices[i];
        }
    }
    return NULL;
}

/* songs no voice plays any more: their memory back */
static void FreeUnusedMusic(void)
{
    for (int i = 0; i < SOUND_MAX_SAMPLES; i++)
    {
        SndSample* s = &sSamples[i];
        if (!s->name[0] || !s->music)
        {
            continue;
        }
        bool used = false;
        for (int v = 0; v < SOUND_MAX_VOICES && !used; v++)
        {
            used = sVoices[v].sample == s;
        }
        if (!used)
        {
            FreeSample(s);
        }
    }
}

static f32 FadeStep(u32 ms)
{
    return ms > 0 ? 1000.0f / ((f32)ms * AUDIO_SAMPLE_RATE) : 0.0f;
}

void AudioMusic_Stop(u32 fadeOutMs)
{
    AudioPlatform_Lock();
    for (int i = 0; i < SOUND_MAX_VOICES; i++)
    {
        SndVoice* v = &sVoices[i];
        if (v->sample && v->music)
        {
            if (fadeOutMs == 0)
            {
                StopVoice(v);
            }
            else if (v->fadeStep >= 0.0f)
            {
                v->fadeStep = -FadeStep(fadeOutMs);
            }
        }
    }
    AudioPlatform_Unlock();
}

/* streams no voice plays any more: closed (main thread) */
static void CloseUnusedStreams(void)
{
    for (int k = 0; k < MAX_STREAMS; k++)
    {
        MusicStream* st = sStreams[k];
        if (st == NULL)
        {
            continue;
        }
        AudioPlatform_Lock();
        bool used = false;
        for (int i = 0; i < SOUND_MAX_VOICES && !used; i++)
        {
            used = sVoices[i].stream == st;
        }
        if (!used)
        {
            sStreamUnderruns += Stream_Underruns(st);
            sStreams[k] = NULL;
        }
        AudioPlatform_Unlock();
        if (!used)
        {
            Stream_Close(st);
        }
    }
}

bool AudioMusic_Play(const char* name, u32 fadeInMs, bool restart)
{
    AudioPlatform_Lock();
    SndVoice* cur = MusicVoice();
    bool same = cur != NULL && !restart && strcmp(cur->sample->name, name) == 0;
    AudioPlatform_Unlock();
    if (same)
    {
        return true; // already playing: it goes on
    }

    // a .qoa streams; else a .wav is read whole. The file outside the lock.
    CloseUnusedStreams();
    MusicStream* st = Stream_Open(name);
    int slot = -1;
    for (int k = 0; k < MAX_STREAMS && st != NULL && slot < 0; k++)
    {
        slot = sStreams[k] == NULL ? k : -1;
    }
    if (st != NULL && slot < 0)
    {
        // three songs fading at once: the oldest fades are cut
        AudioMusic_Stop(0);
        CloseUnusedStreams();
        slot = 0;
    }

    AudioPlatform_Lock();
    AudioMusic_Stop(fadeInMs > 0 ? fadeInMs : 0);
    FreeUnusedMusic();
    SndSample* s = st != NULL ? Stream_Info(st) : LoadSample(name, true);
    SndVoice* v = s ? FreeVoice() : NULL;
    if (v != NULL)
    {
        memset(v, 0, sizeof(*v));
        v->sample = s;
        if (st != NULL)
        {
            sStreams[slot] = st;
            v->stream = st;
            Stream_NextFrame(st, v->sCur);
            Stream_NextFrame(st, v->sNext);
        }
        v->step = (f32)s->rate / AUDIO_SAMPLE_RATE;
        v->volume = 1.0f;
        v->music = true;
        v->loop = true; // songs loop: at the "smpl" loop, else whole
        v->fade = fadeInMs > 0 ? 0.0001f : 1.0f;
        v->fadeStep = FadeStep(fadeInMs);
    }
    AudioPlatform_Unlock();
    if (v == NULL && st != NULL)
    {
        Stream_Close(st);
    }
    return v != NULL;
}

bool AudioMusic_IsPlaying(void)
{
    AudioPlatform_Lock();
    bool r = MusicVoice() != NULL;
    AudioPlatform_Unlock();
    return r;
}

void AudioMusic_SetVolume(f32 volume)
{
    AudioPlatform_Lock();
    sMusicVolume = volume;
    AudioPlatform_Unlock();
}

/* ---- tools --------------------------------------------------------------- */

void Audio_UnloadAll(void)
{
    AudioPlatform_Lock();
    memset(sVoices, 0, sizeof(sVoices));
    AudioPlatform_Unlock();
    CloseUnusedStreams();
    Seq_UnloadAll();
    AudioPlatform_Lock();
    ReverbReset();
    for (int i = 0; i < SOUND_MAX_SAMPLES; i++)
    {
        FreeSample(&sSamples[i]);
    }
    if (sPack != NULL && sPack->unloadAll != NULL)
    {
        sPack->unloadAll();
    }
    AudioPlatform_Unlock();
}

void Audio_GetStats(AudioStats* out)
{
    AudioPlatform_Lock();
    memset(out, 0, sizeof(*out));
    if (sPack != NULL && sPack->getStats != NULL)
    {
        sPack->getStats(out);
    }
    u8 voices = 0;
    u32 bytes = 0;
    u16 samples = 0;
    for (int i = 0; i < SOUND_MAX_VOICES; i++)
    {
        voices += sVoices[i].sample != NULL;
    }
    for (int i = 0; i < SOUND_MAX_SAMPLES; i++)
    {
        if (sSamples[i].name[0])
        {
            samples++;
            bytes += (sSamples[i].frames + 1) * sSamples[i].channels * (u32)sizeof(s16);
        }
    }
    // the engine measures the whole mix (the pack's in it)
    out->cpuPercent = sCpuShown;
    out->cpuPeakPercent = sCpuPeakShown;
    u16 seqSamples = 0;
    u32 seqBytes = Seq_SampleBytes(&seqSamples);
    out->voices += voices + Seq_VoicesSounding();
    out->voicesPeak += sVoicesPeakShown;
    out->voiceSteals += sSteals + Seq_Steals();
    out->clipped += sClipped;
    out->sampleBytes += bytes + seqBytes;
    out->samples += samples + seqSamples;
    out->sequences += Seq_LoadedCount();
    out->loadFailures += sLoadFailures;
    out->streamUnderruns = sStreamUnderruns;
    for (int k = 0; k < MAX_STREAMS; k++)
    {
        out->streamUnderruns += sStreams[k] ? Stream_Underruns(sStreams[k]) : 0;
    }
    SndVoice* mv = MusicVoice();
    out->musicStreamed = mv != NULL && mv->stream != NULL;
    if (out->lastLoad[0] == '\0')
    {
        out->lastLoadMs = sLastLoadMs;
        snprintf(out->lastLoad, sizeof(out->lastLoad), "%s", sLastLoad);
    }
    out->output = AudioPlatform_HasOutput();
    snprintf(out->outputError, sizeof(out->outputError), "%s", AudioPlatform_OutputError());
    out->pack = sPack != NULL ? sPack->name : NULL;
    (void)sPeakShownUs;
    AudioPlatform_Unlock();
}
