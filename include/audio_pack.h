#ifndef AUDIO_PACK_H
#define AUDIO_PACK_H

/*
 * A game's own sound system on top of the engine's (audio.h): e.g. a
 * sequence player with its own instruments and sound effect banks. The game
 * gives the engine a table of functions:
 *
 *   const AudioPack* Game_AudioPack(void) { return &sMyPack; }
 *
 * (without one the engine's own weak Game_AudioPack says there is none). Any
 * function may be NULL. Every one is called with the audio lock held
 * (AudioPlatform_Lock), so a pack's own public functions take it too.
 *
 * Its sound is mixed first; the engine's sounds go on top. Music_Play asks the
 * pack first, and plays the engine's .wav music if the pack says no.
 */

#include "audio.h"

typedef struct AudioPack
{
    const char* name;
    void (*init)(void);     // after the engine's audio is up
    void (*shutdown)(void);
    void (*update)(void);   // once a game frame
    /* the mixing thread: fills out (frames of interleaved stereo s16) */
    void (*mix)(s16* out, u32 frames);
    /* a song of the game's (music.h): false = not one of the pack's */
    bool (*musicPlay)(const char* name, u32 fadeInMs, bool restart);
    void (*musicStop)(u32 fadeOutMs);
    bool (*musicIsPlaying)(void);
    void (*setListener)(const Vec3f* eye, const Vec3f* at, const Vec3f* up);
    void (*sourceGone)(const Vec3f* pos); // its sounds made by pos stop
    void (*unloadAll)(void);
    void (*getStats)(AudioStats* stats);  // its part (the engine adds its voices)
} AudioPack;

/* the game's pack, or NULL (the engine has a weak one that says NULL) */
const AudioPack* Game_AudioPack(void);

/* ---- what a pack may use ------------------------------------------------- */
void AudioPlatform_Lock(void); // recursive; held by every call above
void AudioPlatform_Unlock(void);
u64 AudioPlatform_TimeUs(void); // a clock in microseconds, for cost measurements
const char* AudioPlatform_OutputError(void);
bool AudioPlatform_HasOutput(void);
const char* Engine_GetAssetPath(const char* relative_path);
void Debug_Log(const char* format, ...);
void Debug_Error(const char* format, ...); // told once, shown on screen in debug builds

#endif
