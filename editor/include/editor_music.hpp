#pragma once

/* Music (Tools > Music): the game's music table, GAME/tables/music_table.h
 * Import... makes mp3/wav/ogg streamed .qoa songs in assets/audio/music.
 * (see include/music.h). Add songs from assets/audio/seq, give them titles,
 * order them, and hear them. A scene header picks its music from the table
 * (Scene Header > Music). The game uses a changed table after a rebuild (the
 * editor's auto reload). */

typedef struct EditorSceneHeader EditorSceneHeader;

void MusicEditor_Toggle(void);
bool MusicEditor_IsOpen(void);
void MusicEditor_Draw(void); // inside the ImGui frame

/* Scene Header > Music: keep what plays, silence, or a song of the table */
void MusicEditor_HeaderUI(EditorSceneHeader* hd);
