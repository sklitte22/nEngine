/*
 * Sequenced music (sequence.h): songs of notes played with instruments made of
 * .wav samples, mixed here on every platform.
 *
 * An .nseq file (the editor writes it, editor/src/seq_song.cpp; all little endian):
 *
 *   "NSQ1"
 *   u16 tempo (bpm)  u8 volume (0-127)  u8 flags (1 = loops)
 *   u32 length (ticks, 48 a beat: where it ends or starts again)
 *   u16 instruments  u16 tracks  u16 tempo changes  u16 0
 *   tempo changes:  u32 tick, u16 bpm, u16 0
 *   instruments:    u16 attack ms, u16 decay ms, u16 release ms, u8 sustain %,
 *                   u8 flags (1 = plays the whole sample), u8 zones, u8 0 0 0
 *     zones:        u8 lowest note, u8 highest note, u8 base note, u8 0,
 *                   s16 fine tune (cents), u8 length, the sample's path under
 *                   assets/audio/samples/ (that many bytes, no 0)
 *   tracks:         u8 instrument, u8 volume, u8 pan, u8 0, u32 events
 *     events:       u32 tick, u8 type, u8 a, u8 b, u8 0, u32 length
 *                   NOTE a = pitch (MIDI, 60 = C4), b = velocity, length = ticks held
 *                   INSTRUMENT a, VOLUME a (0-127), PAN a (0-127, 64 = middle),
 *                   BEND a (s8: -127..127 = -2..+2 semitones), VIBRATO a = depth, b = speed
 *
 * Players 0-3 are the game's; 4-7 are where a song goes on fading out while a
 * new one fades in on the same player.
 */
#include "audio_internal.h"
#include "sequence.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WEAK __attribute__((weak))

enum
{
    EV_NOTE,
    EV_INSTRUMENT,
    EV_VOLUME,
    EV_PAN,
    EV_BEND,
    EV_VIBRATO,
};

#define SEQ_MAX_LOADED 24
#define SEQ_MAX_SAMPLES 160
#define SEQ_SLOTS (SEQ_PLAYERS * 2)
#define BLOCK 32                 // frames between event checks (1 ms)
#define HELD 0xFFFFFFFFu         // a note without an end (Seq_NoteOn)
#define NO_TRACK 0xFF
#define MASTER 0.7f              // headroom: many notes at once

/* ---- data ----------------------------------------------------------------- */

typedef struct
{
    char path[288]; // "" = free
    SndSample s;
    u16 refs;      // zones of loaded songs that use it
} SeqSample;

typedef struct
{
    SeqSample* sample;
    u8 lo, hi, base;
    s16 fine;
} SeqZone;

typedef struct
{
    u16 attackMs, decayMs, releaseMs;
    u8 sustain; // %
    bool full;
    u16 firstZone, zones;
} SeqInst;

typedef struct
{
    u32 tick;
    u8 type, a, b;
    u32 len;
} SeqEvent;

typedef struct
{
    u8 inst, volume, pan;
    u32 count;
    SeqEvent* ev;
    bool notes;
} SeqTrack;

typedef struct
{
    u32 tick;
    u16 bpm;
} SeqTempo;

typedef struct SeqData
{
    char name[64];
    u16 tempo;
    u8 volume;
    bool loop;
    u32 length;
    u16 instCount, zoneCount, trackCount, tempoCount;
    SeqInst* inst;
    SeqZone* zones;
    SeqTrack tracks[SEQ_TRACKS];
    SeqTempo* tempos;
} SeqData;

/* ---- state ---------------------------------------------------------------- */

typedef struct
{
    u8 inst, volume, pan;
    s8 bend;
    u8 vibDepth, vibRate;
    u32 next; // event
} TrackState;

typedef struct
{
    SeqData* data;  // NULL: nothing loaded
    bool playing;   // going through its events
    u32 tick;
    f32 frac;
    f32 bpm;
    u32 nextTempo;
    f32 tempoScale;
    f32 volume;     // Audio_SetSequenceVolume
    f32 fade;       // 0..1
    f32 fadeStep;   // per frame; < 0 fading out (stops at 0)
    TrackState tr[SEQ_TRACKS];
    f32 chanVol[SEQ_TRACKS];
} Player;

typedef struct
{
    const SndSample* s; // NULL: free
    u8 player, track, pitch;
    u8 stage;           // 0 attack, 1 decay, 2 sustain, 3 release
    u32 pos;
    f32 frac;
    f32 step;           // without bend and vibrato
    f32 velGain;
    f32 env, attackStep, decayStep, sustain, releaseStep;
    u16 releaseMs;
    u32 offTick;        // the player's tick it is let go at (HELD: by Seq_NoteOff)
    bool full;          // plays to the end of the sample (unless it loops)
    f32 vibPhase;
    u16 gen;            // for handles
} Voice;

static SeqSample sSamples[SEQ_MAX_SAMPLES];
static SeqData* sLoaded[SEQ_MAX_LOADED];
static Player sPlayers[SEQ_SLOTS];
static Voice sVoices[SEQ_VOICES];
static f32 sMix[BLOCK * 2];
static bool sReady;

static void Ready(void)
{
    if (sReady)
        return;
    for (int i = 0; i < SEQ_SLOTS; i++)
    {
        sPlayers[i].volume = 1.0f;
        sPlayers[i].tempoScale = 1.0f;
        for (int c = 0; c < SEQ_TRACKS; c++)
            sPlayers[i].chanVol[c] = 1.0f;
    }
    sReady = true;
}

/* ---- loading -------------------------------------------------------------- */

static SeqSample* SampleGet(const char* file)
{
    char path[288];
    snprintf(path, sizeof(path), "audio/samples/%.255s", file);
    SeqSample* free_ = NULL;
    for (int i = 0; i < SEQ_MAX_SAMPLES; i++)
    {
        if (sSamples[i].path[0] && strcmp(sSamples[i].path, path) == 0)
        {
            sSamples[i].refs++;
            return &sSamples[i];
        }
        if (!sSamples[i].path[0] && free_ == NULL)
            free_ = &sSamples[i];
    }
    if (free_ == NULL)
    {
        Debug_Error("song sample %s: too many samples (%d)", file, SEQ_MAX_SAMPLES);
        return NULL;
    }
    u64 t0 = AudioPlatform_TimeUs();
    if (!Audio_ReadWav(path, &free_->s))
        return NULL; // (it said why)
    Audio_NoteLoad(file, (u32)((AudioPlatform_TimeUs() - t0) / 1000));
    snprintf(free_->path, sizeof(free_->path), "%s", path);
    free_->refs = 1;
    return free_;
}

static void DataFree(SeqData* d)
{
    if (d == NULL)
        return;
    for (u16 z = 0; z < d->zoneCount && d->zones; z++)
        if (d->zones[z].sample && d->zones[z].sample->refs > 0)
            d->zones[z].sample->refs--;
    for (int t = 0; t < SEQ_TRACKS; t++)
        free(d->tracks[t].ev);
    free(d->inst);
    free(d->zones);
    free(d->tempos);
    free(d);
}

typedef struct
{
    const u8* p;
    const u8* end;
    bool bad;
} Reader;

static u32 R8(Reader* r)
{
    if (r->p + 1 > r->end)
    {
        r->bad = true;
        return 0;
    }
    return *r->p++;
}
static u32 R16(Reader* r)
{
    u32 a = R8(r);
    return a | (R8(r) << 8);
}
static u32 R32(Reader* r)
{
    u32 a = R16(r);
    return a | (R16(r) << 16);
}

/* an .nseq's bytes -> a song with its samples loaded (NULL: bad) */
static SeqData* DataParse(const u8* bytes, u32 size, const char* name)
{
    if (size < 20 || memcmp(bytes, "NSQ1", 4) != 0)
    {
        Debug_Error("song %s: not an nengine song (.nseq from the Sound Editor)", name);
        return NULL;
    }
    Reader r = { bytes + 4, bytes + size, false };
    SeqData* d = (SeqData*)calloc(1, sizeof(SeqData));
    if (d == NULL)
        return NULL;
    snprintf(d->name, sizeof(d->name), "%s", name);
    d->tempo = (u16)R16(&r);
    d->volume = (u8)R8(&r);
    d->loop = (R8(&r) & 1) != 0;
    d->length = R32(&r);
    d->instCount = (u16)R16(&r);
    u32 tracks = R16(&r);
    d->tempoCount = (u16)R16(&r);
    R16(&r);
    d->trackCount = (u16)(tracks > SEQ_TRACKS ? SEQ_TRACKS : tracks);
    if (d->tempo == 0)
        d->tempo = 120;

    d->tempos = (SeqTempo*)calloc(d->tempoCount + 1, sizeof(SeqTempo));
    for (u16 i = 0; i < d->tempoCount && d->tempos; i++)
    {
        d->tempos[i].tick = R32(&r);
        d->tempos[i].bpm = (u16)R16(&r);
        R16(&r);
    }

    // instruments: their zones go into one list (counted first, read again)
    const u8* instStart = r.p;
    u32 zones = 0;
    for (u16 i = 0; i < d->instCount && !r.bad; i++)
    {
        r.p += 8;
        u32 n = R8(&r);
        r.p += 3;
        for (u32 z = 0; z < n && !r.bad; z++)
        {
            r.p += 6;
            u32 len = R8(&r);
            r.p += len;
        }
        zones += n;
        if (r.p > r.end)
            r.bad = true;
    }
    if (r.bad)
    {
        Debug_Error("song %s: the file is cut short", name);
        DataFree(d);
        return NULL;
    }
    r.p = instStart;
    d->inst = (SeqInst*)calloc(d->instCount + 1, sizeof(SeqInst));
    d->zones = (SeqZone*)calloc(zones + 1, sizeof(SeqZone));
    if (d->inst == NULL || d->zones == NULL)
    {
        DataFree(d);
        return NULL;
    }
    for (u16 i = 0; i < d->instCount; i++)
    {
        SeqInst* in = &d->inst[i];
        in->attackMs = (u16)R16(&r);
        in->decayMs = (u16)R16(&r);
        in->releaseMs = (u16)R16(&r);
        in->sustain = (u8)R8(&r);
        in->full = (R8(&r) & 1) != 0;
        u32 n = R8(&r);
        R8(&r), R8(&r), R8(&r);
        in->firstZone = d->zoneCount;
        in->zones = (u16)n;
        for (u32 z = 0; z < n; z++)
        {
            SeqZone* zo = &d->zones[d->zoneCount++];
            zo->lo = (u8)R8(&r);
            zo->hi = (u8)R8(&r);
            zo->base = (u8)R8(&r);
            R8(&r);
            zo->fine = (s16)R16(&r);
            u32 len = R8(&r);
            char file[256];
            memcpy(file, r.p, len);
            file[len] = '\0';
            r.p += len;
            zo->sample = SampleGet(file);
        }
    }

    for (u16 t = 0; t < tracks && !r.bad; t++)
    {
        SeqTrack tr;
        memset(&tr, 0, sizeof(tr));
        tr.inst = (u8)R8(&r);
        tr.volume = (u8)R8(&r);
        tr.pan = (u8)R8(&r);
        R8(&r);
        tr.count = R32(&r);
        if ((u32)(r.end - r.p) < tr.count * 12u)
        {
            r.bad = true;
            break;
        }
        tr.ev = (SeqEvent*)malloc((tr.count + 1) * sizeof(SeqEvent));
        if (tr.ev == NULL)
        {
            r.bad = true;
            break;
        }
        for (u32 e = 0; e < tr.count; e++)
        {
            SeqEvent* ev = &tr.ev[e];
            ev->tick = R32(&r);
            ev->type = (u8)R8(&r);
            ev->a = (u8)R8(&r);
            ev->b = (u8)R8(&r);
            R8(&r);
            ev->len = R32(&r);
            tr.notes |= ev->type == EV_NOTE;
        }
        if (t < SEQ_TRACKS)
            d->tracks[t] = tr;
        else
            free(tr.ev);
    }
    if (r.bad)
    {
        Debug_Error("song %s: the file is cut short", name);
        DataFree(d);
        return NULL;
    }
    return d;
}

static void Remember(SeqData* d)
{
    for (int i = 0; i < SEQ_MAX_LOADED; i++)
        if (sLoaded[i] == NULL)
        {
            sLoaded[i] = d;
            return;
        }
    // full (cannot be: players hold at most 8): drop it at the next update
    sLoaded[SEQ_MAX_LOADED - 1] = d;
}

static SeqData* LoadFile(const char* name, bool quietIfMissing)
{
    char rel[128];
    snprintf(rel, sizeof(rel), "audio/seq/%s.nseq", name);
    FILE* f = fopen(Engine_GetAssetPath(rel), "rb");
    if (f == NULL)
    {
        if (!quietIfMissing)
            Debug_Error("song %s: no assets/%s", name, rel);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8* bytes = n > 0 ? (u8*)malloc((size_t)n) : NULL;
    bool ok = bytes != NULL && fread(bytes, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    if (!ok)
    {
        free(bytes);
        return NULL;
    }
    if (quietIfMissing && (n < 4 || memcmp(bytes, "NSQ1", 4) != 0))
    {
        free(bytes); // another sound system's sequence (a pack's): not ours
        return NULL;
    }
    SeqData* d = DataParse(bytes, (u32)n, name);
    free(bytes);
    return d;
}

/* ---- voices ---------------------------------------------------------------- */

static void VoiceRelease(Voice* v, u16 ms)
{
    if (v->stage == 3)
        return;
    v->stage = 3;
    if (ms < 4)
        ms = 4; // no click
    v->releaseStep = v->env / ((f32)ms * (AUDIO_SAMPLE_RATE / 1000.0f));
}

static void KillPlayerVoices(int p, bool soft)
{
    for (int i = 0; i < SEQ_VOICES; i++)
        if (sVoices[i].s && sVoices[i].player == p)
        {
            if (soft)
                VoiceRelease(&sVoices[i], 12);
            else
                sVoices[i].s = NULL;
        }
}

static u32 sSteals;

static Voice* VoiceAlloc(void)
{
    Voice* best = NULL;
    f32 bestLevel = 1e9f;
    for (int i = 0; i < SEQ_VOICES; i++)
    {
        Voice* v = &sVoices[i];
        if (v->s == NULL)
            return v;
        // full: the quietest makes room, notes being let go first
        f32 level = v->env * v->velGain * (v->stage == 3 ? 0.25f : 1.0f);
        if (level < bestLevel)
        {
            bestLevel = level;
            best = v;
        }
    }
    sSteals++;
    return best;
}

static const SeqZone* ZoneFor(const SeqData* d, const SeqInst* in, int pitch)
{
    const SeqZone* nearest = NULL;
    int nearestDist = 1000;
    for (u16 z = 0; z < in->zones; z++)
    {
        const SeqZone* zo = &d->zones[in->firstZone + z];
        if (zo->sample == NULL)
            continue;
        if (pitch >= zo->lo && pitch <= zo->hi)
            return zo;
        int dist = pitch < zo->lo ? zo->lo - pitch : pitch - zo->hi;
        if (dist < nearestDist)
        {
            nearestDist = dist;
            nearest = zo;
        }
    }
    return nearest;
}

static Voice* StartNote(int p, int track, int instIndex, int pitch, int velocity, u32 offTick)
{
    const SeqData* d = sPlayers[p].data;
    if (d == NULL || instIndex < 0 || instIndex >= d->instCount || pitch < 0 || pitch > 127)
        return NULL;
    const SeqInst* in = &d->inst[instIndex];
    const SeqZone* zo = ZoneFor(d, in, pitch);
    if (zo == NULL)
        return NULL;
    const SndSample* s = &zo->sample->s;
    Voice* v = VoiceAlloc();
    if (v == NULL)
        return NULL;
    u16 gen = (u16)(v->gen + 1);
    memset(v, 0, sizeof(*v));
    v->gen = gen;
    v->s = s;
    v->player = (u8)p;
    v->track = (u8)track;
    v->pitch = (u8)pitch;
    v->step = (f32)s->rate / AUDIO_SAMPLE_RATE * powf(2.0f, ((f32)(pitch - zo->base) + zo->fine / 100.0f) / 12.0f);
    f32 vel = (f32)(velocity < 0 ? 0 : velocity > 127 ? 127 : velocity) / 127.0f;
    v->velGain = vel * vel;
    v->sustain = in->sustain / 100.0f;
    v->releaseMs = in->releaseMs;
    v->full = in->full && s->loopStart < 0;
    v->offTick = offTick;
    const f32 perMs = AUDIO_SAMPLE_RATE / 1000.0f;
    if (in->attackMs > 0)
    {
        v->env = 0.0f;
        v->attackStep = 1.0f / (in->attackMs * perMs);
        v->stage = 0;
    }
    else
    {
        v->env = 1.0f;
        v->stage = 1;
    }
    v->decayStep = in->decayMs > 0 ? (1.0f - v->sustain) / (in->decayMs * perMs) : 1.0f;
    return v;
}

/* ---- players ---------------------------------------------------------------- */

static void PlayerReset(Player* pl, SeqData* d)
{
    pl->data = d;
    pl->tick = 0;
    pl->frac = 0.0f;
    pl->bpm = d ? d->tempo : 120.0f;
    pl->nextTempo = 0;
    for (int t = 0; t < SEQ_TRACKS; t++)
    {
        TrackState* ts = &pl->tr[t];
        memset(ts, 0, sizeof(*ts));
        if (d && t < d->trackCount)
        {
            ts->inst = d->tracks[t].inst;
            ts->volume = d->tracks[t].volume;
            ts->pan = d->tracks[t].pan;
        }
        else
        {
            ts->volume = 127;
            ts->pan = 64;
        }
    }
}

/* a new song on player p (lock held). fadeInMs > 0: what played fades out
 * meanwhile (in the player's twin) */
static bool IsPlaying(u8 player);

static void PlayerStart(int p, SeqData* d, u32 fadeInMs, bool play)
{
    Player* pl = &sPlayers[p];
    Player* twin = &sPlayers[p + SEQ_PLAYERS];
    bool audible = pl->data != NULL && IsPlaying((u8)p);
    if (fadeInMs > 0 && audible)
    {
        KillPlayerVoices(p + SEQ_PLAYERS, false);
        *twin = *pl;
        twin->fadeStep = -1.0f / (fadeInMs * (AUDIO_SAMPLE_RATE / 1000.0f));
        for (int i = 0; i < SEQ_VOICES; i++)
            if (sVoices[i].s && sVoices[i].player == p)
                sVoices[i].player = (u8)(p + SEQ_PLAYERS);
    }
    else
        KillPlayerVoices(p, true);
    PlayerReset(pl, d);
    pl->playing = play && d != NULL;
    pl->fade = fadeInMs > 0 ? 0.0f : 1.0f;
    pl->fadeStep = fadeInMs > 0 ? 1.0f / (fadeInMs * (AUDIO_SAMPLE_RATE / 1000.0f)) : 0.0f;
    pl->tempoScale = 1.0f;
    for (int c = 0; c < SEQ_TRACKS; c++)
        pl->chanVol[c] = 1.0f;
}

static void PlayerEvents(int p)
{
    Player* pl = &sPlayers[p];
    const SeqData* d = pl->data;
    if (d == NULL || !pl->playing)
        return;
    while (pl->nextTempo < d->tempoCount && d->tempos[pl->nextTempo].tick <= pl->tick)
        pl->bpm = d->tempos[pl->nextTempo++].bpm;
    for (int t = 0; t < d->trackCount; t++)
    {
        const SeqTrack* tr = &d->tracks[t];
        TrackState* ts = &pl->tr[t];
        while (ts->next < tr->count && tr->ev[ts->next].tick <= pl->tick)
        {
            const SeqEvent* e = &tr->ev[ts->next++];
            switch (e->type)
            {
                case EV_NOTE:
                    if (pl->chanVol[t] > 0.0f) // a quiet track starts no notes (mute)
                        StartNote(p, t, ts->inst, e->a, e->b, pl->tick + (e->len ? e->len : 1));
                    break;
                case EV_INSTRUMENT: ts->inst = e->a; break;
                case EV_VOLUME: ts->volume = e->a; break;
                case EV_PAN: ts->pan = e->a; break;
                case EV_BEND: ts->bend = (s8)e->a; break;
                case EV_VIBRATO: ts->vibDepth = e->a, ts->vibRate = e->b; break;
                default: break;
            }
        }
    }
    // notes whose time is up
    for (int i = 0; i < SEQ_VOICES; i++)
    {
        Voice* v = &sVoices[i];
        if (v->s && v->player == p && v->offTick != HELD && v->offTick <= pl->tick && v->stage != 3 && !v->full)
            VoiceRelease(v, v->releaseMs);
    }
}

static void PlayerAdvance(int p, u32 frames)
{
    Player* pl = &sPlayers[p];
    const SeqData* d = pl->data;
    if (d == NULL)
        return;
    if (pl->fadeStep != 0.0f)
    {
        pl->fade += pl->fadeStep * frames;
        if (pl->fade >= 1.0f && pl->fadeStep > 0.0f)
        {
            pl->fade = 1.0f;
            pl->fadeStep = 0.0f;
        }
        else if (pl->fade <= 0.0f && pl->fadeStep < 0.0f)
        {
            pl->fade = 0.0f;
            pl->fadeStep = 0.0f;
            pl->playing = false;
            KillPlayerVoices(p, false);
            if (p >= SEQ_PLAYERS)
                pl->data = NULL; // the twin is done
            return;
        }
    }
    if (!pl->playing)
        return;
    pl->frac += pl->bpm * pl->tempoScale * 48.0f / 60.0f / AUDIO_SAMPLE_RATE * frames;
    if (pl->frac < 1.0f)
        return;
    u32 whole = (u32)pl->frac;
    pl->frac -= (f32)whole;
    pl->tick += whole;
    if (pl->tick < d->length)
        return;
    if (d->loop && d->length > 0)
    {
        // back to the start: notes still sounding keep their own end
        u32 over = pl->tick - d->length;
        for (int i = 0; i < SEQ_VOICES; i++)
        {
            Voice* v = &sVoices[i];
            if (v->s && v->player == p && v->offTick != HELD)
                v->offTick = v->offTick > d->length ? v->offTick - d->length : 0;
        }
        PlayerReset(pl, pl->data);
        pl->tick = over % d->length;
    }
    else
    {
        pl->playing = false; // the last notes ring out
        for (int i = 0; i < SEQ_VOICES; i++)
        {
            Voice* v = &sVoices[i];
            if (v->s && v->player == p && v->offTick != HELD && !v->full)
                VoiceRelease(v, v->releaseMs);
        }
    }
}

/* ---- mixing ------------------------------------------------------------------ */

static void VoiceGains(const Voice* v, f32* l, f32* r, f32* semis, f32* vibRate)
{
    const Player* pl = &sPlayers[v->player];
    const SeqData* d = pl->data;
    f32 g = v->velGain * pl->volume * pl->fade * MASTER * (d ? d->volume / 127.0f : 1.0f);
    f32 pan = 64.0f;
    *semis = 0.0f;
    *vibRate = 0.0f;
    if (v->track != NO_TRACK && v->track < SEQ_TRACKS)
    {
        const TrackState* ts = &pl->tr[v->track];
        f32 tv = ts->volume / 127.0f;
        g *= tv * tv * pl->chanVol[v->track];
        pan = ts->pan;
        *semis = ts->bend * (2.0f / 127.0f);
        if (ts->vibDepth)
        {
            *vibRate = ts->vibRate / 16.0f; // Hz
            *semis += sinf(v->vibPhase) * ts->vibDepth / 255.0f;
        }
    }
    f32 a = pan / 127.0f * 1.5707963f; // equal power
    *l = g * cosf(a) * 1.41421356f;
    *r = g * sinf(a) * 1.41421356f;
}

static void MixBlock(u32 frames)
{
    memset(sMix, 0, sizeof(sMix));
    for (int i = 0; i < SEQ_VOICES; i++)
    {
        Voice* v = &sVoices[i];
        if (v->s == NULL)
            continue;
        const SndSample* s = v->s;
        f32 gl, gr, semis, vibRate;
        VoiceGains(v, &gl, &gr, &semis, &vibRate);
        f32 step = semis != 0.0f ? v->step * powf(2.0f, semis / 12.0f) : v->step;
        if (vibRate > 0.0f)
        {
            v->vibPhase += 6.2831853f * vibRate * frames / AUDIO_SAMPLE_RATE;
            if (v->vibPhase > 6.2831853f)
                v->vibPhase -= 6.2831853f;
        }
        bool loops = s->loopStart >= 0;
        u32 end = loops ? s->loopEnd : s->frames;
        for (u32 f = 0; f < frames; f++)
        {
            if (v->pos >= end)
            {
                if (!loops)
                {
                    v->s = NULL;
                    break;
                }
                v->pos = (u32)s->loopStart + (v->pos - end) % (end - (u32)s->loopStart);
            }
            switch (v->stage)
            {
                case 0:
                    v->env += v->attackStep;
                    if (v->env >= 1.0f)
                        v->env = 1.0f, v->stage = 1;
                    break;
                case 1:
                    v->env -= v->decayStep;
                    if (v->env <= v->sustain)
                        v->env = v->sustain, v->stage = 2;
                    break;
                case 3:
                    v->env -= v->releaseStep;
                    break;
                default:
                    break;
            }
            if (v->env <= 0.0f && v->stage >= 2)
            {
                v->s = NULL; // let go and quiet, or sustain 0
                break;
            }
            const s16* p = &s->data[v->pos * s->channels];
            f32 x = s->channels == 2 ? ((p[0] + p[1]) + ((p[2] + p[3]) - (p[0] + p[1])) * v->frac) * 0.5f
                                     : p[0] + (p[1] - p[0]) * v->frac;
            x *= v->env;
            sMix[f * 2] += x * gl;
            sMix[f * 2 + 1] += x * gr;
            v->frac += step;
            u32 whole = (u32)v->frac;
            v->pos += whole;
            v->frac -= (f32)whole;
        }
    }
}

void Seq_Mix(s16* out, u32 frames)
{
    Ready();
    for (u32 done = 0; done < frames;)
    {
        u32 n = frames - done < BLOCK ? frames - done : BLOCK;
        for (int p = 0; p < SEQ_SLOTS; p++)
            PlayerEvents(p);
        MixBlock(n);
        for (u32 f = 0; f < n * 2; f++)
        {
            s32 x = out[done * 2 + f] + (s32)sMix[f];
            out[done * 2 + f] = (s16)(x > 32767 ? 32767 : x < -32768 ? -32768 : x);
        }
        for (int p = 0; p < SEQ_SLOTS; p++)
            PlayerAdvance(p, n);
        done += n;
    }
}

/* ---- housekeeping (main thread) ------------------------------------------------ */

static bool DataInUse(const SeqData* d)
{
    for (int p = 0; p < SEQ_SLOTS; p++)
        if (sPlayers[p].data == d)
            return true;
    return false;
}

void Seq_Update(void)
{
    AudioPlatform_Lock();
    for (int i = 0; i < SEQ_MAX_LOADED; i++)
        if (sLoaded[i] && !DataInUse(sLoaded[i]))
        {
            DataFree(sLoaded[i]);
            sLoaded[i] = NULL;
        }
    for (int i = 0; i < SEQ_MAX_SAMPLES; i++)
    {
        SeqSample* s = &sSamples[i];
        if (!s->path[0] || s->refs > 0)
            continue;
        bool used = false;
        for (int v = 0; v < SEQ_VOICES && !used; v++)
            used = sVoices[v].s == &s->s;
        if (!used)
        {
            Audio_FreeWav(&s->s);
            memset(s, 0, sizeof(*s));
        }
    }
    AudioPlatform_Unlock();
}

void Seq_UnloadAll(void)
{
    AudioPlatform_Lock();
    memset(sVoices, 0, sizeof(sVoices));
    for (int p = 0; p < SEQ_SLOTS; p++)
    {
        sPlayers[p].data = NULL;
        sPlayers[p].playing = false;
    }
    AudioPlatform_Unlock();
    Seq_Update();
}

u16 Seq_LoadedCount(void)
{
    u16 n = 0;
    for (int i = 0; i < SEQ_MAX_LOADED; i++)
        n += sLoaded[i] != NULL;
    return n;
}

u8 Seq_VoicesSounding(void)
{
    u8 n = 0;
    for (int i = 0; i < SEQ_VOICES; i++)
        n += sVoices[i].s != NULL;
    return n;
}

u32 Seq_SampleBytes(u16* count)
{
    u32 bytes = 0;
    u16 n = 0;
    for (int i = 0; i < SEQ_MAX_SAMPLES; i++)
        if (sSamples[i].path[0])
        {
            n++;
            bytes += (sSamples[i].s.frames + 1) * sSamples[i].s.channels * (u32)sizeof(s16);
        }
    if (count)
        *count = n;
    return bytes;
}

u32 Seq_Steals(void) { return sSteals; }

/* ---- the API ---------------------------------------------------------------------- */

static bool PlayLoaded(u8 player, SeqData* d, u32 fadeInMs, bool play)
{
    if (d == NULL)
        return false;
    AudioPlatform_Lock();
    Ready();
    Remember(d);
    PlayerStart(player, d, fadeInMs, play);
    AudioPlatform_Unlock();
    return true;
}

static bool PlayName(u8 player, const char* name, u32 fadeInMs, bool quiet)
{
    if (player >= SEQ_PLAYERS || name == NULL || name[0] == '\0')
        return false;
    Seq_Update(); // room for it
    return PlayLoaded(player, LoadFile(name, quiet), fadeInMs, true);
}

static void Stop(u8 player, u32 fadeOutMs)
{
    if (player >= SEQ_PLAYERS)
        return;
    AudioPlatform_Lock();
    Player* pl = &sPlayers[player];
    if (fadeOutMs == 0)
    {
        pl->playing = false;
        pl->fadeStep = 0.0f;
        KillPlayerVoices(player, true);
    }
    else if (pl->data)
        pl->fadeStep = -1.0f / (fadeOutMs * (AUDIO_SAMPLE_RATE / 1000.0f));
    AudioPlatform_Unlock();
}

static bool IsPlaying(u8 player)
{
    if (player >= SEQ_PLAYERS)
        return false;
    AudioPlatform_Lock();
    bool r = sPlayers[player].playing;
    for (int i = 0; i < SEQ_VOICES && !r; i++)
        r = sVoices[i].s && sVoices[i].player == player;
    AudioPlatform_Unlock();
    return r;
}

WEAK bool Audio_PlaySequence(u8 player, const char* name) { return PlayName(player, name, 0, false); }
WEAK bool Audio_PlaySequenceFadeIn(u8 player, const char* name, u32 fadeInMs)
{
    return PlayName(player, name, fadeInMs, false);
}
WEAK void Audio_StopSequence(u8 player) { Stop(player, 0); }
WEAK void Audio_FadeOutSequence(u8 player, u32 fadeOutMs) { Stop(player, fadeOutMs); }
WEAK bool Audio_IsSequencePlaying(u8 player) { return IsPlaying(player); }

WEAK void Audio_SetSequenceVolume(u8 player, f32 volume)
{
    if (player >= SEQ_PLAYERS)
        return;
    AudioPlatform_Lock();
    Ready();
    sPlayers[player].volume = volume < 0.0f ? 0.0f : volume;
    AudioPlatform_Unlock();
}

WEAK void Audio_SetSequenceTempo(u8 player, f32 scale)
{
    if (player >= SEQ_PLAYERS)
        return;
    AudioPlatform_Lock();
    sPlayers[player].tempoScale = scale < 0.05f ? 0.05f : scale;
    AudioPlatform_Unlock();
}

WEAK u32 Audio_GetSequenceTick(u8 player)
{
    if (player >= SEQ_PLAYERS)
        return 0;
    AudioPlatform_Lock();
    u32 t = sPlayers[player].tick;
    AudioPlatform_Unlock();
    return t;
}

WEAK void Audio_SetChannelVolume(u8 player, u8 channel, f32 volume)
{
    if (player >= SEQ_PLAYERS || channel >= SEQ_TRACKS)
        return;
    AudioPlatform_Lock();
    Ready();
    sPlayers[player].chanVol[channel] = volume < 0.0f ? 0.0f : volume;
    if (volume <= 0.0f)
        for (int i = 0; i < SEQ_VOICES; i++)
            if (sVoices[i].s && sVoices[i].player == player && sVoices[i].track == channel)
                VoiceRelease(&sVoices[i], 20);
    AudioPlatform_Unlock();
}

WEAK f32 Audio_GetChannelVolume(u8 player, u8 channel)
{
    if (player >= SEQ_PLAYERS || channel >= SEQ_TRACKS)
        return 0.0f;
    Ready();
    return sPlayers[player].chanVol[channel];
}

WEAK bool Audio_IsChannelEnabled(u8 player, u8 channel)
{
    if (player >= SEQ_PLAYERS || channel >= SEQ_TRACKS)
        return false;
    AudioPlatform_Lock();
    const Player* pl = &sPlayers[player];
    bool r = pl->playing && pl->data && channel < pl->data->trackCount && pl->data->tracks[channel].notes &&
             pl->chanVol[channel] > 0.0f;
    AudioPlatform_Unlock();
    return r;
}

int Seq_NoteOn(u8 player, int instrument, int pitch, int velocity)
{
    if (player >= SEQ_PLAYERS)
        return -1;
    AudioPlatform_Lock();
    Ready();
    Voice* v = StartNote(player, NO_TRACK, instrument, pitch, velocity, HELD);
    int handle = v ? (int)(v - sVoices) | ((int)v->gen << 8) : -1;
    AudioPlatform_Unlock();
    return handle;
}

void Seq_NoteOff(int handle)
{
    if (handle < 0)
        return;
    int i = handle & 0xFF;
    if (i >= SEQ_VOICES)
        return;
    AudioPlatform_Lock();
    Voice* v = &sVoices[i];
    if (v->s && v->gen == (u16)(handle >> 8) && !v->full)
        VoiceRelease(v, v->releaseMs);
    AudioPlatform_Unlock();
}

bool Seq_PlayData(u8 player, const void* data, u32 size, const char* name, bool play)
{
    if (player >= SEQ_PLAYERS || data == NULL)
        return false;
    Seq_Update();
    return PlayLoaded(player, DataParse((const u8*)data, size, name ? name : "song"), 0, play);
}

const char* Seq_Name(u8 player)
{
    if (player >= SEQ_PLAYERS || sPlayers[player].data == NULL)
        return "";
    return sPlayers[player].data->name;
}

/* ---- the game's music (music.c) ---------------------------------------------------- */

bool Seq_MusicPlay(const char* name, u32 fadeInMs, bool restart)
{
    AudioPlatform_Lock();
    const Player* pl = &sPlayers[SEQ_PLAYER_MUSIC];
    bool same = !restart && pl->data && strcmp(pl->data->name, name) == 0 && pl->playing && pl->fadeStep >= 0.0f;
    AudioPlatform_Unlock();
    if (same)
        return true;
    return PlayName(SEQ_PLAYER_MUSIC, name, fadeInMs, true);
}

void Seq_MusicStop(u32 fadeOutMs)
{
    Stop(SEQ_PLAYER_MUSIC, fadeOutMs);
}

bool Seq_MusicIsPlaying(void)
{
    AudioPlatform_Lock();
    const Player* pl = &sPlayers[SEQ_PLAYER_MUSIC];
    bool r = pl->data && pl->fadeStep >= 0.0f && (pl->playing || IsPlaying(SEQ_PLAYER_MUSIC));
    AudioPlatform_Unlock();
    return r;
}
