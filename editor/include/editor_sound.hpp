#pragma once

/* Sound Editor (Tools > Sound Editor, sound_editor.cpp): import wavs and
 * soundfonts (.sf2), make instruments, write songs as tracks of commands
 * (notes, rests, volume, loops ...) or import MIDI, and hear everything at
 * once through the engine's own audio. Saves assets/audio/songs/<name>.nsong
 * and writes what the game plays, assets/audio/seq/<name>.nseq:
 * Music_Play("<name>", 0) or Audio_PlaySequence(player, "<name>") (sequence.h).
 * A game's audio pack can replace the window (its functions are weak). */

void SoundEditor_Toggle(void);
bool SoundEditor_IsOpen(void);
void SoundEditor_Draw(void);      // every frame, inside the ImGui frame (keeps the audio running)
bool SoundEditor_WantsKeys(void); // the computer keyboard is a piano now: other shortcuts keep off

/* Tools > Music: plays assets/audio/seq/<name>.nseq on the music player (false: it could not load) */
bool SoundEditor_PreviewSequence(const char* name);
void SoundEditor_StopPreview(void);
bool SoundEditor_IsPreviewPlaying(void);
/* it calls Audio_Update every frame (else Tools > Wavs does) */
bool SoundEditor_AudioRunning(void);
