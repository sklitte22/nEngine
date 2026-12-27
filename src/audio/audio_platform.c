/*
 * Sending the mixed sound (Audio_Mix: 32 kHz stereo s16) to the speakers.
 *
 *  PC / editor: a raylib AudioStream whose callback mixes on raylib's audio
 *               thread, as much as the sound card asks for: the frame rate
 *               (30 or 60) and a slow frame change nothing. We hand it
 *               48 kHz, upsampled here with cubic interpolation: left to
 *               itself it would convert the 32 kHz linearly, which dulls the
 *               highs a second time.
 *  Wii:         the audio interface's DMA, straight at 32 kHz (the Wii's DAC
 *               runs at 32 kHz too: nothing is resampled). A thread keeps a
 *               ring of buffers filled; the DMA interrupt moves to the next.
 *  3DS:         one ndsp channel of mixed 32 kHz stereo; a thread refills its
 *               wave buffers: on core 2 on a New 3DS, else on core 0 above the
 *               game's priority.
 *  Elsewhere, or if the hardware won't start (3DS without sdmc:/3ds/dspfirm.cdc):
 *               mixed in real time and thrown away, so Audio_GetStats still
 *               shows the cost.
 *
 * With a mixing thread, the game and the mixer share the audio state: every
 * public Audio_* function takes AudioPlatform_Lock (recursive).
 */
#include "audio_internal.h"
#include <stdio.h>

static char sOutputError[48];

const char* AudioPlatform_OutputError(void)
{
    return sOutputError;
}

/* ---- silent: mix at the speed of sound, throw it away ------------------- */

#if !defined(__PC__)
static u64 sSilentLastUs;
static u32 sSilentFrac; // microseconds * 32000 not yet a whole frame

static void Silent_Init(void)
{
    sSilentLastUs = AudioPlatform_TimeUs();
    sSilentFrac = 0;
}

static void Silent_Update(void)
{
    static s16 scratch[1024 * 2];
    u64 now = AudioPlatform_TimeUs();
    u64 us = now - sSilentLastUs;
    sSilentLastUs = now;
    if (us > 100000)
        us = 100000; // after a hitch: don't try to catch up more than 0.1 s

    u64 n = us * AUDIO_SAMPLE_RATE + sSilentFrac;
    u32 frames = (u32)(n / 1000000);
    sSilentFrac = (u32)(n % 1000000);
    while (frames > 0)
    {
        u32 k = frames > 1024 ? 1024 : frames;
        Audio_Mix(scratch, k);
        frames -= k;
    }
}
#endif

#if defined(__PC__)
#include <pthread.h>
#include <raylib.h>

#define PC_STREAM_FRAMES 1536 // per buffer half: 32 ms at 48 kHz
#define PC_OUT_RATE 48000     // = 3/2 of AUDIO_SAMPLE_RATE

static s16 sIn[176 * 2]; // mixed 32 kHz frames not yet used
static u32 sInPos, sInLen;
static f32 sHist[4][2];  // the last 4 input frames
static u32 sPhase;       // in thirds of an input frame, between sHist[1] and sHist[2]

static void PullInputFrame(void)
{
    if (sInPos >= sInLen)
    {
        Audio_Mix(sIn, 176);
        sInPos = 0;
        sInLen = 176;
    }
    for (int i = 0; i < 3; i++)
    {
        sHist[i][0] = sHist[i + 1][0];
        sHist[i][1] = sHist[i + 1][1];
    }
    sHist[3][0] = sIn[sInPos * 2 + 0];
    sHist[3][1] = sIn[sInPos * 2 + 1];
    sInPos++;
}

static void Upsample(s16* out, u32 frames)
{
    for (u32 f = 0; f < frames; f++)
    {
        while (sPhase >= 3)
        {
            PullInputFrame();
            sPhase -= 3;
        }
        f32 t = sPhase * (1.0f / 3.0f);
        for (int c = 0; c < 2; c++)
        {
            f32 a = sHist[0][c], b = sHist[1][c], cc = sHist[2][c], d = sHist[3][c];
            f32 s = b + 0.5f * t * (cc - a + t * (2.0f * a - 5.0f * b + 4.0f * cc - d + t * (3.0f * (b - cc) + d - a)));
            out[f * 2 + c] = (s16)(s > 32767.0f ? 32767.0f : (s < -32768.0f ? -32768.0f : s));
        }
        sPhase += 2; // 32 kHz in, 48 kHz out
    }
}

static AudioStream sStream;
static bool sStreamReady;
static bool sOwnDevice;

/* raylib's audio thread: the sound card wants frames now (48 kHz stereo s16) */
static void PcStreamCallback(void* buffer, unsigned int frames)
{
    Upsample((s16*)buffer, frames); // Audio_Mix takes the lock
}

/* The game (main thread) and the audio thread share the audio state. */
static pthread_mutex_t sLock;
static bool sLockReady;

static void PcLock_Init(void)
{
    if (sLockReady)
        return;
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    sLockReady = pthread_mutex_init(&sLock, &attr) == 0;
    pthread_mutexattr_destroy(&attr);
}

void AudioPlatform_Init(void)
{
    PcLock_Init();
    if (!IsAudioDeviceReady())
    {
        InitAudioDevice();
        sOwnDevice = true;
    }
    if (!IsAudioDeviceReady())
    {
        Debug_Log("Audio: no audio device");
        snprintf(sOutputError, sizeof(sOutputError), "no audio device");
        return;
    }

    SetAudioStreamBufferSizeDefault(PC_STREAM_FRAMES);
    sStream = LoadAudioStream(PC_OUT_RATE, 16, 2);
    sStreamReady = IsAudioStreamValid(sStream);
    if (sStreamReady)
    {
        SetAudioStreamCallback(sStream, PcStreamCallback);
        PlayAudioStream(sStream);
    }
}

void AudioPlatform_Update(void)
{
    // nothing: the audio thread pulls what it needs (PcStreamCallback)
}

void AudioPlatform_Shutdown(void)
{
    if (sStreamReady)
    {
        UnloadAudioStream(sStream);
        sStreamReady = false;
    }
    if (sOwnDevice)
    {
        CloseAudioDevice();
        sOwnDevice = false;
    }
}

bool AudioPlatform_HasOutput(void)
{
    return sStreamReady;
}

void AudioPlatform_Lock(void)
{
    if (!sLockReady)
        PcLock_Init(); // an Audio_* call before AudioPlatform_Init (the main thread: no race)
    if (sLockReady)
        pthread_mutex_lock(&sLock);
}

void AudioPlatform_Unlock(void)
{
    if (sLockReady)
        pthread_mutex_unlock(&sLock);
}

#elif defined(__WII__)
#include <gccore.h>
#include <string.h>
#include <ogc/audio.h>
#include <ogc/lwp.h>
#include <ogc/mutex.h>
#include <ogc/cache.h>
#include <ogc/machine/processor.h>

#define WII_FRAMES 512 // per buffer: 16 ms
#define WII_BUFFERS 4  // one playing, one queued in the DMA, two to fill ahead
#define WII_BYTES (WII_FRAMES * 4)

static s16 sWiiBuf[WII_BUFFERS][WII_FRAMES * 2] ATTRIBUTE_ALIGN(32);
static volatile u32 sWiiQueued; // the buffer last handed to the DMA
static volatile u32 sWiiAhead;  // filled buffers after it, not yet handed over
static volatile u32 sWiiUnderruns;
static lwpq_t sWiiQueue;
static lwp_t sWiiThread = LWP_THREAD_NULL;
static u8 sWiiStack[64 * 1024] ATTRIBUTE_ALIGN(32);
static volatile bool sWiiRun;
static bool sWiiOutput;
static mutex_t sLock;
static bool sLockReady;

void AudioPlatform_Lock(void)
{
    if (sLockReady)
        LWP_MutexLock(sLock);
}

void AudioPlatform_Unlock(void)
{
    if (sLockReady)
        LWP_MutexUnlock(sLock);
}

// interrupt: the DMA took the queued buffer; give it the next one
static void Wii_DmaCallback(void)
{
    if (sWiiAhead > 0)
    {
        sWiiQueued = (sWiiQueued + 1) % WII_BUFFERS;
        sWiiAhead--;
    }
    else
    {
        sWiiUnderruns++; // nothing ready: play the last one again
    }
    AUDIO_InitDMA((u32)sWiiBuf[sWiiQueued], WII_BYTES);
    LWP_ThreadSignal(sWiiQueue);
}

static void* Wii_Thread(void* arg)
{
    (void)arg;
    while (sWiiRun)
    {
        // the queued buffer and the one playing before it are taken
        while (sWiiAhead < WII_BUFFERS - 2 && sWiiRun)
        {
            u32 level;
            _CPU_ISR_Disable(level);
            u32 index = (sWiiQueued + 1 + sWiiAhead) % WII_BUFFERS; // stays put while the DMA moves on
            _CPU_ISR_Restore(level);

            Audio_Mix(sWiiBuf[index], WII_FRAMES);
            DCFlushRange(sWiiBuf[index], WII_BYTES);

            _CPU_ISR_Disable(level);
            sWiiAhead++;
            _CPU_ISR_Restore(level);
        }
        LWP_ThreadSleep(sWiiQueue);
    }
    return NULL;
}

void AudioPlatform_Init(void)
{
    if (!sLockReady)
    {
        LWP_MutexInit(&sLock, true);
        sLockReady = true;
    }
    Silent_Init();

    AUDIO_Init(NULL);
    AUDIO_SetDSPSampleRate(AI_SAMPLERATE_32KHZ);
    LWP_InitQueue(&sWiiQueue);

    memset(sWiiBuf, 0, sizeof(sWiiBuf));
    DCFlushRange(sWiiBuf, sizeof(sWiiBuf));
    sWiiQueued = 0;
    sWiiAhead = 0;
    sWiiRun = true;

    // above the game (main thread: 64), so the sound comes first
    if (LWP_CreateThread(&sWiiThread, Wii_Thread, NULL, sWiiStack, sizeof(sWiiStack), 80) < 0)
    {
        Debug_Log("Audio: no audio thread: silent");
        snprintf(sOutputError, sizeof(sOutputError), "no audio thread");
        sWiiThread = LWP_THREAD_NULL;
        sWiiRun = false;
        return;
    }
    AUDIO_RegisterDMACallback(Wii_DmaCallback);
    AUDIO_InitDMA((u32)sWiiBuf[0], WII_BYTES);
    AUDIO_StartDMA();
    sWiiOutput = true;
}

void AudioPlatform_Update(void)
{
    if (!sWiiOutput)
        Silent_Update();
}

void AudioPlatform_Shutdown(void)
{
    if (!sWiiOutput)
        return;
    AUDIO_StopDMA();
    AUDIO_RegisterDMACallback(NULL);
    sWiiRun = false;
    LWP_ThreadSignal(sWiiQueue);
    LWP_JoinThread(sWiiThread, NULL);
    LWP_CloseQueue(sWiiQueue);
    sWiiThread = LWP_THREAD_NULL;
    sWiiOutput = false;
}

bool AudioPlatform_HasOutput(void)
{
    return sWiiOutput;
}

#elif defined(__3DS__)
#include <3ds.h>
#include <string.h>

#define N3DS_FRAMES 640 // per wave buffer: 20 ms
#define N3DS_BUFFERS 3
#define N3DS_CHANNEL 0

static ndspWaveBuf sWave[N3DS_BUFFERS];
static s16* sWaveData; // in linear memory, for the DSP
static Thread sThread;
static LightEvent sEvent;
static volatile bool sRun;
static bool sNdspUp, sOutput;
static RecursiveLock sLock;
static bool sLockReady;

void AudioPlatform_Lock(void)
{
    if (sLockReady)
        RecursiveLock_Lock(&sLock);
}

void AudioPlatform_Unlock(void)
{
    if (sLockReady)
        RecursiveLock_Unlock(&sLock);
}

// each DSP frame (~5 ms)
static void N3ds_FrameCallback(void* data)
{
    (void)data;
    LightEvent_Signal(&sEvent);
}

static void N3ds_Thread(void* arg)
{
    (void)arg;
    while (sRun)
    {
        for (int i = 0; i < N3DS_BUFFERS; i++)
        {
            ndspWaveBuf* wb = &sWave[i];
            if (wb->status == NDSP_WBUF_DONE || wb->status == NDSP_WBUF_FREE)
            {
                Audio_Mix(wb->data_pcm16, N3DS_FRAMES);
                DSP_FlushDataCache(wb->data_pcm16, N3DS_FRAMES * 4);
                ndspChnWaveBufAdd(N3DS_CHANNEL, wb);
            }
        }
        LightEvent_Wait(&sEvent);
    }
}

void AudioPlatform_Init(void)
{
    if (!sLockReady)
    {
        RecursiveLock_Init(&sLock);
        sLockReady = true;
    }
    Silent_Init();

    Result rc = ndspInit();
    if (R_FAILED(rc))
    {
        // the DSP needs its firmware: sdmc:/3ds/dspfirm.cdc (made by "DSP1" on a real 3DS)
        FILE* f = fopen("sdmc:/3ds/dspfirm.cdc", "rb");
        if (f)
            fclose(f);
        snprintf(sOutputError, sizeof(sOutputError), f ? "ndspInit %08lX" : "no sdmc:/3ds/dspfirm.cdc", (unsigned long)rc);
        Debug_Error("Audio: %s: silent", sOutputError);
        return;
    }
    sNdspUp = true;

    sWaveData = (s16*)linearAlloc(N3DS_BUFFERS * N3DS_FRAMES * 4);
    if (!sWaveData)
    {
        Debug_Log("Audio: no linear memory: silent");
        snprintf(sOutputError, sizeof(sOutputError), "no linear memory");
        return;
    }
    memset(sWaveData, 0, N3DS_BUFFERS * N3DS_FRAMES * 4);

    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(N3DS_CHANNEL);
    ndspChnSetInterp(N3DS_CHANNEL, NDSP_INTERP_POLYPHASE); // 32000 -> the DSP's 32728 Hz
    ndspChnSetRate(N3DS_CHANNEL, (float)AUDIO_SAMPLE_RATE);
    ndspChnSetFormat(N3DS_CHANNEL, NDSP_FORMAT_STEREO_PCM16);
    float mix[12] = { 0 };
    mix[0] = mix[1] = 1.0f; // front left, front right
    ndspChnSetMix(N3DS_CHANNEL, mix);

    memset(sWave, 0, sizeof(sWave));
    for (int i = 0; i < N3DS_BUFFERS; i++)
    {
        sWave[i].data_pcm16 = sWaveData + i * N3DS_FRAMES * 2;
        sWave[i].nsamples = N3DS_FRAMES;
        sWave[i].status = NDSP_WBUF_FREE;
    }

    LightEvent_Init(&sEvent, RESET_ONESHOT);
    ndspSetCallback(N3ds_FrameCallback, NULL);
    sRun = true;

    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    prio = prio > 0x19 ? prio - 1 : 0x18; // a little above the game
    sThread = threadCreate(N3ds_Thread, NULL, 64 * 1024, prio, 2, false); // New 3DS: a core to itself
    if (!sThread)
        sThread = threadCreate(N3ds_Thread, NULL, 64 * 1024, prio, 0, false);
    if (!sThread)
    {
        Debug_Log("Audio: no audio thread: silent");
        snprintf(sOutputError, sizeof(sOutputError), "no audio thread");
        sRun = false;
        ndspSetCallback(NULL, NULL);
        return;
    }
    sOutput = true;
}

void AudioPlatform_Update(void)
{
    if (!sOutput)
        Silent_Update();
}

void AudioPlatform_Shutdown(void)
{
    if (sOutput)
    {
        sRun = false;
        LightEvent_Signal(&sEvent);
        threadJoin(sThread, U64_MAX);
        threadFree(sThread);
        sThread = NULL;
        ndspSetCallback(NULL, NULL);
        ndspChnWaveBufClear(N3DS_CHANNEL);
        sOutput = false;
    }
    if (sNdspUp)
    {
        ndspExit();
        sNdspUp = false;
    }
    if (sWaveData)
    {
        linearFree(sWaveData);
        sWaveData = NULL;
    }
}

bool AudioPlatform_HasOutput(void)
{
    return sOutput;
}

#else

/* no sound output here (tools, tests): mixed and thrown away */

void AudioPlatform_Init(void)
{
    Silent_Init();
}

void AudioPlatform_Update(void)
{
    Silent_Update();
}

void AudioPlatform_Shutdown(void)
{
}

bool AudioPlatform_HasOutput(void)
{
    return false;
}

void AudioPlatform_Lock(void)
{
}

void AudioPlatform_Unlock(void)
{
}

#endif

/* ---- clock -------------------------------------------------------------- */

#if defined(__WII__)
#include <ogc/lwp_watchdog.h>

u64 AudioPlatform_TimeUs(void)
{
    return ticks_to_microsecs(gettime());
}

#elif defined(__3DS__)
#include <3ds.h>

u64 AudioPlatform_TimeUs(void)
{
    return (u64)((double)svcGetSystemTick() / CPU_TICKS_PER_USEC);
}

#else
#include <time.h>

u64 AudioPlatform_TimeUs(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u64)ts.tv_sec * 1000000u + (u64)ts.tv_nsec / 1000u;
}

#endif
