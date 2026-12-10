#include "SOUND.H"
#include "SOUNDLOAD.H"
#include "SAVEGAME.H"
#include "GAMEEVENT.H"
#include "../src/compat/ps1_engines_bridge.h"
#include "../src/compat/siren_3do_bridge.h"
#include <dsound.h>
#include <stdio.h>
#include <stdlib.h>

static int failures, live, stops, plays;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

int g_bRaceSfxReady;
DWORD g_dwPlayerVoiceOffset;
BYTE g_abLocalPlayer[SAVE_STATE_BYTES];
char g_abRaceSelection[2];
HWND g_dwMainWindow;
int g_anCameraFrame[10];
DWORD g_aMixerRows[7][6];
SoundStreamTable g_SoundEffectTable;
IUnknown *g_pRacePrimaryBuffer;
void *g_pRacePrimaryFormat;

void InitializeRaceAudio(void);
void __fastcall ShutdownAudioOutput(int nReleaseStreams);
void PauseAudioStreams(void);
void ResumeAudioStreams(void);

enum { MASTER = 0, MUTED = 5, LOOPING = 3 };

static ULONG WINAPI release_buffer(IDirectSoundBuffer *buffer) { free(buffer); --live; return 0; }
static HRESULT WINAPI play_buffer(IDirectSoundBuffer *buffer, DWORD reserved, DWORD priority, DWORD flags)
{
    (void)buffer; (void)reserved; (void)priority;
    CHECK(flags == DSBPLAY_LOOPING);
    ++plays;
    return S_OK;
}
static HRESULT WINAPI stop_buffer(IDirectSoundBuffer *buffer) { (void)buffer; ++stops; return S_OK; }
static IDirectSoundBufferVtbl buffer_vtable = {.Release = release_buffer, .Play = play_buffer, .Stop = stop_buffer};
static IDirectSound device;

static IUnknown *new_buffer(void)
{
    IDirectSoundBuffer *buffer = calloc(1, sizeof *buffer);
    if (!buffer) exit(2);
    buffer->lpVtbl = &buffer_vtable;
    ++live;
    return (IUnknown *)buffer;
}

void CalculateAudioVolumes(void) {}
int __fastcall HandleMusicPlayback(HWND window, int course) { (void)window; (void)course; return 0; }
struct AudioEvent *DequeueAudioEvent(void) { return NULL; }
void ShutdownMidiMusic(void) {}
void rr95_ps1_engines_stop(void) {}
void rr95_ps1_engines_pause(bool paused) { (void)paused; }
void rr95_siren_3do_stop(void) {}
void rr95_siren_3do_pause(bool paused) { (void)paused; }

int __fastcall InitializeAudioPlayback(HWND window)
{
    (void)window;
    g_pRacePrimaryBuffer = new_buffer();
    g_pRacePrimaryFormat = GlobalLock(GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(WAVEFORMATEX)));
    return 0;
}

int LoadAudioSamples(void)
{
    for (unsigned i = 0; i < SOUND_EFFECT_SLOTS; ++i) {
        SoundEffect *track = GlobalLock(GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(SoundEffect)));
        if (!track) exit(2);
        track->pSoundBuffer = new_buffer();
        track->dwLooping = i < LOOPING;
        track->dwPlayFlags = DSBPLAY_LOOPING;
        g_SoundEffectTable.apTracks[i] = track;
    }
    return 0;
}

static void pause_and_resume(int expected)
{
    stops = plays = 0;
    PauseAudioStreams();
    CHECK(stops == expected);
    ResumeAudioStreams();
    CHECK(plays == expected);
}

int main(void)
{
    g_pDirectSound = (IUnknown *)&device;
    InitializeRaceAudio();
    CHECK(g_bRaceSfxReady && live == SOUND_EFFECT_SLOTS + 1);
    pause_and_resume(LOOPING);

    ShutdownAudioOutput(1);
    CHECK(!g_bRaceSfxReady && !live && !g_pRacePrimaryBuffer);
    g_aMixerRows[MASTER][MUTED] = 1;
    InitializeRaceAudio();
    CHECK(!g_bRaceSfxReady && !live);
    pause_and_resume(0);
    ShutdownAudioOutput(1);

    g_aMixerRows[MASTER][MUTED] = 0;
    InitializeRaceAudio();
    CHECK(g_bRaceSfxReady && live == SOUND_EFFECT_SLOTS + 1);
    pause_and_resume(LOOPING);
#if defined(_WIN64)
    SoundEffect *first = g_SoundEffectTable.apTracks[0];
    g_SoundEffectTable.apTracks[0] = NULL;
    pause_and_resume(LOOPING - 1);
    g_SoundEffectTable.apTracks[0] = first;
#endif
    ShutdownAudioOutput(1);
    CHECK(!g_bRaceSfxReady && !live);
    printf("race audio: %d failures\n", failures);
    return failures ? 1 : 0;
}
