#ifndef MUSIC_H
#define MUSIC_H

/* The game's music: tables/music_table.h lists the songs, one line each,
 * in the order the editor and the music player show them:
 *
 *   DEFINE_MUSIC(rivertown, "Rivertown")   // the file's name, its title
 *
 * A song is the game's pack's (audio_pack.h), or else the engine's:
 * assets/audio/seq/<file>.nseq (a song of notes from Tools > Sound Editor,
 * sequence.h), assets/audio/music/<file>.qoa (streamed; Tools > Music:
 * Import...) or <file>.wav.
 *
 * A scene header picks its music in the editor (Scene Header > Music): keep
 * what plays, silence, or a song from the table. The same song already playing
 * goes on through a scene change. Tools > Music in the editor edits the table;
 * the music player (debug builds: L + R + right, F7 on PC) plays any of them. */

#include "types.h"
#include <stdbool.h>

int Music_Count(void);
const char* Music_File(int index);  // the song's file name, or NULL
const char* Music_Title(int index); // its title, or NULL
int Music_Find(const char* file);   // its place in the table, or -1

/* a song by its file name; one already playing goes on (no restart) */
void Music_Play(const char* file, u32 fadeInMs);
void Music_Restart(const char* file); // from the start, even if it plays
void Music_Stop(u32 fadeOutMs);
const char* Music_Current(void); // the file playing, or NULL
bool Music_IsPlaying(void);       // a song sounds (the engine's or the pack's)

/* SceneHeader.musicMode */
typedef enum MusicMode
{
    MUSIC_KEEP,   // what plays goes on (nothing: silence)
    MUSIC_SET,    // SceneHeader.music
    MUSIC_SILENT, // stops the music
} MusicMode;

#endif
