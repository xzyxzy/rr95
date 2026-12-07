#ifndef SOUND_H
#define SOUND_H

#include <windows.h>
#include <unknwn.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

#pragma pack(push, 1)
typedef struct SoundEffect {
    BYTE *pSampleData; // 0x00, GlobalAlloc'd WAV data, freed once the buffer holds a copy
    DWORD dwSampleBytes; // 0x04
    WAVEFORMATEX *pWaveFormat; // 0x08, GlobalAlloc'd format, kept after a successful load
    DWORD dwPlayFlags; // 0x0c, flags of the last Play, which ResumeAudioStreams replays
    DWORD dwLooping; // 0x10, nonzero while a looping play runs; StopAudioStream and the other stops clear it, PauseAudioStreams leaves it set
    DWORD dwPaused; // 0x14, set when PauseAudioStreams stopped the loop
    DWORD dwUnused18; // 0x18
    DWORD dwUnused1C; // 0x1c
    DWORD dwUnused20; // 0x20
    IUnknown *pSoundBuffer; // 0x24: IDirectSoundBuffer COM interface
} SoundEffect;

#define SOUND_EFFECT_SLOTS 69

typedef struct SoundStreamTable {
    SoundEffect *apTracks[SOUND_EFFECT_SLOTS]; // 0x000
    BYTE bMidiLoaded; // 0x114
} SoundStreamTable;
#pragma pack(pop)
STATIC_ASSERT(sizeof(SoundEffect) == 0x28, SoundEffectSize);
STATIC_ASSERT(sizeof(SoundStreamTable) == 0x115, SoundStreamTableSize);

extern SoundStreamTable g_SoundEffectTable;
DWORD __fastcall ReleaseSoundBuffer(SoundEffect *pTrack);
void ReleaseSoundEffectStreams(void);
void ShutdownMidiMusic(void);

#endif
