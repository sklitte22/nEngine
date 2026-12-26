#ifndef AUDIO_INTERNAL_H
#define AUDIO_INTERNAL_H

#include "audio.h"
#include "audio_pack.h"

/* ---- output (audio_platform.c) ----------------------------------------- */

void AudioPlatform_Init(void);
void AudioPlatform_Update(void);
void AudioPlatform_Shutdown(void);

/* ---- a sound in memory (audio.c) ----------------------------------------- */

typedef struct
{
    char name[64];  // as asked for ("jump"), "" = free slot
    s16* data;      // interleaved when stereo, + one frame for interpolation
    u32 frames;
    u8 channels;    // 1 or 2
    u32 rate;       // the wav's sample rate
    s32 loopStart;  // -1: none in the file
    u32 loopEnd;
    bool music;     // assets/audio/music (freed when the song changes)
} SndSample;

/* a .wav (assets/<rel>) read whole, for sequence.c; false: missing / bad (said why) */
bool Audio_ReadWav(const char* rel, SndSample* s);
void Audio_FreeWav(SndSample* s);

/* the stats' "last load" */
void Audio_NoteLoad(const char* name, u32 ms);

/* ---- streamed music: assets/audio/music/<name>.qoa (audio_stream.c) ------ */

typedef struct MusicStream MusicStream;
MusicStream* Stream_Open(const char* name); // NULL: no such .qoa (or a bad one)
void Stream_Close(MusicStream* s);          // main thread, no voice playing it
void Stream_Fill(MusicStream* s);           // main thread: reads ahead
bool Stream_NextFrame(MusicStream* s, s16* lr); // mixer: one frame (false: reading is behind)
SndSample* Stream_Info(MusicStream* s);     // name, rate, channels (data NULL)
u32 Stream_Underruns(const MusicStream* s);
u32 Stream_DecodeAll(const char* name, s16* pcm, u32 maxSamples); // tests

#endif
