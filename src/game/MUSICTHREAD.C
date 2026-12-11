#if defined(_WIN64)
#include "../compat/music_stream_native.h"
#endif
#include "../compat/hq_music_bridge.h"
#include "../compat/sound_mix_bridge.h"
// stop the music worker and optionally release DirectSound.
#include <windows.h>
#include "MUSICMSG.H"

// The initialized thread id at 0x004753f4 belongs beside the main-thread id in
// GAMEFREE.C, not ahead of the volume curve declared at 0x004636f0.
extern DWORD g_dwMusicThreadId;
extern HANDLE g_hMusicStreamThread;

extern HANDLE g_hAudioSyncSemaphore; // semaphore created and closed by GAMEFREE.C
extern UINT g_auMusicMessageIds[10];

void ShutdownDirectSoundDevice(void); // 0x00413c50, no arguments

// StopMusicThread @ 0x00402f50 -- __fastcall(CL = also shut down the device).
// Called by PlayVideoClip, StartRaceFromCourseSelect and CleanupGameSubsystems.
// Post stop and terminate, wait indefinitely for the semaphore, then close only
// the worker handle. Device shutdown is independent of whether a worker exists.
// FUNCTION: ROADRASH 0x00402f50
void __fastcall StopMusicThread(char bShutdownDevice)
{
    if (g_hMusicStreamThread) {
        PostThreadMessage(g_dwMusicThreadId, g_auMusicMessageIds[MUSIC_MSG_STOP], 0, 0);
        PostThreadMessage(g_dwMusicThreadId, g_auMusicMessageIds[MUSIC_MSG_TERMINATE], 0, 0);
        WaitForSingleObject(g_hAudioSyncSemaphore, INFINITE);
        CloseHandle(g_hMusicStreamThread);
        g_hMusicStreamThread = 0;
    }

    if (bShutdownDevice) {
        ShutdownDirectSoundDevice();
    }
}

// process-wide music-thread message identifiers.

extern UINT g_auMusicMessageIds[10];

#define MUSIC_MESSAGES_REGISTERED 10

// RegisterMusicThreadMessages @ 0x00402fc0 -- no arguments, declared __cdecl.
// InitializeGameSubsystems is the sole caller. The original initializes eleven
// local name pointers but registers only the first ten; Resume Read is omitted.
// FUNCTION: ROADRASH 0x00402fc0
void RegisterMusicThreadMessages(void)
{
    int nIndex;
    const char *apszNames[11] = {
        "Stop playing the song",
        "Play the song",
        "Play a new song",
        "Update the Volume and Pan",
        "Done playing the current song",
        "Terminate the Thread",
        "Thread Ended",
        "Update real time control",
        "Update Mute",
        "Suspend Read",
        "Resume Read"
    };

    for (nIndex = 0; nIndex < MUSIC_MESSAGES_REGISTERED; ++nIndex) {
        g_auMusicMessageIds[nIndex] = RegisterWindowMessage(apszNames[nIndex]);
    }
}

#include <mmsystem.h>
#include <unknwn.h>
#include <dsound.h>
#include <commctrl.h>
#include <string.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

#pragma pack(push, 1)
// The streaming state that OpenMusicStream clears as eighteen dwords.
#if !defined(_WIN64)
typedef struct MusicStream {
    WAVEFORMATEX *pwfx; // 0x00
    HMMIO hmmio; // 0x04
    MMCKINFO ckData; // 0x08
    MMCKINFO ckRiff; // 0x1c
    LPDIRECTSOUNDBUFFER pBuffer; // 0x30: second copy of g_pMusicBuffer, used by the timer
    DWORD dwBufferSize; // 0x34
    DWORD dwSegmentSize; // 0x38: one eleventh of the buffer
    DWORD dwNextWrite; // 0x3c
    BYTE bDonePlaying; // 0x40
    BYTE bFoundEnd; // 0x41
    BYTE abPad42[2]; // 0x42
    int nSegmentsLeft; // 0x44: silent segments still to write after the file ended
} MusicStream;
#endif

#pragma pack(pop)
#if defined(_WIN64)
STATIC_ASSERT(sizeof(DSBUFFERDESC) == 0x18 && offsetof(DSBUFFERDESC, lpwfxFormat) == 0x10, DSBUFFERDESCSize);
STATIC_ASSERT(sizeof(MusicStream) == 0x58 && offsetof(MusicStream, nSegmentsLeft) == 0x50, MusicStreamSize);
#else
STATIC_ASSERT(sizeof(DSBUFFERDESC) == 0x14, DSBUFFERDESCSize);
STATIC_ASSERT(sizeof(MusicStream) == 0x48, MusicStreamSize);
#endif

extern HWND g_dwMainWindow;

typedef HRESULT (WINAPI *CreateMusicBufferFn)(IUnknown *, DSBUFFERDESC *, LPDIRECTSOUNDBUFFER *, IUnknown *);
typedef HRESULT (WINAPI *StopPrimaryFn)(IUnknown *);

// Negated to a DirectSound attenuation; indexed from the last entry by -(volume * 128 / 100).
// Volume 100 reads index -1, the word before the table, as retail does.
#define MUSIC_VOLUME_STEPS 128
#define MUSIC_VOLUME_MAX 100
#define MUSIC_ATTENUATION(nVolume) \
    (-g_alMusicVolumeCurve[((nVolume) << 7) / -MUSIC_VOLUME_MAX + MUSIC_VOLUME_STEPS - 1])
// GLOBAL: ROADRASH 0x004636f0
LONG g_alMusicVolumeCurve[MUSIC_VOLUME_STEPS] = {
    0, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75,
    80, 85, 90, 95, 100, 106, 112, 118, 125, 131, 137, 143, 150, 156, 162, 178,
    175, 181, 187, 193, 200, 206, 212, 218, 225, 231, 237, 243, 250, 256, 262, 268,
    300, 306, 312, 318, 350, 356, 362, 368, 400, 406, 412, 418, 450, 456, 462, 468,
    500, 512, 525, 537, 550, 562, 575, 587, 600, 612, 625, 637, 650, 662, 675, 687,
    700, 719, 738, 757, 775, 794, 813, 832, 850, 875, 900, 925, 950, 975, 1000, 1025,
    1050, 1087, 1125, 1162, 1200, 1244, 1287, 1331, 1375, 1420, 1463, 1507, 1550, 1600, 1650, 1700,
    1750, 1812, 1875, 1938, 2000, 2125, 2250, 2375, 2500, 2650, 2800, 3025, 3250, 6000, 8000, 10000
};

// GLOBAL: ROADRASH 0x004638f0
DWORD g_bMusicMixerRunning = 0;
// GLOBAL: ROADRASH 0x004638f4
DWORD g_bMusicTimerActive = 0;
// 1 after a failed open, a muted start or any song switch, even one that succeeds. ResumeMusicStream and the two
// failed-switch exits clear it; CloseMusicStream releases the stream only while it is 0 and g_bMusicOpen is set.
// GLOBAL: ROADRASH 0x004638f8
DWORD g_bMusicStreamIdle = 0;
// GLOBAL: ROADRASH 0x004638fc
DWORD g_bMusicReadSuspended = 0;
// GLOBAL: ROADRASH 0x00463900
DWORD g_dwSongReady = 0;
// GLOBAL: ROADRASH 0x00463904
UINT g_uMusicTimer = 0;
// GLOBAL: ROADRASH 0x00463908
BYTE g_bMusicThreadDone = 0;
// GLOBAL: ROADRASH 0x0046390c
DWORD g_bMusicTimerBusy = 0;
extern int g_nStreamingSong;
extern BYTE g_bMusicOpen;
extern MusicStream g_MusicStream;
extern LPDIRECTSOUNDBUFFER g_pMusicBuffer;

extern DWORD g_dwMusicThreadId;
extern BYTE g_nDialogCursorDepth;
extern int g_dwCurrentSongIndex; // selected song, 0..13
extern DWORD g_aMixerRows[7][6];
// The music's two g_aMixerRows rows, and a row's level (0..100) and mute byte as dword indexes.
#define MIXER_ROW_MASTER 0
#define MIXER_ROW_SONG 1
#define MIXER_LEVEL 4
#define MIXER_MUTED 5
extern IUnknown *g_pDirectSound; // IDirectSound, defined in SOUND.C
extern IUnknown *g_pMusicPrimaryBuffer; // primary IDirectSoundBuffer, defined in SOUND.C

char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension);
int __fastcall OpenWaveFile(char *pszFileName, HMMIO *phmmioIn, WAVEFORMATEX **ppwfxInfo,
                            MMCKINFO *pckInRIFF);
int __fastcall StartWaveDataRead(HMMIO *phmmioIn, MMCKINFO *pckIn, MMCKINFO *pckInRIFF);
int __fastcall ReadWaveFile(HMMIO hmmioIn, UINT cbRead, BYTE *pbDest, MMCKINFO *pckIn,
                            UINT *cbActualRead);
int __fastcall CloseWaveFile(HMMIO *phmmio, WAVEFORMATEX **ppwfxSrc);

int __fastcall GetSongBandIndex(int nSong);
int __fastcall OpenMusicStream(const char *pszSong);
int StartMusicStream(void);
void CloseMusicStream(void);
void PauseMusicStream(void);
int ResumeMusicStream(void);
int __fastcall SwitchMusicSong(const char *pszSong);
void __fastcall ApplyMusicMuteBoxes(HWND hDlg);
void __fastcall ApplyMusicSliders(HWND hDlg);
void UpdateMusicVolume(void);
#if defined(_WIN64)
void CALLBACK MusicTimerProc(UINT uID, UINT uMsg, DWORD_PTR dwUser, DWORD_PTR dw1, DWORD_PTR dw2);
#else
void CALLBACK MusicTimerProc(UINT uID, UINT uMsg, DWORD dwUser, DWORD dw1, DWORD dw2);
#endif

enum {
    MUSIC_SONG_COUNT = 14,
    MUSIC_TIMER_MS = 50,
    MUSIC_TIMER_RESOLUTION = 10,
    MUSIC_SEGMENTS = 11,
    MUSIC_MASTER_MUTE_BOX = 3004,
    MUSIC_MASTER_SLIDER = 3003,
    MUSIC_SONG_MUTE_BOX = 3009,
    MUSIC_SONG_SLIDER = 3008
};

// MusicThreadProc @ 0x00403040 -- WINAPI thread procedure, lpParameter = main window (unused).
// Open and start the selected song, signal StartMusicThread, then serve the ten
// registered music messages until Terminate; signal the semaphore again on exit.
// FUNCTION: ROADRASH 0x00403040
DWORD WINAPI MusicThreadProc(LPVOID lpParameter)
{
    MSG msg;
    const char *apszSongs[MUSIC_SONG_COUNT] = {
        "HB_Trip", "HB_Pass", "MM_Dino", "P_Pansy", "P_Jessie", "P_Bridge", "SG_Rusty",
        "SG_Outsh", "SG_Kicks", "SG_Super", "SD_Train", "SD_Duel", "T_Teeth", "T_Auto"
    };

    g_dwSongReady = 0;
    g_bMusicThreadDone = 0;
    g_nStreamingSong = g_dwCurrentSongIndex;
    if (!OpenMusicStream(apszSongs[g_dwCurrentSongIndex])) {
        if ((BYTE)g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED] || (BYTE)g_aMixerRows[MIXER_ROW_SONG][MIXER_MUTED]) {
            g_bMusicStreamIdle = 1;
            g_bMusicOpen = 1;
            goto ready;
        }
        if (!StartMusicStream()) {
            g_bMusicOpen = 1;
            g_dwSongReady = 1;
            goto ready;
        }
    } else {
        g_bMusicStreamIdle = 1;
    }
    CloseMusicStream();
    g_bMusicOpen = 0;
ready:
    ReleaseSemaphore(g_hAudioSyncSemaphore, 1, 0);

    while (!g_bMusicThreadDone) {
        if (!GetMessage(&msg, 0, 0, 0)) {
            continue;
        }
        if (rr95_hq_music_refresh_menu(msg.message, apszSongs[g_nStreamingSong])) continue; if (g_auMusicMessageIds[MUSIC_MSG_STOP] == msg.message) {
            if (g_bMusicOpen) {
                PauseMusicStream();
            }
        } else if (g_auMusicMessageIds[MUSIC_MSG_PLAY] == msg.message) {
            if (g_bMusicOpen) {
                ResumeMusicStream();
            }
        } else if (g_auMusicMessageIds[MUSIC_MSG_SUSPEND_READ] == msg.message) {
            g_bMusicReadSuspended = 1;
        } else if (g_auMusicMessageIds[MUSIC_MSG_RESUME_READ] == msg.message) {
            g_bMusicReadSuspended = 0;
        } else if (g_auMusicMessageIds[MUSIC_MSG_VOLUME] == msg.message) {
            if (g_bMusicOpen) {
                UpdateMusicVolume();
            }
        } else if (g_auMusicMessageIds[MUSIC_MSG_SLIDERS] == msg.message) {
            if (g_bMusicOpen) {
                ApplyMusicSliders((HWND)msg.wParam);
            }
        } else if (g_auMusicMessageIds[MUSIC_MSG_MUTE_BOXES] == msg.message) {
            if (g_bMusicOpen) {
                ApplyMusicMuteBoxes((HWND)msg.wParam);
            }
        } else if (g_auMusicMessageIds[MUSIC_MSG_NEW_SONG] == msg.message) {
            if (g_bMusicOpen && g_dwCurrentSongIndex != g_nStreamingSong) {
                g_nStreamingSong = g_dwCurrentSongIndex;
                PostMessage(g_dwMainWindow, g_auMusicMessageIds[MUSIC_MSG_NEW_SONG],
                            GetSongBandIndex(g_dwCurrentSongIndex), g_dwCurrentSongIndex);
                if (SwitchMusicSong(apszSongs[g_nStreamingSong])) {
                    g_bMusicStreamIdle = 0;
                    g_bMusicOpen = 0;
                    CloseMusicStream();
                    g_bMusicThreadDone = 1;
                    ReleaseSemaphore(g_hAudioSyncSemaphore, 1, 0);
                    return 1;
                }
            }
        } else if (g_auMusicMessageIds[MUSIC_MSG_SONG_DONE] == msg.message) {
            if (g_bMusicOpen) {
                if (++g_nStreamingSong > MUSIC_SONG_COUNT - 1) {
                    g_nStreamingSong = 0;
                }
                g_dwCurrentSongIndex = g_nStreamingSong;
                g_nStreamingSong = g_dwCurrentSongIndex;
                PostMessage(g_dwMainWindow, g_auMusicMessageIds[MUSIC_MSG_NEW_SONG],
                            GetSongBandIndex(g_dwCurrentSongIndex), g_dwCurrentSongIndex);
                if (SwitchMusicSong(apszSongs[g_nStreamingSong])) {
                    g_bMusicStreamIdle = 0;
                    CloseMusicStream();
                    g_bMusicThreadDone = 1;
                    ReleaseSemaphore(g_hAudioSyncSemaphore, 1, 0);
                    return 1;
                }
            }
        } else if (g_auMusicMessageIds[MUSIC_MSG_TERMINATE] == msg.message) {
            CloseMusicStream();
            g_bMusicThreadDone = 1;
            ReleaseSemaphore(g_hAudioSyncSemaphore, 1, 0);
            return 0;
        }
    }
    ReleaseSemaphore(g_hAudioSyncSemaphore, 1, 0);
    return 0;
}

// GetSongBandIndex @ 0x004033b0 -- __fastcall(ECX = song 0..13); band 0..5 posted to the main window.
// Out-of-range songs return whatever EAX held, as in the original.
// FUNCTION: ROADRASH 0x004033b0
int __fastcall GetSongBandIndex(int nSong)
{
    switch (nSong) {
    case 0:
    case 1:
        return 0;
    case 2:
        return 1;
    case 3:
    case 4:
    case 5:
        return 2;
    case 6:
    case 7:
    case 8:
    case 9:
        return 3;
    case 10:
    case 11:
        return 4;
    case 12:
    case 13:
        return 5;
    }
}

// OpenMusicStream @ 0x00403420 -- __fastcall(ECX = song name); 0 on success, 1 on failure.
// Open Audio/Music/<name>.RRA (else .WAV), create an eleven-segment streaming buffer
// sized for sixteen seconds and prefill it from the file's data chunk.
// FUNCTION: ROADRASH 0x00403420
int __fastcall OpenMusicStream(const char *pszSong)
{
    DWORD dwBytes1;
    void *pAudio1;
    void *pAudio2;
    DSBUFFERDESC desc;
    UINT cbRead;
    DWORD dwBytes2;
    char *pszPath;

    pszPath = BuildAssetPath("Audio/Music/", pszSong, ".RRA");
    if (!pszPath) {
        pszPath = BuildAssetPath("Audio/Music/", pszSong, ".WAV");
    }
    memset(&g_MusicStream, 0, sizeof(g_MusicStream));
    if (!rr95_hq_music_open_wave(pszSong, pszPath, &g_MusicStream.hmmio, &g_MusicStream.pwfx, &g_MusicStream.ckRiff)) {
        if (g_MusicStream.pwfx->wFormatTag == WAVE_FORMAT_PCM
            && !rr95_music_wave_data(&g_MusicStream.hmmio, &g_MusicStream.ckData, &g_MusicStream.ckRiff, g_MusicStream.pwfx)) {
            g_MusicStream.dwBufferSize = g_MusicStream.pwfx->nAvgBytesPerSec << 4;
            g_MusicStream.dwSegmentSize = rr95_hq_music_segment_size(g_MusicStream.hmmio, g_MusicStream.dwBufferSize / MUSIC_SEGMENTS, g_MusicStream.pwfx->nBlockAlign);
            g_MusicStream.dwBufferSize = g_MusicStream.dwSegmentSize * MUSIC_SEGMENTS;
            memset(&desc, 0, sizeof(desc));
            desc.dwSize = sizeof(desc);
            desc.dwFlags = DSBCAPS_CTRLDEFAULT;
            desc.dwBufferBytes = rr95_hq_music_buffer_size(g_MusicStream.hmmio, g_MusicStream.dwBufferSize + 1);
            desc.lpwfxFormat = g_MusicStream.pwfx;
            if (!((CreateMusicBufferFn *)g_pDirectSound->lpVtbl)[3](g_pDirectSound, &desc, &g_pMusicBuffer, 0)) {
                g_MusicStream.pBuffer = g_pMusicBuffer;
                g_MusicStream.bFoundEnd = 0;
                g_MusicStream.nSegmentsLeft = 0;
                if (!g_pMusicBuffer->lpVtbl->Lock(g_pMusicBuffer, 0, g_MusicStream.dwBufferSize, &pAudio1,
                                                  &dwBytes1, &pAudio2, &dwBytes2, 0)) {
                    if (dwBytes1) {
                        if (!ReadWaveFile(g_MusicStream.hmmio, dwBytes1, pAudio1, &g_MusicStream.ckData, &cbRead)) rr95_music_wave_pad(pAudio1, cbRead, dwBytes1, g_MusicStream.pwfx->wBitsPerSample);
                    }
                    if (!g_pMusicBuffer->lpVtbl->Unlock(g_pMusicBuffer, pAudio1, dwBytes1, pAudio2, 0)) {
                        g_MusicStream.dwNextWrite = 0;
                        g_MusicStream.bDonePlaying = 0;
                        return 0;
                    }
                }
            }
            goto fail;
        }
        CloseWaveFile(&g_MusicStream.hmmio, &g_MusicStream.pwfx);
    }
fail:
    rr95_hq_music_open_failed(&g_MusicStream.hmmio, &g_MusicStream.pwfx, &g_pMusicBuffer, &g_MusicStream.pBuffer); return 1;
}

// StartMusicStream @ 0x004035f0 -- no arguments; 0 on success, 1 if Play fails.
// Rewind, apply the master x song level, loop the buffer and start the 50 ms refill timer.
// FUNCTION: ROADRASH 0x004035f0
int StartMusicStream(void)
{
    DWORD dwVolume = rr95_menu_music_level() * g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL]
                   / MUSIC_VOLUME_MAX;

    g_pMusicBuffer->lpVtbl->SetCurrentPosition(g_pMusicBuffer, 0);
    g_MusicStream.pBuffer->lpVtbl->SetCurrentPosition(g_MusicStream.pBuffer, 0);
    g_pMusicBuffer->lpVtbl->SetVolume(g_pMusicBuffer, -g_alMusicVolumeCurve[rr95_music_curve_index((int)dwVolume)]);
    if (!g_pMusicBuffer->lpVtbl->Play(g_pMusicBuffer, 0, 0, DSBPLAY_LOOPING)) {
        g_uMusicTimer = rr95_music_timer_start(MUSIC_TIMER_MS, MUSIC_TIMER_RESOLUTION, MusicTimerProc);
        if (g_uMusicTimer) {
            g_bMusicTimerActive = 1;
            g_bMusicMixerRunning = 1;
        }
        return 0;
    }
    return 1;
}

// CloseMusicStream @ 0x004036a0 -- no arguments.
// Kill the timer, then stop both buffers, close the file and release the stream buffer
// unless the stream is idle; the stream pointer is left dangling, as in the original.
// FUNCTION: ROADRASH 0x004036a0
void CloseMusicStream(void)
{
    int hqStream = rr95_hq_music_stream_active(g_MusicStream.hmmio); g_MusicStream.bDonePlaying = 1;
    if (g_bMusicTimerActive) {
        g_bMusicTimerActive = 0;
        rr95_music_timer_stop(g_uMusicTimer);
    }
    if ((!g_bMusicStreamIdle || hqStream) && g_bMusicOpen && g_pMusicBuffer) {
        g_pMusicBuffer->lpVtbl->Stop(g_pMusicBuffer);
        ((StopPrimaryFn *)g_pMusicPrimaryBuffer->lpVtbl)[18](g_pMusicPrimaryBuffer);
        CloseWaveFile(&g_MusicStream.hmmio, &g_MusicStream.pwfx);
        if (g_pMusicBuffer) {
            g_pMusicBuffer->lpVtbl->Release(g_pMusicBuffer); if (hqStream) { g_pMusicBuffer = 0; g_MusicStream.pBuffer = 0; }
        }
    }
}

// PauseMusicStream @ 0x00403720 -- no arguments; kill the timer and stop the buffer if running.
// FUNCTION: ROADRASH 0x00403720
void PauseMusicStream(void)
{
    if (g_bMusicMixerRunning) {
        if (g_bMusicTimerActive) {
            g_bMusicTimerActive = 0;
            rr95_music_timer_stop(g_uMusicTimer);
        }
        g_pMusicBuffer->lpVtbl->Stop(g_pMusicBuffer);
        g_bMusicMixerRunning = 0;
    }
}

// ResumeMusicStream @ 0x00403760 -- no arguments; 0 once playing again, else 1.
// Always clears the idle flag.
// FUNCTION: ROADRASH 0x00403760
int ResumeMusicStream(void)
{
    if (!g_bMusicMixerRunning && !g_pMusicBuffer->lpVtbl->Play(g_pMusicBuffer, 0, 0, DSBPLAY_LOOPING)) {
        g_uMusicTimer = rr95_music_timer_start(MUSIC_TIMER_MS, MUSIC_TIMER_RESOLUTION, MusicTimerProc);
        if (g_uMusicTimer) {
            g_bMusicTimerActive = 1;
            g_bMusicMixerRunning = 1;
            g_bMusicStreamIdle = 0;
            return 0;
        }
    }
    g_bMusicStreamIdle = 0;
    return 1;
}

// SwitchMusicSong @ 0x004037d0 -- __fastcall(ECX = song name); 0 on success, 1 on failure.
// Tear down the current stream, wait out any open dialog, then open and start the new song.
// FUNCTION: ROADRASH 0x004037d0
int __fastcall SwitchMusicSong(const char *pszSong)
{
    g_MusicStream.bDonePlaying = 1;
    if (g_bMusicTimerActive) {
        g_bMusicTimerActive = 0;
        rr95_music_timer_stop(g_uMusicTimer);
    }
    g_pMusicBuffer->lpVtbl->Stop(g_pMusicBuffer);
    g_bMusicStreamIdle = 1;
    CloseWaveFile(&g_MusicStream.hmmio, &g_MusicStream.pwfx);
    if (g_pMusicBuffer) {
        g_pMusicBuffer->lpVtbl->Release(g_pMusicBuffer);
        g_pMusicBuffer = 0;
    }
    while (g_nDialogCursorDepth) {
        Sleep(0);
    }
    if (OpenMusicStream(pszSong)) {
        g_bMusicStreamIdle = 1;
        g_bMusicOpen = 0;
        return 1;
    }
    StartMusicStream();
    return 0;
}

// ApplyMusicMuteBoxes @ 0x00403890 -- __fastcall(ECX = sound mixer dialog).
// Reads both mute check boxes with TBM_GETPOS (WM_USER), as in the original: a nonzero
// reply pauses the stream; two zeros resume it, or start it the first time.
// FUNCTION: ROADRASH 0x00403890
void __fastcall ApplyMusicMuteBoxes(HWND hDlg)
{
    LRESULT bMasterMuted = SendMessage(GetDlgItem(hDlg, MUSIC_MASTER_MUTE_BOX), TBM_GETPOS, 0, 0);
    LRESULT bSongMuted = SendMessage(GetDlgItem(hDlg, MUSIC_SONG_MUTE_BOX), TBM_GETPOS, 0, 0);

    if ((bSongMuted || bMasterMuted) && g_bMusicMixerRunning) {
        PauseMusicStream();
    } else if (!g_bMusicMixerRunning && !bSongMuted && !bMasterMuted) {
        if (g_dwSongReady) {
            ResumeMusicStream();
        } else if (!StartMusicStream()) {
            g_dwSongReady = 1;
        }
    }
}

// ApplyMusicSliders @ 0x00403930 -- __fastcall(ECX = sound mixer dialog).
// Set the stream volume from the live (inverted) song and master trackbars.
// FUNCTION: ROADRASH 0x00403930
void __fastcall ApplyMusicSliders(HWND hDlg)
{
    int nVolume = (MUSIC_VOLUME_MAX - SendMessage(GetDlgItem(hDlg, MUSIC_SONG_SLIDER), TBM_GETPOS, 0, 0))
                * (MUSIC_VOLUME_MAX - SendMessage(GetDlgItem(hDlg, MUSIC_MASTER_SLIDER), TBM_GETPOS, 0, 0))
                / MUSIC_VOLUME_MAX;

    g_pMusicBuffer->lpVtbl->SetVolume(g_pMusicBuffer, -g_alMusicVolumeCurve[rr95_music_curve_index(nVolume)]);
}

// UpdateMusicVolume @ 0x004039b0 -- no arguments.
// Pause or resume for the mute flags, then apply the stored master x song level.
// FUNCTION: ROADRASH 0x004039b0
void UpdateMusicVolume(void)
{
    DWORD dwVolume = rr95_menu_music_level() * g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL]
                   / MUSIC_VOLUME_MAX;

    if ((*(BYTE *)&g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED] || *(BYTE *)&g_aMixerRows[MIXER_ROW_SONG][MIXER_MUTED])
        && g_bMusicMixerRunning) {
        PauseMusicStream();
    } else if (!g_bMusicMixerRunning && !(*(BYTE *)&g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED] ||
                                          *(BYTE *)&g_aMixerRows[MIXER_ROW_SONG][MIXER_MUTED])) {
        ResumeMusicStream();
    }
    g_pMusicBuffer->lpVtbl->SetVolume(g_pMusicBuffer, -g_alMusicVolumeCurve[rr95_music_curve_index((int)dwVolume)]);
}

// MusicTimerProc @ 0x00403a30 -- timeSetEvent callback, RET 0x14.
// Refill the segment behind the play cursor from the file; after the file ends,
// write silence until the tail has played, then post Done Playing once.
// A failed GetCurrentPosition leaves the busy flag set, as in the original.
// FUNCTION: ROADRASH 0x00403a30
#if defined(_WIN64)
void CALLBACK MusicTimerProc(UINT uID, UINT uMsg, DWORD_PTR dwUser, DWORD_PTR dw1, DWORD_PTR dw2)
#else
void CALLBACK MusicTimerProc(UINT uID, UINT uMsg, DWORD dwUser, DWORD dw1, DWORD dw2)
#endif
{
    DWORD dwBytes1;
    void *pAudio1;
    UINT cbRead;
    DWORD dwPlay;
    DWORD dwBytes2;
    void *pAudio2;
    DWORD dwWrite;

    if (g_bMusicTimerBusy || g_bMusicReadSuspended) {
        return;
    }
    g_bMusicTimerBusy = 1;
    if (g_MusicStream.pBuffer->lpVtbl->GetCurrentPosition(g_MusicStream.pBuffer, &dwPlay, &dwWrite)) {
        return;
    }
    int songEnd = rr95_music_wave_end(g_MusicStream.hmmio, dwPlay); if (songEnd > 0) goto songFinished; if (g_MusicStream.dwNextWrite <= dwPlay && g_MusicStream.dwNextWrite + g_MusicStream.dwSegmentSize > dwPlay) {
        g_bMusicTimerBusy = 0;
        return;
    }
    if (g_MusicStream.bFoundEnd) {
        if (g_MusicStream.nSegmentsLeft) {
            if (--g_MusicStream.nSegmentsLeft >= 0
                && !g_MusicStream.pBuffer->lpVtbl->Lock(g_MusicStream.pBuffer, g_MusicStream.dwNextWrite,
                                                        g_MusicStream.dwSegmentSize, &pAudio1, &dwBytes1,
                                                        &pAudio2, &dwBytes2, 0)) {
                if (g_MusicStream.pwfx->wBitsPerSample == 8) {
                    memset(pAudio1, 0x80, dwBytes1);
                } else if (g_MusicStream.pwfx->wBitsPerSample == 16) {
                    memset(pAudio1, 0, dwBytes1);
                }
                g_MusicStream.pBuffer->lpVtbl->Unlock(g_MusicStream.pBuffer, pAudio1, dwBytes1, pAudio2, dwBytes2);
                g_MusicStream.dwNextWrite += g_MusicStream.dwSegmentSize;
                if (g_MusicStream.dwNextWrite >= g_MusicStream.dwBufferSize) {
                    g_MusicStream.dwNextWrite -= g_MusicStream.dwBufferSize;
                }
            }
            g_bMusicTimerBusy = 0;
            return;
        }
        songFinished: if (songEnd != 0 && !g_MusicStream.bDonePlaying) {
            g_MusicStream.bDonePlaying = 1;
            PostThreadMessage(g_dwMusicThreadId, g_auMusicMessageIds[MUSIC_MSG_SONG_DONE], 0, 0);
        }
        g_bMusicTimerBusy = 0;
        return;
    }
    if (!g_MusicStream.pBuffer->lpVtbl->Lock(g_MusicStream.pBuffer, g_MusicStream.dwNextWrite,
                                             g_MusicStream.dwSegmentSize, &pAudio1, &dwBytes1,
                                             &pAudio2, &dwBytes2, 0)) {
        if (dwBytes1 && !g_MusicStream.bDonePlaying
            && !ReadWaveFile(g_MusicStream.hmmio, dwBytes1, pAudio1, &g_MusicStream.ckData, &cbRead)
            && cbRead < dwBytes1) {
            if (g_MusicStream.pwfx->wBitsPerSample == 8) {
                memset((BYTE *)pAudio1 + cbRead, 0x80, dwBytes1 - cbRead);
            } else if (g_MusicStream.pwfx->wBitsPerSample == 16) {
                memset((BYTE *)pAudio1 + cbRead, 0, dwBytes1 - cbRead);
            }
            g_MusicStream.bFoundEnd = 1;
            if (g_MusicStream.dwNextWrite < dwPlay) {
                g_MusicStream.nSegmentsLeft = (g_MusicStream.dwNextWrite - dwPlay + g_MusicStream.dwBufferSize)
                    / g_MusicStream.dwSegmentSize;
            } else {
                g_MusicStream.nSegmentsLeft = (g_MusicStream.dwNextWrite - dwPlay) / g_MusicStream.dwSegmentSize;
            }
        }
        g_MusicStream.dwNextWrite += g_MusicStream.dwSegmentSize;
        if (g_MusicStream.dwNextWrite >= g_MusicStream.dwBufferSize) {
            g_MusicStream.dwNextWrite -= g_MusicStream.dwBufferSize;
        }
        g_MusicStream.pBuffer->lpVtbl->Unlock(g_MusicStream.pBuffer, pAudio1, dwBytes1, pAudio2, dwBytes2);
        g_bMusicTimerBusy = 0;
        return;
    }
    MessageBox(g_dwMainWindow, "Could not lock the DS Buffer", "Direct Sound Error", 0);
    g_bMusicTimerBusy = 0;
}
