#pragma once

/* Wavs (Tools > Wavs): the game's table of sounds, GAME/tables/wav_table.h
 * (see include/wav.h). Import... makes wav, mp3 or ogg files 16-bit wavs in
 * assets/audio/sounds and adds a line for each: DEFINE_WAV(WAV_JUMP, jump,
 * 1.0f, WAV_ONCE). Hear them (with reverb), set volume and loop, copy the
 * Wav_Play line. The game knows new IDs after the rebuild. */

void WavEditor_Toggle(void);
bool WavEditor_IsOpen(void);
void WavEditor_Draw(void); // inside the ImGui frame (runs the editor's audio)

/* the editor's engine audio, for previews (Tools > Wavs, Tools > Music) */
void EditorAudio_Ensure(void);
