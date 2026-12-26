#ifndef SEQUENCE_H
#define SEQUENCE_H

/*
 * Sequenced music: songs made of notes and instruments, played by the engine
 * (src/audio/sequence.c) on every platform. Write them in the editor
 * (Tools > Sound Editor): import .wav samples or a .sf2 soundfont, make
 * instruments, write tracks of notes or import a .mid file. Save writes
 *
 *   assets/audio/songs/<name>.nsong   the song as the editor keeps it
 *   assets/audio/seq/<name>.nseq      what the game plays
 *
 * and the samples are in assets/audio/samples/. A song plays on one of four
 * players, so a few can sound at once (music, a jingle on top, ...):
 *
 *   Audio_PlaySequence(SEQ_PLAYER_MUSIC, "field");
 *   Audio_SetChannelVolume(SEQ_PLAYER_MUSIC, 2, 0.0f); // track 3 quiet
 *
 * Music_Play("field", 500) (music.h) plays it as the game's music on
 * SEQ_PLAYER_MUSIC, like any other song in tables/music_table.h.
 *
 * A channel is a track of the song (0 = the first track in the editor).
 * A game's own sound system (audio_pack.h) may bring its own versions of
 * these functions: the engine's are weak and give way to them.
 */

#include "types.h"
#include <stdbool.h>

#define SEQ_PLAYERS 4  // songs at once
#define SEQ_TRACKS 16  // tracks (channels) a song can have
#define SEQ_VOICES 32  // notes sounding at once, all players together

#define SEQ_PLAYER_MUSIC 0 // Music_Play uses this one
#define SEQ_PLAYER_SUB 1
#define SEQ_PLAYER_FANFARE 2
#define SEQ_PLAYER_EXTRA 3

/* ---- playing --------------------------------------------------------------- */
/* assets/audio/seq/<name>.nseq from the start; false if it is not there */
bool Audio_PlaySequence(u8 player, const char* name);
bool Audio_PlaySequenceFadeIn(u8 player, const char* name, u32 fadeInMs);
void Audio_StopSequence(u8 player);
void Audio_FadeOutSequence(u8 player, u32 fadeOutMs);
bool Audio_IsSequencePlaying(u8 player); // until its last note has died away
void Audio_SetSequenceVolume(u8 player, f32 volume); // 0..1 (and more)
void Audio_SetSequenceTempo(u8 player, f32 scale);   // 1 = as written, 2 = twice as fast
u32 Audio_GetSequenceTick(u8 player); // where it is: 48 ticks a beat, from the start

/* ---- its tracks ------------------------------------------------------------ */
void Audio_SetChannelVolume(u8 player, u8 channel, f32 volume); // 0 = quiet, 1 = as written
f32 Audio_GetChannelVolume(u8 player, u8 channel);
bool Audio_IsChannelEnabled(u8 player, u8 channel); // the song has this track and it plays notes

/* ---- notes of your own ------------------------------------------------------
 * Plays an instrument of the song loaded on a player (playing or stopped),
 * e.g. a melody the player character plays. pitch: MIDI numbers, 60 = C4.
 * Returns a handle for Seq_NoteOff, or -1. */
int Seq_NoteOn(u8 player, int instrument, int pitch, int velocity);
void Seq_NoteOff(int handle);

/* ---- for the editor ---------------------------------------------------------
 * A song from memory (an .nseq file's bytes, copied). It plays from its
 * start; play == false only loads it (for Seq_NoteOn). */
bool Seq_PlayData(u8 player, const void* data, u32 size, const char* name, bool play);
const char* Seq_Name(u8 player); // what the player has, "" none

/* ---- the engine's own use (audio.c, music.c) ------------------------------- */
void Seq_Mix(s16* out, u32 frames); // adds the sequences to out
void Seq_Update(void);              // main thread, once a frame: frees what is no longer used
void Seq_UnloadAll(void);
u16 Seq_LoadedCount(void);
u8 Seq_VoicesSounding(void);
u32 Seq_SampleBytes(u16* count);
u32 Seq_Steals(void); // notes cut short to make room (since start)
/* the game's music (music.c): assets/audio/seq/<name>.nseq on SEQ_PLAYER_MUSIC */
bool Seq_MusicPlay(const char* name, u32 fadeInMs, bool restart);
void Seq_MusicStop(u32 fadeOutMs);
bool Seq_MusicIsPlaying(void);

#endif
