#include "../compat/hq_effects_bridge.h"
#include <windows.h>
#include <unknwn.h>
#include <mmreg.h>
#include <msacm.h>
#include <string.h>
#include "SOUNDLOAD.H"

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

#include <dsound.h>

STATIC_ASSERT(sizeof(DSCAPS) == 0x60, DirectSoundCapsSize);
#if defined(_WIN64)
STATIC_ASSERT(sizeof(DSBUFFERDESC) == 0x18 && offsetof(DSBUFFERDESC, lpwfxFormat) == 0x10, DSBUFFERDESCSize);
#else
STATIC_ASSERT(sizeof(DSBUFFERDESC) == 0x14, DSBUFFERDESCSize);
#endif

typedef HRESULT (WINAPI *CreateSoundBufferFn)(IUnknown *, DSBUFFERDESC *, IUnknown **, IUnknown *);
typedef HRESULT (WINAPI *GetCapsFn)(IUnknown *, DSCAPS *);
typedef HRESULT (WINAPI *SetCooperativeLevelFn)(IUnknown *, HWND, DWORD);
typedef HRESULT (WINAPI *PlayFn)(IUnknown *, DWORD, DWORD, DWORD);
typedef HRESULT (WINAPI *SetFormatFn)(IUnknown *, WAVEFORMATEX *);

extern BYTE g_bNoSoundCardShown;
extern DWORD g_dwSoundChannels;

extern void *g_pMusicPrimaryFormat; // primary WAVEFORMATEX, defined in SOUND.C
extern IUnknown *g_pMusicPrimaryBuffer; // primary IDirectSoundBuffer, defined in SOUND.C

enum {
    DSSCL_PRIORITY_LEVEL = 2,
    DSBCAPS_PRIMARY = 0x1,
    DSBPLAY_LOOP = 0x1,
    MUSIC_SAMPLE_RATE = 22050,
    MUSIC_BITS = 8,
    STR_NO_SOUND_CAPTION = 451,
    STR_NO_SOUND_TEXT = 452,
    STR_PRIMARY_BUFFER_FAILED = 453
};

// InitializeDirectSound @ 0x00413b90 -- __fastcall(ECX = main window).
// Returns 0 with the device ready, setting the channel count when GetCaps succeeds, or 1 on
// failure; the error box shows only once. A failed cooperative level leaves the device unreleased,
// as in the original.
// FUNCTION: ROADRASH 0x00413b90
int __fastcall InitializeDirectSound(HWND hwnd)
{
    DSCAPS caps;

    if (!DirectSoundCreate(0, (LPDIRECTSOUND *)&g_pDirectSound, 0)
        && !((SetCooperativeLevelFn *)g_pDirectSound->lpVtbl)[6](g_pDirectSound, hwnd, DSSCL_PRIORITY_LEVEL)) {
        caps.dwSize = sizeof(caps);
        if (!((GetCapsFn *)g_pDirectSound->lpVtbl)[4](g_pDirectSound, &caps)) {
            if (caps.dwFlags) {
                g_dwSoundChannels = 2;
                return 0;
            }
            g_dwSoundChannels = 1;
        }
        return 0;
    }
    if (!g_bNoSoundCardShown) {
        ShowErrorMessage(g_pLocaleStrings[STR_NO_SOUND_CAPTION], g_pLocaleStrings[STR_NO_SOUND_TEXT]);
        g_bNoSoundCardShown = 1;
    }
    g_pDirectSound = 0;
    return 1;
}

extern IUnknown *g_pDirectSound;
extern void *g_pMusicPrimaryFormat;
extern IUnknown *g_pMusicPrimaryBuffer;
extern void *g_pRacePrimaryFormat;
extern IUnknown *g_pRacePrimaryBuffer;

// ShutdownDirectSoundDevice @ 0x00413c50 -- __cdecl.
// Release uses the common COM slot +8; locked blocks require GlobalHandle twice.
// FUNCTION: ROADRASH 0x00413c50
void ShutdownDirectSoundDevice(void)
{
    if (g_pMusicPrimaryBuffer) {
        g_pMusicPrimaryBuffer->lpVtbl->Release(g_pMusicPrimaryBuffer);
        g_pMusicPrimaryBuffer = 0;
    }
    if (g_pRacePrimaryBuffer) {
        g_pRacePrimaryBuffer->lpVtbl->Release(g_pRacePrimaryBuffer);
        g_pRacePrimaryBuffer = 0;
    }
    if (g_pDirectSound) {
        g_pDirectSound->lpVtbl->Release(g_pDirectSound);
        g_pDirectSound = 0;
    }
    if (g_pMusicPrimaryFormat) {
        GlobalUnlock(GlobalHandle(g_pMusicPrimaryFormat));
        GlobalFree(GlobalHandle(g_pMusicPrimaryFormat));
        g_pMusicPrimaryFormat = 0;
    }
    if (g_pRacePrimaryFormat) {
        GlobalUnlock(GlobalHandle(g_pRacePrimaryFormat));
        GlobalFree(GlobalHandle(g_pRacePrimaryFormat));
        g_pRacePrimaryFormat = 0;
    }
}

// InitializeAudioFormat @ 0x00413d10 -- __fastcall(ECX = main window, unused).
// Build 22050 Hz 8-bit PCM, create the looping primary buffer and set its format.
// Returns 0 on success, 1 without a device, 2 after an error box.
// FUNCTION: ROADRASH 0x00413d10
int __fastcall InitializeAudioFormat(HWND hwnd)
{
    DWORD cbFormat;
    DSBUFFERDESC desc;

    if (!g_pDirectSound) {
        return 1;
    }
    g_pMusicPrimaryFormat = 0;
    if (!acmMetrics(0, ACM_METRIC_MAX_SIZE_FORMAT, &cbFormat)) {
        g_pMusicPrimaryFormat = GlobalLock(GlobalAlloc(GMEM_ZEROINIT, cbFormat));
        if (g_pMusicPrimaryFormat) {
            ((WAVEFORMATEX *)g_pMusicPrimaryFormat)->wFormatTag = WAVE_FORMAT_PCM;
            ((WAVEFORMATEX *)g_pMusicPrimaryFormat)->nChannels = (WORD)g_dwSoundChannels;
            ((WAVEFORMATEX *)g_pMusicPrimaryFormat)->nSamplesPerSec = MUSIC_SAMPLE_RATE;
            ((WAVEFORMATEX *)g_pMusicPrimaryFormat)->nBlockAlign = (WORD)g_dwSoundChannels;
            ((WAVEFORMATEX *)g_pMusicPrimaryFormat)->nAvgBytesPerSec =
                ((WAVEFORMATEX *)g_pMusicPrimaryFormat)->nBlockAlign * ((WAVEFORMATEX *)g_pMusicPrimaryFormat)->nSamplesPerSec;
            ((WAVEFORMATEX *)g_pMusicPrimaryFormat)->wBitsPerSample = MUSIC_BITS;
            ((WAVEFORMATEX *)g_pMusicPrimaryFormat)->cbSize = 0;
            memset(&desc, 0, sizeof(desc));
            desc.dwSize = sizeof(desc);
            desc.dwFlags = DSBCAPS_PRIMARY;
            if (!((CreateSoundBufferFn *)g_pDirectSound->lpVtbl)[3](g_pDirectSound, &desc, &g_pMusicPrimaryBuffer, 0)
                && !((SetFormatFn *)g_pMusicPrimaryBuffer->lpVtbl)[14](g_pMusicPrimaryBuffer, (WAVEFORMATEX *)g_pMusicPrimaryFormat)) {
                ((PlayFn *)g_pMusicPrimaryBuffer->lpVtbl)[12](g_pMusicPrimaryBuffer, 0, 0, DSBPLAY_LOOP);
                return 0;
            }
        }
    }
    ShowErrorMessage(0, g_pLocaleStrings[STR_PRIMARY_BUFFER_FAILED]);
    g_pMusicPrimaryBuffer = 0;
    return 2;
}

enum { RACE_SOUND_RATE = 11025, RACE_SOUND_PRIMARY = DSBCAPS_PRIMARYBUFFER,
       RACE_SOUND_SECONDARY = DSBCAPS_STATIC | DSBCAPS_CTRLDEFAULT };

// InitializeAudioPlayback @ 0x00413e60 -- __fastcall(ECX = unused window); 11025-Hz race primary buffer.
// SetFormat failure emits both the specific error and the final localized error.
// FUNCTION: ROADRASH 0x00413e60
int __fastcall InitializeAudioPlayback(HWND hWindow)
{
    DWORD dwFormatBytes;
    DSBUFFERDESC desc;

    if (!g_pDirectSound) return 1;
    g_pRacePrimaryFormat = 0;
    if (!acmMetrics(0, ACM_METRIC_MAX_SIZE_FORMAT, &dwFormatBytes)) {
        g_pRacePrimaryFormat = GlobalLock(GlobalAlloc(GMEM_ZEROINIT, dwFormatBytes));
        if (g_pRacePrimaryFormat) {
            ((WAVEFORMATEX *)g_pRacePrimaryFormat)->wFormatTag = WAVE_FORMAT_PCM;
            ((WAVEFORMATEX *)g_pRacePrimaryFormat)->nChannels = (WORD)g_dwSoundChannels;
            ((WAVEFORMATEX *)g_pRacePrimaryFormat)->nSamplesPerSec = RACE_SOUND_RATE;
            ((WAVEFORMATEX *)g_pRacePrimaryFormat)->nBlockAlign = ((WAVEFORMATEX *)g_pRacePrimaryFormat)->nChannels;
            ((WAVEFORMATEX *)g_pRacePrimaryFormat)->wBitsPerSample = 8;
            ((WAVEFORMATEX *)g_pRacePrimaryFormat)->nAvgBytesPerSec =
                ((WAVEFORMATEX *)g_pRacePrimaryFormat)->nBlockAlign * ((WAVEFORMATEX *)g_pRacePrimaryFormat)->nSamplesPerSec;
            ((WAVEFORMATEX *)g_pRacePrimaryFormat)->cbSize = 0;
            memset(&desc, 0, sizeof(desc));
            desc.dwSize = sizeof(desc);
            desc.dwFlags = RACE_SOUND_PRIMARY;
            desc.lpwfxFormat = 0;
            if (!((RaceSoundCreateFn *)g_pDirectSound->lpVtbl)[3](g_pDirectSound, &desc, &g_pRacePrimaryBuffer, 0)) {
                if (!((RaceSoundFormatFn *)g_pRacePrimaryBuffer->lpVtbl)[14](g_pRacePrimaryBuffer, (WAVEFORMATEX *)g_pRacePrimaryFormat)) {
                    ((RaceSoundPlayFn *)g_pRacePrimaryBuffer->lpVtbl)[12](g_pRacePrimaryBuffer, 0, 0, 1);
                    return 0;
                }
                ShowErrorMessage("Error", "Could not set format");
            }
        }
    }
    ShowErrorMessage(0, g_pLocaleStrings[453]);
    g_pRacePrimaryBuffer = 0;
    return 2;
}

// LoadSoundEffect @ 0x00413fd0 -- __fastcall(ECX = path); loads a complete race WAV.
// LoadWaveFile's unused sample-count output still gets a slot; success frees
// pSampleData once the buffer holds a copy and keeps pWaveFormat.
// FUNCTION: ROADRASH 0x00413fd0
SoundEffect *__fastcall LoadSoundEffect(char *pszFilename)
{
    SoundEffect *pTrack;
    DWORD dwUnused; if ((pTrack = rr95_hq_effects_load(pszFilename)) != 0) return pTrack;

    if (pszFilename) {
        if ((pTrack = (SoundEffect *)GlobalLock(GlobalAlloc(GMEM_ZEROINIT, sizeof(SoundEffect)))) != 0) {
            pTrack->pSampleData = 0;
            pTrack->pWaveFormat = 0;
            pTrack->pSoundBuffer = 0;
            if (!LoadWaveFile(pszFilename, (UINT *)&pTrack->dwSampleBytes, &dwUnused,
                              &pTrack->pWaveFormat, &pTrack->pSampleData)
                && !InitializeSoundBuffer(pTrack) && pTrack->pSoundBuffer && pTrack->pSampleData) {
                GlobalFree(pTrack->pSampleData);
                pTrack->pSampleData = 0;
                pTrack->dwUnused1C = 0;
                pTrack->dwUnused20 = 0;
                pTrack->dwUnused18 = 0;
                return pTrack;
            }
        }
        if (pTrack) {
            ReleaseSoundBuffer(pTrack);
            if (pTrack->pWaveFormat) GlobalFree(pTrack->pWaveFormat);
            if (pTrack->pSampleData) GlobalFree(pTrack->pSampleData);
            GlobalUnlock(GlobalHandle(pTrack));
            GlobalFree(GlobalHandle(pTrack));
        }
    }
    ShowErrorMessage("Error loading wavefile", "File corrupt or doesn't exist");
    return 0;
}

#include "SOUND.H"

typedef HRESULT (WINAPI *SoundStopFn)(IUnknown *);

// ReleaseSoundEffectStreams @ 0x004140b0 -- __cdecl.
// Stop all 69 buffers before freeing any records; retail leaves the slots unchanged.
// FUNCTION: ROADRASH 0x004140b0
void ReleaseSoundEffectStreams(void)
{
    SoundEffect **ppTrack;
    SoundEffect **ppRelease;

#if defined(_WIN64)
    if (g_pRacePrimaryBuffer) ((SoundStopFn *)g_pRacePrimaryBuffer->lpVtbl)[18](g_pRacePrimaryBuffer);
#else
    ((SoundStopFn *)g_pRacePrimaryBuffer->lpVtbl)[18](g_pRacePrimaryBuffer);
#endif
    ppTrack = g_SoundEffectTable.apTracks;
    do {
        if (*ppTrack) {
            if ((*ppTrack)->pSoundBuffer && (*ppTrack)->pSoundBuffer->lpVtbl) {
                ((SoundStopFn *)(*ppTrack)->pSoundBuffer->lpVtbl)[18]((*ppTrack)->pSoundBuffer);
            }
        }
        ++ppTrack;
    } while (ppTrack < g_SoundEffectTable.apTracks + 69);

    ppRelease = g_SoundEffectTable.apTracks;
    do {
        if (*ppRelease) {
            (*ppRelease)->dwLooping = 0;
            ReleaseSoundBuffer(*ppRelease);
#if defined(_WIN64)
            GlobalFree((*ppRelease)->pWaveFormat); GlobalFree((*ppRelease)->pSampleData);
            GlobalUnlock(GlobalHandle(*ppRelease)); GlobalFree(GlobalHandle(*ppRelease)); *ppRelease = 0;
#else
            GlobalUnlock(GlobalHandle(*ppRelease));
            GlobalFree(GlobalHandle(*ppRelease));
#endif
        }
        ++ppRelease;
    } while (ppRelease < g_SoundEffectTable.apTracks + 69);
}

// ReleaseSoundBuffer @ 0x00414140 -- __fastcall(ECX = 0x28-byte track record).
// Slot 0x24 holds a DirectSound COM buffer.
// FUNCTION: ROADRASH 0x00414140
DWORD __fastcall ReleaseSoundBuffer(SoundEffect *pTrack)
{
    DWORD dwResult = 0;
    IUnknown *pBuffer = pTrack->pSoundBuffer;

    if (pBuffer) {
        dwResult = pBuffer->lpVtbl->Release(pBuffer);
        pTrack->pSoundBuffer = 0;
    }
    return dwResult;
}

typedef HRESULT (WINAPI *StreamStopFn)(IUnknown *);
typedef HRESULT (WINAPI *StreamStatusFn)(IUnknown *, DWORD *);
typedef HRESULT (WINAPI *StreamPlayFn)(IUnknown *, DWORD, DWORD, DWORD);
typedef HRESULT (WINAPI *StreamLongFn)(IUnknown *, LONG);

extern BYTE g_bSwapSpeakers;

// StopAudioStream @ 0x00414160 -- __fastcall(ECX = track); stops the buffer and clears dwLooping.
// FUNCTION: ROADRASH 0x00414160
void __fastcall StopAudioStream(SoundEffect *pTrack)
{
    IUnknown *pBuffer = pTrack->pSoundBuffer;

    ((StreamStopFn *)pBuffer->lpVtbl)[18](pBuffer);
    pTrack->dwLooping = 0;
}

// CheckAudioStreamStatus @ 0x00414180 -- __fastcall(ECX = track); EAX = 1 while playing,
// 0 when stopped, -1 when GetStatus fails.
// FUNCTION: ROADRASH 0x00414180
int __fastcall CheckAudioStreamStatus(SoundEffect *pTrack)
{
    DWORD dwStatus;

    if (!((StreamStatusFn *)pTrack->pSoundBuffer->lpVtbl)[9](pTrack->pSoundBuffer, &dwStatus))
        return (dwStatus & 1) == 1;
    return -1;
}

// ControlAudioStream @ 0x004141c0 -- __fastcall(ECX = track, EDX = frequency),
// stack = volume, pan, RET 8. Drives a looping buffer; volume is 0..0x4000 linear and
// becomes hundredths of a decibel. At -90 dB or quieter a running loop is stopped instead.
// FUNCTION: ROADRASH 0x004141c0
void __fastcall ControlAudioStream(SoundEffect *pTrack, int nFrequency, int nVolume, int nPan)
{
    IUnknown *pBuffer;

    if (pTrack) { nFrequency = rr95_hq_effects_frequency(pTrack, nFrequency);
        nVolume = nVolume * 10000 / 0x4000 - 10000;
        if (nVolume > 0) nVolume = 0;
        if (nVolume < -10000) nVolume = -10000;
        if (g_bSwapSpeakers) nPan = -nPan;
        if (nPan < -10000) nPan = -10000;
        if (nPan > 10000) nPan = 10000;
        if (nFrequency < 100) nFrequency = 100;
        if (nFrequency > 100000) nFrequency = 100000;
        if (nVolume > -9000) {
            pBuffer = pTrack->pSoundBuffer;
            ((StreamLongFn *)pBuffer->lpVtbl)[15](pBuffer, nVolume);
            pBuffer = pTrack->pSoundBuffer;
            ((StreamLongFn *)pBuffer->lpVtbl)[16](pBuffer, nPan);
            pBuffer = pTrack->pSoundBuffer;
            ((StreamLongFn *)pBuffer->lpVtbl)[17](pBuffer, nFrequency);
            if (!pTrack->dwLooping) {
                pBuffer = pTrack->pSoundBuffer;
                ((StreamPlayFn *)pBuffer->lpVtbl)[12](pBuffer, 0, 0, 1);
                pTrack->dwLooping = 1;
                pTrack->dwPlayFlags = 1;
            }
        } else if (pTrack->dwLooping == 1) {
            StopAudioStream(pTrack);
            pTrack->dwPlayFlags = 0;
        }
    }
}

// PlayAudioStream @ 0x004142c0 -- __fastcall(ECX = track, EDX = volume),
// stack = pan, frequency, play flags, RET 0xc. Starts a buffer that is not already
// playing and records the play flags in dwPlayFlags and dwLooping.
// FUNCTION: ROADRASH 0x004142c0
void __fastcall PlayAudioStream(SoundEffect *pTrack, int nVolume, int nPan, int nFrequency, DWORD dwFlags)
{
    IUnknown *pBuffer;

    if (pTrack && !CheckAudioStreamStatus(pTrack)) { nFrequency = rr95_hq_effects_frequency(pTrack, nFrequency);
        if (nFrequency < 100) nFrequency = 100;
        if (nFrequency > 100000) nFrequency = 100000;
        nVolume = nVolume * 10000 / 0x4000 - 10000;
        if (nVolume > 0) nVolume = 0;
        if (nVolume < -10000) nVolume = -10000;
        if (g_bSwapSpeakers) nPan = -nPan;
        if (nPan < -10000) nPan = -10000;
        if (nPan > 10000) nPan = 10000;
        pBuffer = pTrack->pSoundBuffer;
        ((StreamLongFn *)pBuffer->lpVtbl)[15](pBuffer, nVolume);
        pBuffer = pTrack->pSoundBuffer;
        ((StreamLongFn *)pBuffer->lpVtbl)[16](pBuffer, nPan);
        pBuffer = pTrack->pSoundBuffer;
        ((StreamLongFn *)pBuffer->lpVtbl)[17](pBuffer, nFrequency);
        pBuffer = pTrack->pSoundBuffer;
        ((StreamPlayFn *)pBuffer->lpVtbl)[12](pBuffer, 0, 0, dwFlags);
        pTrack->dwPlayFlags = dwFlags;
        pTrack->dwLooping = dwFlags;
    }
}

// InitializeSoundBuffer @ 0x00414390 -- __fastcall(ECX = track).
// The full payload is copied to the first locked span, irrespective of reported
// split sizes. Failure returns Release's count (often zero), not an HRESULT.
// FUNCTION: ROADRASH 0x00414390
DWORD __fastcall InitializeSoundBuffer(SoundEffect *pTrack)
{
    void *pFirst = 0, *pSecond = 0;
    DWORD dwFirstBytes, dwSecondBytes;
    DSBUFFERDESC desc;
    DWORD dwResult;

    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = RACE_SOUND_SECONDARY;
    desc.dwBufferBytes = pTrack->dwSampleBytes;
    desc.lpwfxFormat = pTrack->pWaveFormat;
    if (!((RaceSoundCreateFn *)g_pDirectSound->lpVtbl)[3](g_pDirectSound, &desc, &pTrack->pSoundBuffer, 0)) {
        if (!((RaceSoundLockFn *)pTrack->pSoundBuffer->lpVtbl)[11](pTrack->pSoundBuffer, 0,
                pTrack->dwSampleBytes, &pFirst, &dwFirstBytes, &pSecond, &dwSecondBytes, 0)) {
            memcpy(pFirst, pTrack->pSampleData, pTrack->dwSampleBytes);
            if (!((RaceSoundUnlockFn *)pTrack->pSoundBuffer->lpVtbl)[19](pTrack->pSoundBuffer,
                    pFirst, pTrack->dwSampleBytes, 0, 0)) {
                pFirst = 0;
                if (!((RaceSoundValueFn *)pTrack->pSoundBuffer->lpVtbl)[17](pTrack->pSoundBuffer,
                        pTrack->pWaveFormat->nSamplesPerSec)
                    && !((RaceSoundValueFn *)pTrack->pSoundBuffer->lpVtbl)[15](pTrack->pSoundBuffer, 0)
                    && !((RaceSoundValueFn *)pTrack->pSoundBuffer->lpVtbl)[16](pTrack->pSoundBuffer, 0)) return 0;
            }
        }
    }
    if (pFirst) {
        ((RaceSoundUnlockFn *)pTrack->pSoundBuffer->lpVtbl)[19](pTrack->pSoundBuffer,
                pFirst, pTrack->dwSampleBytes, 0, 0);
        pFirst = 0;
    }
    dwResult = (DWORD)E_FAIL;
    if (pTrack->pSoundBuffer) {
        pTrack->pSoundBuffer->lpVtbl->Release(pTrack->pSoundBuffer);
        pTrack->pSoundBuffer = 0;
    }
    return dwResult;
}

// ProcessAudioEvents @ 0x004351f0 folds the sound-table base back into the collision body; retail leaves
// the 40 bytes between them unused.

// SOUND's own block, ahead of its message literals, as in retail.
// GLOBAL: ROADRASH 0x004677d4
IUnknown *g_pDirectSound = 0;
// GLOBAL: ROADRASH 0x004677d8
BYTE g_bNoSoundCardShown = 0;

#include <windows.h>
#include <mmsystem.h>
#include <mmreg.h>
#include <string.h>

// The WAV prototype parameters stay unnamed to retain retail's register allocation with dsound.h.
#define WAVE_ERR_NO_MEMORY 0xe000
#define WAVE_ERR_CANNOT_OPEN 0xe100
#define WAVE_ERR_NOT_WAVE 0xe101
#define WAVE_ERR_CANNOT_READ 0xe102
#define WAVE_ERR_CORRUPT 0xe103

int __fastcall OpenWaveFile(char *, HMMIO *, WAVEFORMATEX **, MMCKINFO *);
int __fastcall StartWaveDataRead(HMMIO *, MMCKINFO *, MMCKINFO *);
int __fastcall ReadWaveFile(HMMIO, UINT, BYTE *, MMCKINFO *, UINT *);
int __fastcall CloseWaveFile(HMMIO *, WAVEFORMATEX **);

// OpenWaveFile @ 0x004144d0 -- __fastcall(ECX = path, EDX = HMMIO out), RET 8.
// Descend into RIFF/WAVE, read 'fmt ' into a GlobalAlloc'd WAVEFORMATEX and ascend.
// Returns 0, a WAVE_ERR_* code or an MMIO error; on error both outputs are cleared.
// FUNCTION: ROADRASH 0x004144d0
int __fastcall OpenWaveFile(char *pszFileName, HMMIO *phmmioIn, WAVEFORMATEX **ppwfxInfo,
                            MMCKINFO *pckInRIFF)
{
    HMMIO hmmioIn;
    MMCKINFO ckIn;
    PCMWAVEFORMAT pcmWaveFormat;
    WORD cbExtraAlloc;
    int nError;

    *ppwfxInfo = 0;
    nError = 0;
    hmmioIn = 0;

    if ((hmmioIn = mmioOpen(pszFileName, 0, MMIO_ALLOCBUF | MMIO_READ)) == 0) {
        nError = WAVE_ERR_CANNOT_OPEN;
        goto ERROR_READING_WAVE;
    }
    if ((nError = (int)mmioDescend(hmmioIn, pckInRIFF, 0, 0)) != 0) {
        goto ERROR_READING_WAVE;
    }
    if (pckInRIFF->ckid != FOURCC_RIFF || pckInRIFF->fccType != mmioFOURCC('W', 'A', 'V', 'E')) {
        nError = WAVE_ERR_NOT_WAVE;
        goto ERROR_READING_WAVE;
    }
    ckIn.ckid = mmioFOURCC('f', 'm', 't', ' ');
    if ((nError = (int)mmioDescend(hmmioIn, &ckIn, pckInRIFF, MMIO_FINDCHUNK)) != 0) {
        goto ERROR_READING_WAVE;
    }
    if (ckIn.cksize < (long)sizeof(PCMWAVEFORMAT)) {
        nError = WAVE_ERR_NOT_WAVE;
        goto ERROR_READING_WAVE;
    }
    if (mmioRead(hmmioIn, (HPSTR)&pcmWaveFormat, (long)sizeof(pcmWaveFormat)) != (long)sizeof(pcmWaveFormat)) {
        nError = WAVE_ERR_CANNOT_READ;
        goto ERROR_READING_WAVE;
    }
    if (pcmWaveFormat.wf.wFormatTag == WAVE_FORMAT_PCM) {
        cbExtraAlloc = 0;
    } else if (mmioRead(hmmioIn, (LPSTR)&cbExtraAlloc, (long)sizeof(cbExtraAlloc)) != (long)sizeof(cbExtraAlloc)) {
        nError = WAVE_ERR_CANNOT_READ;
        goto ERROR_READING_WAVE;
    }
    if ((*ppwfxInfo = GlobalAlloc(GMEM_FIXED, sizeof(WAVEFORMATEX) + cbExtraAlloc)) == 0) {
        nError = WAVE_ERR_NO_MEMORY;
        goto ERROR_READING_WAVE;
    }
    memcpy(*ppwfxInfo, &pcmWaveFormat, sizeof(pcmWaveFormat));
    (*ppwfxInfo)->cbSize = cbExtraAlloc;
    if (cbExtraAlloc != 0) {
        if (mmioRead(hmmioIn, (LPSTR)(((BYTE *)&(*ppwfxInfo)->cbSize) + sizeof(cbExtraAlloc)),
                     (long)cbExtraAlloc) != (long)cbExtraAlloc) {
            nError = WAVE_ERR_NOT_WAVE;
            goto ERROR_READING_WAVE;
        }
    }
    if ((nError = mmioAscend(hmmioIn, &ckIn, 0)) != 0) {
        goto ERROR_READING_WAVE;
    }
    goto TEMPCLEANUP;

ERROR_READING_WAVE:
    if (*ppwfxInfo != 0) {
        GlobalFree(*ppwfxInfo);
        *ppwfxInfo = 0;
    }
    if (hmmioIn != 0) {
        mmioClose(hmmioIn, 0);
        hmmioIn = 0;
    }

TEMPCLEANUP:
    *phmmioIn = hmmioIn;
    return nError;
}

// StartWaveDataRead @ 0x00414670 -- __fastcall(ECX = HMMIO *, EDX = data chunk), RET 4.
// Seek back to the RIFF body and descend into 'data'; a failed seek returns -1.
// FUNCTION: ROADRASH 0x00414670
int __fastcall StartWaveDataRead(HMMIO *phmmioIn, MMCKINFO *pckIn, MMCKINFO *pckInRIFF)
{
    int nError;

    if ((nError = mmioSeek(*phmmioIn, pckInRIFF->dwDataOffset + sizeof(FOURCC), SEEK_SET)) == -1) {
        goto ERROR_READING_WAVE;
    }
    pckIn->ckid = mmioFOURCC('d', 'a', 't', 'a');
    if ((nError = mmioDescend(*phmmioIn, pckIn, pckInRIFF, MMIO_FINDCHUNK)) != 0) {
        goto ERROR_READING_WAVE;
    }
    return 0;

ERROR_READING_WAVE:
    return nError;
}

// ReadWaveFile @ 0x004146c0 -- __fastcall(ECX = HMMIO, EDX = bytes wanted), RET 0xc.
// Copy up to the chunk's remaining bytes through the MMIO buffer, a run at a time.
// FUNCTION: ROADRASH 0x004146c0
int __fastcall ReadWaveFile(HMMIO hmmioIn, UINT cbRead, BYTE *pbDest, MMCKINFO *pckIn,
                            UINT *cbActualRead)
{
    MMIOINFO mmioinfoIn;
    int nError;
    UINT cT, cbDataIn, cbRun;

    if ((nError = mmioGetInfo(hmmioIn, &mmioinfoIn, 0)) != 0) {
        goto ERROR_CANNOT_READ;
    }
    cbDataIn = cbRead;
    if (cbDataIn > pckIn->cksize) {
        cbDataIn = pckIn->cksize;
    }
    pckIn->cksize -= cbDataIn;
    for (cT = 0; cT < cbDataIn; cT += cbRun) {
        if (mmioinfoIn.pchNext == mmioinfoIn.pchEndRead) {
            if ((nError = mmioAdvance(hmmioIn, &mmioinfoIn, MMIO_READ)) != 0) {
                goto ERROR_CANNOT_READ;
            }
            if (mmioinfoIn.pchNext == mmioinfoIn.pchEndRead) {
                nError = WAVE_ERR_CORRUPT;
                goto ERROR_CANNOT_READ;
            }
        }
        cbRun = mmioinfoIn.pchEndRead - mmioinfoIn.pchNext;
        if (cbRun > cbDataIn - cT) {
            cbRun = cbDataIn - cT;
        }
        memcpy(pbDest + cT, mmioinfoIn.pchNext, cbRun);
        mmioinfoIn.pchNext += cbRun;
    }
    if ((nError = mmioSetInfo(hmmioIn, &mmioinfoIn, 0)) != 0) {
        goto ERROR_CANNOT_READ;
    }
    *cbActualRead = cbDataIn;
    goto FINISHED_READING;

ERROR_CANNOT_READ:
    *cbActualRead = 0;

FINISHED_READING:
    return nError;
}

// CloseWaveFile @ 0x004147b0 -- __fastcall(ECX = HMMIO *, EDX = WAVEFORMATEX **).
// Free the format block and close the file, clearing both; always returns 0.
// FUNCTION: ROADRASH 0x004147b0
int __fastcall CloseWaveFile(HMMIO *phmmio, WAVEFORMATEX **ppwfxSrc)
{
    if (*ppwfxSrc != 0) {
        GlobalFree(*ppwfxSrc);
        *ppwfxSrc = 0;
    }
    if (*phmmio != 0) {
        mmioClose(*phmmio, 0);
        *phmmio = 0;
    }
    return 0;
}

// LoadWaveFile @ 0x004147f0 -- __fastcall(ECX = path, EDX = UINT size out), RET 0xc.
// Open the file, find 'data' and read the whole chunk into a GlobalAlloc'd block.
// pcSamples is never written; a failed GlobalAlloc still returns 0.
// FUNCTION: ROADRASH 0x004147f0
int __fastcall LoadWaveFile(char *pszFileName, UINT *cbSize, DWORD *pcSamples,
                            WAVEFORMATEX **ppwfxInfo, BYTE **ppbData)
{
    HMMIO hmmioIn;
    MMCKINFO ckInRiff;
    MMCKINFO ckIn;
    int nError;
    UINT cbActualRead;

    *ppbData = 0;
    *ppwfxInfo = 0;
    *cbSize = 0;

    if ((nError = OpenWaveFile(pszFileName, &hmmioIn, ppwfxInfo, &ckInRiff)) != 0) {
        goto ERROR_LOADING;
    }
    if ((nError = StartWaveDataRead(&hmmioIn, &ckIn, &ckInRiff)) != 0) {
        goto ERROR_LOADING;
    }
    if ((*ppbData = GlobalAlloc(GMEM_FIXED, ckIn.cksize)) == 0) {
        goto ERROR_LOADING;
    }
    if ((nError = ReadWaveFile(hmmioIn, ckIn.cksize, *ppbData, &ckIn, &cbActualRead)) != 0) {
        goto ERROR_LOADING;
    }
    *cbSize = cbActualRead;
    if (hmmioIn != 0) {
        mmioClose(hmmioIn, 0);
        hmmioIn = 0;
    }
    return nError;

ERROR_LOADING:
    if (*ppbData != 0) {
        GlobalFree(*ppbData);
        *ppbData = 0;
    }
    if (*ppwfxInfo != 0) {
        GlobalFree(*ppwfxInfo);
        *ppwfxInfo = 0;
    }
    if (hmmioIn != 0) {
        mmioClose(hmmioIn, 0);
        hmmioIn = 0;
    }
    return nError;
}
