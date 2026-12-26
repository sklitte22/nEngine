#ifndef AUDIO_H
#define AUDIO_H

/*
 * nengine audio: sounds and music from .wav files, the same on every platform.
 *
 *   sounds  assets/audio/sounds/<name>.wav   Sound_Play("jump"), Sound_PlayAt("door", &pos)
 *   music   assets/audio/music/<name>.qoa    Music_Play("field", 0) (music.h; streamed while it
 *           (or <name>.wav, read whole)      plays; Tools > Music: Import... makes one from mp3/wav)
 *   wavs    the game's table of sounds, by ID: Wav_Play(&pos, reverb, WAV_JUMP) (wav.h)
 *
 * A wav is 8 or 16-bit PCM, mono or stereo, at any sample rate. A loop is
 * read from the wav's "smpl" chunk (as most sound editors write it); music
 * without one loops whole, a sound without one plays once.
 *
 * Sounds at a place in the world (Sound_PlayAt) get quieter with distance and
 * are heard left or right of the camera (Audio_SetListener, once a frame). The
 * pointer is also who makes it: the sound follows it while it plays, so keep
 * it valid (e.g. &actor->world.pos: an actor's sounds stop when it is gone).
 *
 * A game can add its own sound system on top (audio_pack.h): its sound is
 * mixed under the engine's, and it can play the game's music itself.
 *
 * Mixing is the same C code everywhere; only sending the sound to the
 * speakers is per platform (audio_platform.c).
 */

#include "types.h"
#include <stdbool.h>

#define AUDIO_SAMPLE_RATE 32000 // the mix, stereo s16
#define SOUND_MAX_VOICES 24     // engine sounds at once (music is one of them)

/* Starts up audio (and the platform's sound output). */
void Audio_Init(void);
/* Call once per frame: feeds the platform's sound output. */
void Audio_Update(void);
void Audio_Shutdown(void);

/* Where sounds are heard from: the camera, once a frame. */
void Audio_SetListener(const Vec3f* eye, const Vec3f* at, const Vec3f* up);

/* ---- sounds: assets/audio/sounds/<name>.wav ------------------------------ */
void Sound_Play(const char* name);                 // everywhere (menus)
void Sound_PlayAt(const char* name, const Vec3f* pos); // at a place in the world
/* volume 0..1 (and more), pitch 1 = as recorded (2 = an octave up) */
void Sound_PlayEx(const char* name, const Vec3f* pos, f32 volume, f32 pitch);
/* all of it (wav.h and tools): reverb 0..1, loop 1 = loops, 0 = once,
 * -1 = as the wav says (its "smpl" loop) */
void Sound_Start(const char* name, const Vec3f* pos, f32 volume, f32 pitch, f32 reverb, int loop);
void Sound_Stop(const char* name);    // every voice of it
void Sound_StopAt(const Vec3f* pos);  // what pos makes (an actor that is gone)
void Sound_StopAll(void);             // all sounds (not the music)
bool Sound_IsPlaying(const char* name);
/* The room the reverb sounds like (wav.h: Wav_Play's reverb): room 0 = small,
 * 1 = a big hall; damping 0 = bright, 1 = dull (soft walls). Default 0.5, 0.5. */
void Audio_SetReverb(f32 room, f32 damping);
/* every sound pos makes, the engine's and a pack's (Actor_Kill calls it) */
void Audio_SourceGone(const Vec3f* pos);

/* ---- music (music.h plays a song through these, or through a pack) ------- */
/* assets/audio/music/<name>.wav: false if it is not there */
bool AudioMusic_Play(const char* name, u32 fadeInMs, bool restart);
void AudioMusic_Stop(u32 fadeOutMs);
bool AudioMusic_IsPlaying(void);
void AudioMusic_SetVolume(f32 volume); // 0..1, on top of the fade

/* What audio costs, for a debug display (L + R + ... , see Play_Update). */
typedef struct
{
    f32 cpuPercent;     // time spent mixing / time of sound mixed, over the last second
    f32 cpuPeakPercent; // the worst single mix of the last second
    u8 voices;          // sounding now
    u8 voicesPeak;      // most at once in the last second
    u32 voiceSteals;    // sounds cut short to make room for others (since start)
    u32 clipped;        // output samples that hit the s16 limit (since start): too loud
    u32 sampleBytes;    // sound data in memory
    u16 samples, fonts, sequences; // loaded (fonts and sequences: a pack's)
    u32 loadFailures;   // files missing / bad / out of memory (since start)
    bool musicStreamed; // the song is a .qoa read while it plays
    u32 streamUnderruns; // frames of silence: the reading fell behind (since start)
    u32 lastLoadMs;     // how long the last load took
    char lastLoad[32];  // ... and its name: a long one is a hitch in the game
    bool output;        // false: mixed but not heard
    char outputError[48]; // why not, if it should have been
    const char* pack;   // the game's sound system (audio_pack.h), or NULL
} AudioStats;
void Audio_GetStats(AudioStats* out);

/* Stops everything and forgets all loaded sounds (and a pack's data), so the
 * next play reads them again (e.g. after a file changed). */
void Audio_UnloadAll(void);

/* The mixer itself: fills frames of interleaved stereo s16. The platform code
 * calls this. */
void Audio_Mix(s16* out, u32 frames);

#endif
