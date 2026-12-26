/*
 * Sound Editor stand-in: the window only says what to use instead. A game's
 * audio pack can bring a real one: .cpp files in an "editor" folder inside the
 * game's audio_ pack folder are compiled into the editor, and their
 * SoundEditor_ functions replace these weak ones. Tools > Music previews
 * .qoa / .wav music through here too.
 */
#include "imgui.h"

#include "editor_sound.hpp"

extern "C"
{
#include "audio.h"
}

static bool sOpen;
static bool sAudioReady;

__attribute__((weak)) void SoundEditor_Toggle(void) { sOpen = !sOpen; }
__attribute__((weak)) bool SoundEditor_IsOpen(void) { return sOpen; }
__attribute__((weak)) bool SoundEditor_WantsKeys(void) { return false; }

__attribute__((weak)) bool SoundEditor_PreviewSequence(const char* name)
{
    if (!sAudioReady)
    {
        Audio_Init();
        sAudioReady = true;
    }
    return AudioMusic_Play(name, 0, true);
}

__attribute__((weak)) void SoundEditor_StopPreview(void)
{
    if (sAudioReady)
        AudioMusic_Stop(0);
}

__attribute__((weak)) bool SoundEditor_IsPreviewPlaying(void) { return sAudioReady && AudioMusic_IsPlaying(); }
__attribute__((weak)) bool SoundEditor_AudioRunning(void) { return sAudioReady; }

__attribute__((weak)) void SoundEditor_Draw(void)
{
    if (sAudioReady)
        Audio_Update();
    if (!sOpen)
        return;
    if (ImGui::Begin("Sound Editor", &sOpen))
        ImGui::TextWrapped("The Sound Editor writes sequences for an audio pack (a game folder named audio_*). "
                           "This game has none: play sounds with Sound_Play(\"name\") from assets/audio/sounds/<name>.wav "
                           "and music with Music_Play(\"name\") from assets/audio/music/<name>.wav.");
    ImGui::End();
}

