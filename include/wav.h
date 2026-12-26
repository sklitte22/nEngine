#ifndef WAV_H
#define WAV_H

/*
 * Wavs: the game's sounds by name, from a table.
 *
 *   Wav_Play(&this->actor.world.pos, 0.0f, WAV_JUMP);  // at the actor, dry
 *   Wav_Play(NULL, 0.5f, WAV_MENU_OPEN);               // everywhere (menus), some reverb
 *
 * The table is the game's tables/wav_table.h, one line per sound:
 *
 *   DEFINE_WAV(WAV_JUMP, jump, 1.0f, WAV_ONCE)
 *              ID        file volume WAV_ONCE / WAV_LOOP
 *
 * file = assets/audio/sounds/<file>.wav. The easy way: the editor's
 * Tools > Wavs: Import... takes wav, mp3 or ogg, makes it a 16-bit wav in
 * assets/audio/sounds and adds its line (the game knows a new ID after the
 * rebuild).
 *
 * pos: where it sounds (quieter far away, left/right of the camera), or NULL
 * for everywhere. The sound follows the pointer while it plays, so pass one
 * that stays valid, such as &actor->world.pos (stopped when the actor is
 * gone); not a Vec3f on the stack.
 * reverb: 0 = dry, 1 = a lot of room (Audio_SetReverb sets the room).
 *
 * A wav loads the first time it plays (a short hitch for a long one): play
 * big ones once while loading, or Wav_Preload them.
 */

#include "types.h"
#include <stdbool.h>

#define WAV_ONCE false
#define WAV_LOOP true // plays until Wav_Stop (or its actor is gone)

typedef enum WavId
{
#if __has_include("tables/wav_table.h")
#define DEFINE_WAV(id, file, volume, loop) id,
#include "tables/wav_table.h"
#undef DEFINE_WAV
#endif
    WAV_MAX
} WavId;

void Wav_Play(const Vec3f* pos, f32 reverb, WavId id);
/* volume 0..1 (times the table's), pitch 1 = as recorded (2 = an octave up) */
void Wav_PlayEx(const Vec3f* pos, f32 reverb, WavId id, f32 volume, f32 pitch);
void Wav_Stop(WavId id); // every voice of it
bool Wav_IsPlaying(WavId id);
void Wav_Preload(WavId id); // load it now, so the first play has no hitch
const char* Wav_File(WavId id); // "jump", NULL if not in the table

#endif
