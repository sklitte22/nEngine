/*
 * Music streamed from a .qoa file: read a little at a time, decoded while it
 * plays, so a song of any length costs about 120 KB of memory.
 *
 * QOA ("Quite OK Audio", https://qoaformat.org) packs 16-bit sound into
 * about 3.2 bits a sample. A file is a header ("qoaf", samples per channel)
 * and frames of up to 5120 samples per channel; each frame carries its own
 * predictor state, so any frame can be decoded on its own (a loop jumps to
 * one). Written from the format's description.
 *
 * Loop: a trailer after the last frame, "nlop" + start + end (samples, big
 * endian), written by the editor (Tools > Music). None: the whole song.
 *
 * Two sides:
 *   main thread  Stream_Fill (Audio_Update): reads frames from the file into
 *                a ring, outside the audio lock (no file reading where the
 *                sound is mixed: on Wii and 3DS that is an interrupt)
 *   mixer        Stream_NextFrame: decodes a frame from the ring when it
 *                needs one, under the lock
 */
#include "audio_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QOA_SLICE_LEN 20
#define QOA_SLICES_PER_FRAME 256
#define QOA_FRAME_LEN (QOA_SLICE_LEN * QOA_SLICES_PER_FRAME) // 5120
#define QOA_MAX_CH 2
#define QOA_FRAME_MAX_BYTES (8 + 16 * QOA_MAX_CH + QOA_SLICES_PER_FRAME * 8 * QOA_MAX_CH)
#define STREAM_SLOTS 24 // frames read ahead: 24 * 0.16 s = almost 4 s

typedef struct
{
    u8 data[QOA_FRAME_MAX_BYTES];
    u32 size;
    u16 skip;  // samples to leave out at the start (a loop that starts in the frame)
    u16 limit; // samples to play (a loop that ends in the frame)
} StreamSlot;

struct MusicStream
{
    SndSample info;    // name, rate, channels: what the voices see
    FILE* file;
    u32 samples;       // per channel, the whole file
    u32 frameCount;
    u32 fullFrameBytes;
    u32 loopStart, loopEnd;

    // main thread
    u32 nextFrame;     // the next frame to read
    bool jumped;       // nextFrame is the loop's start (skip into it)
    bool readError;

    // shared (count under the lock)
    StreamSlot slots[STREAM_SLOTS];
    u32 readSlot, writeSlot, count;

    // mixer
    s16 pcm[QOA_FRAME_LEN * QOA_MAX_CH];
    u32 pcmPos, pcmLen; // frames
    u32 underruns;
};

static int sDequant[16][8];
static bool sTablesReady;

static void Tables(void)
{
    if (sTablesReady)
    {
        return;
    }
    static const f32 kRec[8] = { 0.75f, -0.75f, 2.5f, -2.5f, 4.5f, -4.5f, 7.0f, -7.0f };
    for (int s = 0; s < 16; s++)
    {
        f32 sf = roundf(powf((f32)(s + 1), 2.75f));
        for (int q = 0; q < 8; q++)
        {
            sDequant[s][q] = (int)roundf(sf * kRec[q]); // halves away from zero
        }
    }
    sTablesReady = true;
}

static u64 Be64(const u8* p)
{
    return ((u64)p[0] << 56) | ((u64)p[1] << 48) | ((u64)p[2] << 40) | ((u64)p[3] << 32) | ((u64)p[4] << 24) |
           ((u64)p[5] << 16) | ((u64)p[6] << 8) | (u64)p[7];
}

static u32 Be32(const u8* p)
{
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}

static u32 FrameBytes(u32 channels, u32 samples)
{
    u32 slices = (samples + QOA_SLICE_LEN - 1) / QOA_SLICE_LEN;
    return 8 + 16 * channels + slices * 8 * channels;
}

/* one frame -> pcm (interleaved), returns its samples per channel (0: bad) */
static u32 DecodeFrame(const u8* d, u32 size, u32 channels, s16* pcm)
{
    if (size < 8 + 16 * channels)
    {
        return 0;
    }
    u64 h = Be64(d);
    u32 ch = (u32)(h >> 56) & 0xff;
    u32 n = (u32)(h >> 16) & 0xffff;
    if (ch != channels || n == 0 || n > QOA_FRAME_LEN || FrameBytes(ch, n) > size)
    {
        return 0;
    }
    int hist[QOA_MAX_CH][4], weights[QOA_MAX_CH][4];
    const u8* p = d + 8;
    for (u32 c = 0; c < ch; c++)
    {
        u64 hv = Be64(p), wv = Be64(p + 8);
        p += 16;
        for (int i = 0; i < 4; i++)
        {
            hist[c][i] = (s16)(hv >> 48);
            hv <<= 16;
            weights[c][i] = (s16)(wv >> 48);
            wv <<= 16;
        }
    }
    for (u32 start = 0; start < n; start += QOA_SLICE_LEN)
    {
        u32 end = start + QOA_SLICE_LEN < n ? start + QOA_SLICE_LEN : n;
        for (u32 c = 0; c < ch; c++)
        {
            u64 slice = Be64(p);
            p += 8;
            int sf = (int)(slice >> 60) & 0xf;
            slice <<= 4;
            int* hi = hist[c];
            int* w = weights[c];
            for (u32 i = start; i < end; i++)
            {
                int pred = (w[0] * hi[0] + w[1] * hi[1] + w[2] * hi[2] + w[3] * hi[3]) >> 13;
                int dq = sDequant[sf][(slice >> 61) & 7];
                slice <<= 3;
                int r = pred + dq;
                r = r > 32767 ? 32767 : r < -32768 ? -32768 : r;
                pcm[i * ch + c] = (s16)r;
                int delta = dq >> 4;
                for (int k = 0; k < 4; k++)
                {
                    w[k] += hi[k] < 0 ? -delta : delta;
                }
                hi[0] = hi[1];
                hi[1] = hi[2];
                hi[2] = hi[3];
                hi[3] = r;
            }
        }
    }
    return n;
}

/* ---- main thread ------------------------------------------------------------ */

static bool ReadSlot(MusicStream* s, StreamSlot* slot)
{
    u32 k = s->nextFrame;
    u32 first = k * QOA_FRAME_LEN;
    u32 n = s->samples - first < QOA_FRAME_LEN ? s->samples - first : QOA_FRAME_LEN;
    u32 bytes = FrameBytes(s->info.channels, n);
    if (fseek(s->file, (long)(8 + k * s->fullFrameBytes), SEEK_SET) != 0 || fread(slot->data, 1, bytes, s->file) != bytes)
    {
        return false;
    }
    slot->size = bytes;
    slot->skip = (u16)(s->jumped && s->loopStart > first ? s->loopStart - first : 0);
    slot->limit = (u16)(s->loopEnd - first < n ? s->loopEnd - first : n);
    s->jumped = false;
    if (first + slot->limit >= s->loopEnd || k + 1 >= s->frameCount)
    {
        s->nextFrame = s->loopStart / QOA_FRAME_LEN; // around again
        s->jumped = true;
    }
    else
    {
        s->nextFrame = k + 1;
    }
    return true;
}

void Stream_Fill(MusicStream* s)
{
    if (s == NULL || s->readError)
    {
        return;
    }
    for (;;)
    {
        AudioPlatform_Lock();
        bool room = s->count < STREAM_SLOTS;
        u32 w = s->writeSlot;
        AudioPlatform_Unlock();
        if (!room)
        {
            return;
        }
        // the mixer never touches a slot that is not counted yet
        if (!ReadSlot(s, &s->slots[w]))
        {
            Debug_Error("music %s: could not read the file", s->info.name);
            s->readError = true;
            return;
        }
        AudioPlatform_Lock();
        s->writeSlot = (w + 1) % STREAM_SLOTS;
        s->count++;
        AudioPlatform_Unlock();
    }
}

MusicStream* Stream_Open(const char* name)
{
    char rel[128];
    snprintf(rel, sizeof(rel), "audio/music/%s.qoa", name);
    FILE* f = fopen(Engine_GetAssetPath(rel), "rb");
    if (f == NULL)
    {
        return NULL; // no stream: maybe a .wav
    }
    Tables();
    u8 head[16];
    if (fread(head, 1, 16, f) != 16 || memcmp(head, "qoaf", 4) != 0)
    {
        Debug_Error("music %s: not a .qoa file", rel);
        fclose(f);
        return NULL;
    }
    u32 samples = Be32(head + 4);
    u32 channels = head[8];
    u32 rate = ((u32)head[9] << 16) | ((u32)head[10] << 8) | head[11];
    if (samples == 0 || channels < 1 || channels > QOA_MAX_CH || rate < 4000 || rate > 96000)
    {
        Debug_Error("music %s: %u channels, %u Hz: only mono or stereo", rel, (unsigned)channels, (unsigned)rate);
        fclose(f);
        return NULL;
    }
    MusicStream* s = (MusicStream*)calloc(1, sizeof(MusicStream));
    if (s == NULL)
    {
        Debug_Error("music %s: out of memory", rel);
        fclose(f);
        return NULL;
    }
    snprintf(s->info.name, sizeof(s->info.name), "%s", name);
    s->info.channels = (u8)channels;
    s->info.rate = rate;
    s->info.music = true;
    s->info.loopStart = -1;
    s->file = f;
    s->samples = samples;
    s->frameCount = (samples + QOA_FRAME_LEN - 1) / QOA_FRAME_LEN;
    s->fullFrameBytes = FrameBytes(channels, QOA_FRAME_LEN);
    s->loopStart = 0;
    s->loopEnd = samples;

    // the loop trailer, after the frames
    long dataEnd = (long)(8 + (s->frameCount - 1) * s->fullFrameBytes +
                          FrameBytes(channels, samples - (s->frameCount - 1) * QOA_FRAME_LEN));
    u8 tr[12];
    if (fseek(f, dataEnd, SEEK_SET) == 0 && fread(tr, 1, 12, f) == 12 && memcmp(tr, "nlop", 4) == 0)
    {
        u32 a = Be32(tr + 4), b = Be32(tr + 8);
        if (a < b && b <= samples)
        {
            s->loopStart = a;
            s->loopEnd = b;
        }
    }
    u64 t0 = AudioPlatform_TimeUs();
    Stream_Fill(s); // the first seconds now: it starts at once
    u32 ms = (u32)((AudioPlatform_TimeUs() - t0) / 1000);
    if (s->readError)
    {
        Stream_Close(s);
        return NULL;
    }
    Audio_NoteLoad(name, ms);
    return s;
}

void Stream_Close(MusicStream* s)
{
    if (s == NULL)
    {
        return;
    }
    if (s->file != NULL)
    {
        fclose(s->file);
    }
    free(s);
}

/* ---- mixer (under the lock) -------------------------------------------------- */

/* one frame at the stream's rate into lr[2]; false: the reading is behind
 * (silence until it catches up) */
bool Stream_NextFrame(MusicStream* s, s16* lr)
{
    while (s->pcmPos >= s->pcmLen)
    {
        if (s->count == 0)
        {
            s->underruns++;
            lr[0] = lr[1] = 0;
            return false;
        }
        StreamSlot* slot = &s->slots[s->readSlot];
        u32 n = DecodeFrame(slot->data, slot->size, s->info.channels, s->pcm);
        u32 limit = slot->limit < n ? slot->limit : n;
        s->pcmPos = slot->skip < limit ? slot->skip : limit;
        s->pcmLen = limit;
        s->readSlot = (s->readSlot + 1) % STREAM_SLOTS;
        s->count--;
    }
    const s16* p = &s->pcm[s->pcmPos * s->info.channels];
    lr[0] = p[0];
    lr[1] = s->info.channels == 2 ? p[1] : p[0];
    s->pcmPos++;
    return true;
}

SndSample* Stream_Info(MusicStream* s)
{
    return &s->info;
}

u32 Stream_Underruns(const MusicStream* s)
{
    return s->underruns;
}

/* for tests: the whole file decoded, as the mixer would (pcm: samples * channels) */
u32 Stream_DecodeAll(const char* name, s16* pcm, u32 maxSamples)
{
    MusicStream* s = Stream_Open(name);
    if (s == NULL)
    {
        return 0;
    }
    u32 n = 0;
    s16 lr[2];
    s->loopStart = 0;
    s->loopEnd = s->samples;
    while (n < maxSamples && n < s->samples)
    {
        if (s->count == 0)
        {
            Stream_Fill(s);
        }
        if (!Stream_NextFrame(s, lr))
        {
            break;
        }
        pcm[n * s->info.channels] = lr[0];
        if (s->info.channels == 2)
        {
            pcm[n * 2 + 1] = lr[1];
        }
        n++;
    }
    Stream_Close(s);
    return n;
}
