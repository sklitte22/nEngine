#include "music.h"
#include "audio_pack.h"

#include <stdio.h>
#include <string.h>

#if __has_include("tables/music_table.h")
#define NE_HAS_MUSIC 1
#endif

typedef struct MusicEntry
{
    const char* file;
    const char* title;
} MusicEntry;

static const MusicEntry sMusic[] = {
#ifdef NE_HAS_MUSIC
#define DEFINE_MUSIC(file, title) { #file, title },
#include "tables/music_table.h"
#undef DEFINE_MUSIC
#endif
    { NULL, NULL },
};

#define MUSIC_COUNT ((int)(sizeof(sMusic) / sizeof(sMusic[0])) - 1)

static char sCurrent[64]; // what Music_Play started last ("" = none)
static bool sFromPack;    // ... and the game's pack plays it

int Music_Count(void)
{
    return MUSIC_COUNT;
}

const char* Music_File(int index)
{
    return (index >= 0 && index < MUSIC_COUNT) ? sMusic[index].file : NULL;
}

const char* Music_Title(int index)
{
    return (index >= 0 && index < MUSIC_COUNT) ? sMusic[index].title : NULL;
}

int Music_Find(const char* file)
{
    for (int i = 0; file != NULL && i < MUSIC_COUNT; i++)
    {
        if (strcmp(sMusic[i].file, file) == 0)
            return i;
    }
    return -1;
}

/* the game's pack first (audio_pack.h), else assets/audio/music/<file>.wav */
static bool Music_Start(const char* file, u32 fadeInMs, bool restart)
{
    const AudioPack* pack = Game_AudioPack();
    if (pack != NULL && pack->musicPlay != NULL)
    {
        AudioPlatform_Lock();
        bool ours = pack->musicPlay(file, fadeInMs, restart);
        AudioPlatform_Unlock();
        if (ours)
        {
            AudioMusic_Stop(fadeInMs); // a .wav song that played: the pack's goes on now
            sFromPack = true;
            return true;
        }
    }
    if (AudioMusic_Play(file, fadeInMs, restart))
    {
        if (sFromPack && pack != NULL && pack->musicStop != NULL)
        {
            AudioPlatform_Lock();
            pack->musicStop(fadeInMs);
            AudioPlatform_Unlock();
        }
        sFromPack = false;
        return true;
    }
    Debug_Error("music %s: no assets/audio/music/%s.qoa or .wav%s", file, file, pack ? " (and not the pack's)" : "");
    return false;
}

void Music_Restart(const char* file)
{
    if (file == NULL || file[0] == '\0')
        return;
    bool ok = Music_Start(file, 0, true);
    snprintf(sCurrent, sizeof(sCurrent), "%s", ok ? file : "");
}

void Music_Play(const char* file, u32 fadeInMs)
{
    if (file == NULL || file[0] == '\0')
        return;
    if (strcmp(sCurrent, file) == 0 && Music_IsPlaying())
        return; // already playing: it goes on
    if (Music_Start(file, fadeInMs, false))
        snprintf(sCurrent, sizeof(sCurrent), "%s", file);
}

void Music_Stop(u32 fadeOutMs)
{
    const AudioPack* pack = Game_AudioPack();
    if (pack != NULL && pack->musicStop != NULL)
    {
        AudioPlatform_Lock();
        pack->musicStop(fadeOutMs);
        AudioPlatform_Unlock();
    }
    AudioMusic_Stop(fadeOutMs);
    sCurrent[0] = '\0';
}

bool Music_IsPlaying(void)
{
    const AudioPack* pack = Game_AudioPack();
    bool r = AudioMusic_IsPlaying();
    if (!r && pack != NULL && pack->musicIsPlaying != NULL)
    {
        AudioPlatform_Lock();
        r = pack->musicIsPlaying();
        AudioPlatform_Unlock();
    }
    return r;
}

const char* Music_Current(void)
{
    return (sCurrent[0] && Music_IsPlaying()) ? sCurrent : NULL;
}
