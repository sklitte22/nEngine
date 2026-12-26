#pragma once

/* Sound Editor (Tools > Sound Editor): import wavs, make instruments from
 * them, write songs as tracks of commands (notes, rests, volume, loops ...)
 * and hear everything at once through the game's own audio engine.
 * Saves assets/audio/songs/<name>.nsong and writes what the game plays:
 * Audio_PlaySequence(player, "<name>"). */

void SoundEditor_Toggle(void);
bool SoundEditor_IsOpen(void);
void SoundEditor_Draw(void);      // every frame, inside the ImGui frame (keeps the audio running)
bool SoundEditor_WantsKeys(void); // the computer keyboard is a piano now: other shortcuts keep off

/* Tools > Music: plays assets/audio/seq/<name>.nseq on the BGM player (false: it could not load) */
bool SoundEditor_PreviewSequence(const char* name);
void SoundEditor_StopPreview(void);
bool SoundEditor_IsPreviewPlaying(void);
/* it calls Audio_Update every frame (else Tools > Wavs does) */
bool SoundEditor_AudioRunning(void);
