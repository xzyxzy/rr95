#if defined(_WIN64)
#include "../compat/mids_native.h"
#endif
#include "../compat/race_music_bridge.h"
#include "../compat/cd_player_bridge.h"
// MIDI selection, stream lifetime, MIDS parsing, AWE banks and native song tables.
#include "MIDI.H"
#include "MIDIPLAY.H"
#include "MIDIASSET.H"
#include "ASSETFILE.H"
#include <stdlib.h>
#include <string.h>

// Native MIDI image @ 0x0046d894..0x0046d94f. The compiler emits the eleven
// shared song-name literals before this 0x50-byte initialized allocation.
DWORD GetMidiOutputVolume(void);

// HandleMusicPlayback @ 0x00433bb0 -- __fastcall(ECX = unused window, EDX =
// course) selects one of the first two tables. InitializeMusicSystem @
// 0x00434500 -- __fastcall(ECX = course) uses the third for the sound bank;
// its clown slot deliberately repeats Grunge5 instead of using Klown.

// InitializeMusicSystem writes the DWORD device-open flag; ShutdownMidiMusic
// @ 0x00433cf0 -- __cdecl reads it and frees the separately owned song pointer.
// GLOBAL: ROADRASH 0x0046d900
DWORD g_dwAweDeviceOpen = 0;
// GLOBAL: ROADRASH 0x0046d904
struct MidiSong *g_pMidiSong = 0;
// GLOBAL: ROADRASH 0x0046d908
char *g_apszCourseMidiNames[CLOWN_SONG + 1] = { "Grunge1", "Grunge2", "Grunge3", "Grunge4", "Grunge5", "Klown" };
// GLOBAL: ROADRASH 0x0046d920
char *g_apszCourseAweMidiNames[CLOWN_SONG + 1] = { "SbkGrng1", "SbkGrng2", "SbkGrng3", "SbkGrng4", "SbkGrng5", "Klown" };
// GLOBAL: ROADRASH 0x0046d938
char *g_apszCourseSoundBankNames[CLOWN_SONG + 1] = { "Grunge1", "Grunge2", "Grunge3", "Grunge4", "Grunge5", "Grunge5" };

#include "MIXERUI.H"
#include "SAVEGAME.H"
#include "MENUINPUT.H"
#include "PHONEFMT.H"

// HandleMusicPlayback @ 0x00433bb0 -- __fastcall(ECX = unused window, EDX = course).
// Player-name prefixes select the clown track. A mute is a successful return
// with the MIDI-loaded flag cleared. A missing MIDI path reports both errors.
// FUNCTION: ROADRASH 0x00433bb0
int __fastcall HandleMusicPlayback(HWND hWindow, int nCourse)
{
    char *pszName, *pszPath;

    if (!_strnicmp((char *)g_abLocalPlayer + PLAYER_NAME, "krusty", 6) ||
        !_strnicmp((char *)g_abLocalPlayer + PLAYER_NAME, "bozo", 4)) nCourse = CLOWN_SONG;
    if (rr95_cd_player_race_music(&nCourse)) return 0; if (*(BYTE *)&g_aMixerRows[0][5] | *(BYTE *)&g_aMixerRows[4][5]) {
        g_SoundEffectTable.bMidiLoaded = 0;
        return 0;
    }
    if (InitializeMusicSystem(nCourse)) pszName = g_apszCourseAweMidiNames[nCourse];
    else pszName = g_apszCourseMidiNames[nCourse];
    pszPath = BuildAssetPath("Audio/Music/", pszName, ".MID");
    if (pszPath) {
        if (!LoadAndPlayMidiSong(pszPath) && !midiOutSetVolume((HMIDIOUT)-1, GetMidiOutputVolume())) {
            g_SoundEffectTable.bMidiLoaded = 1;
            return 0;
        }
    } else {
        ShowErrorMessage(0, g_pLocaleStrings[448], pszName, ".MID");
    }
    ShowErrorMessage(0, g_pLocaleStrings[449], g_pLocaleStrings[450]);
    g_SoundEffectTable.bMidiLoaded = 0;
    return 1;
}


// GetMidiOutputVolume @ 0x00433cb0 -- __cdecl; duplicate the 8-bit MIDI level to both channels.
// Products wrap to DWORD before unsigned division, matching MUL/DIV in the image.
// FUNCTION: ROADRASH 0x00433cb0
DWORD GetMidiOutputVolume(void)
{
    DWORD dwLevel = (g_aMixerRows[4][4] * g_aMixerRows[0][4] / 100) * 255 / 100;
    return ((dwLevel << 16) | dwLevel) << 8;
}

// The command that closes the device AWE_OPEN_DEVICE opened.
enum { AWE_CLOSE_DEVICE = 0x66 };

// ShutdownMidiMusic @ 0x00433cf0 -- __cdecl.
// AWEMAN32 ordinal 2 is imported by ordinal, through the retail stdcall thunk.
// FUNCTION: ROADRASH 0x00433cf0
void ShutdownMidiMusic(void)
{
    rr95_race_music_stop();
#if defined(_WIN64)
    if (g_pMidiSong) {
        if (FreeMidiState(g_pMidiSong->pState)) return;
        g_SoundEffectTable.bMidiLoaded = 0;
#else
    if (g_SoundEffectTable.bMidiLoaded && g_pMidiSong) {
        StopMidiStream(g_pMidiSong->pState);
        FreeMidiState(g_pMidiSong->pState);
#endif
        free(g_pMidiSong);
        g_pMidiSong = 0;
    }
    if (g_dwAweDeviceOpen) {
        AweManager(g_dwAweDevice, AWE_UNLOAD_BANK, 1, 0);
        AweManager(g_dwAweDevice, AWE_UNLOAD_BANK, 2, 0);
        AweManager(g_dwAweDevice, AWE_CLOSE_DEVICE, 0, 0);
    }
}

// PauseMidiStream @ 0x00433d70 -- __cdecl.
// bPlaying changes only after a successful low-level pause.
// FUNCTION: ROADRASH 0x00433d70
void PauseMidiStream(void)
{
    if (g_pMidiSong && !HandleStreamPause(g_pMidiSong->pState))
        g_pMidiSong->bPlaying = 0;
}

// ResumeMidiStream @ 0x00433da0 -- __cdecl; requests looping on restart.
// FUNCTION: ROADRASH 0x00433da0
void ResumeMidiStream(void)
{
    if (g_pMidiSong && !StartMidiStream(g_pMidiSong->pState, MIDI_START_LOOP))
        g_pMidiSong->bPlaying = 1;
}

// FreeMidiState @ 0x00433dd0 -- __fastcall(ECX = MIDI stream state).
// Stop failure does not suppress freeing the payload or the local state block.
// FUNCTION: ROADRASH 0x00433dd0
DWORD __fastcall FreeMidiState(MidiState *pState)
{
    if (pState->dwSignature != MIDI_STATE_SIGNATURE) return MIDI_BAD_SIGNATURE;
#if defined(_WIN64)
    if (pState->hStream && StopMidiStream(pState)) return MIDI_WINMM_FAILED;
#else
    if (pState->hStream) StopMidiStream(pState);
#endif
    if (pState->pHeaders) {
        GlobalUnlock(GlobalHandle(pState->pHeaders));
        GlobalFree(GlobalHandle(pState->pHeaders));
    }
    pState->dwSignature = MIDI_FREED_SIGNATURE;
    LocalFree(pState);
    return 0;
}

// StartMidiStream @ 0x00433e30 -- __fastcall(ECX = 0x24-byte state, EDX = start flags).
// New streams prepare/output each variable-size MIDIHDR, then restart. Failures
// close only a stream opened in this call; an existing paused stream stays owned.
// Both looping-bit updates cast away volatile to share one flags read; clearing
// MIDI_PAUSED re-reads the field.
// FUNCTION: ROADRASH 0x00433e30
int __fastcall StartMidiStream(MidiState *pState, DWORD dwFlags)
{
    UINT nDevice;
    MIDIPROPTIMEDIV division;
    MIDIPROPTIMEDIV *pDivision;
    MIDIHDR *pHeader;
    DWORD nRemaining;
    HMIDISTRM hStream;
    int nResult = 0;
    int bOpened = 0;

    if (pState->dwSignature != MIDI_STATE_SIGNATURE) return MIDI_BAD_SIGNATURE;
    hStream = pState->hStream;
    // A stream that is already playing gets the not-open answer too.
    if (hStream && !(pState->dwFlags & MIDI_PAUSED)) return MIDI_NOT_OPEN;
    if (!hStream) {
        bOpened = 1;
        nDevice = MIDI_MAPPER;
        if (midiStreamOpen((HMIDISTRM *)&pState->hStream, &nDevice, 1,
#if defined(_WIN64)
                           (DWORD_PTR)MidiStreamProc, 0, CALLBACK_FUNCTION)) goto failed;
#else
                           (DWORD)MidiStreamProc, 0, CALLBACK_FUNCTION)) goto failed;
#endif
        pDivision = &division;
        pDivision->cbStruct = sizeof(division);
        pDivision->dwTimeDiv = pState->dwTimeDiv;
        if (midiStreamProperty(pState->hStream, (BYTE *)pDivision, MIDIPROP_SET | MIDIPROP_TIMEDIV))
            goto failed;
        pHeader = pState->pHeaders;
        for (nRemaining = pState->nHeaders; nRemaining; --nRemaining) {
            if (midiOutPrepareHeader((HMIDIOUT)pState->hStream, pHeader, sizeof(MIDIHDR))) goto failed;
            if (midiStreamOut(pState->hStream, pHeader, sizeof(MIDIHDR))) goto failed;
            ++pState->nQueuedHeaders;
#if defined(_WIN64)
            pHeader = rr95_midi_next_header(pHeader);
#else
            pHeader = (MIDIHDR *)((BYTE *)pHeader + sizeof(MIDIHDR) + pHeader->dwBufferLength);
#endif
        }
    }
    *(DWORD *)&pState->dwFlags &= ~MIDI_LOOPING;
    if (dwFlags & MIDI_START_LOOP) *(DWORD *)&pState->dwFlags |= MIDI_LOOPING;
    pState->dwFlags &= ~MIDI_PAUSED;
    if (midiStreamRestart(pState->hStream)) {
failed:
        nResult = MIDI_WINMM_FAILED;
    }
    if (nResult && bOpened && pState->hStream) StopMidiStream(pState);
    return nResult;
}

// StopMidiStream @ 0x00433f70 -- __fastcall(ECX = MIDI stream state).
// Each 0x40-byte MIDIHDR is followed by its dwBufferLength bytes of payload.
// FUNCTION: ROADRASH 0x00433f70
DWORD __fastcall StopMidiStream(MidiState *pState)
{
    DWORD nHeaders;
    MIDIHDR *pHeader;

    if (pState->dwSignature != MIDI_STATE_SIGNATURE) return MIDI_BAD_SIGNATURE;
    if (pState->hStream) {
        pState->dwFlags |= MIDI_STOPPING;
        if (!midiOutReset((HMIDIOUT)pState->hStream)) {
            pHeader = pState->pHeaders;
            for (nHeaders = pState->nHeaders; nHeaders; --nHeaders) {
#if defined(_WIN64)
                if ((pHeader->dwFlags & MHDR_PREPARED) && midiOutUnprepareHeader((HMIDIOUT)pState->hStream, pHeader, sizeof(*pHeader))) return MIDI_WINMM_FAILED;
                pHeader = rr95_midi_next_header(pHeader);
#else
                midiOutUnprepareHeader((HMIDIOUT)pState->hStream, pHeader, 0x40);
                pHeader = (MIDIHDR *)((BYTE *)pHeader + pHeader->dwBufferLength + 0x40);
#endif
            }
#if defined(_WIN64)
            if (midiStreamClose(pState->hStream)) return MIDI_WINMM_FAILED;
#else
            midiStreamClose(pState->hStream);
#endif
            pState->hStream = 0;
#if defined(_WIN64)
            pState->dwFlags = pState->nQueuedHeaders = 0;
#else
            pState->dwFlags = 0;
#endif
            return 0;
        }
        pState->dwFlags &= ~MIDI_STOPPING;
        return MIDI_WINMM_FAILED;
    }
    return MIDI_NOT_OPEN;
}

// HandleStreamPause @ 0x00434010 -- __fastcall(ECX = MIDI state).
// The paused bit is set only after the WinMM call succeeds; repeat pauses are no-ops.
// FUNCTION: ROADRASH 0x00434010
DWORD __fastcall HandleStreamPause(MidiState *pState)
{
    HMIDISTRM hStream;

    if (pState->dwSignature != MIDI_STATE_SIGNATURE) return MIDI_BAD_SIGNATURE;
    hStream = pState->hStream;
    if (hStream) {
        if (!(pState->dwFlags & MIDI_PAUSED)) {
            if (!midiStreamPause(hStream)) {
                pState->dwFlags |= MIDI_PAUSED;
                return 0;
            }
            return MIDI_WINMM_FAILED;
        }
        return 0;
    }
    return MIDI_NOT_OPEN;
}

// MidiStreamProc @ 0x00434060 -- WinMM __stdcall callback, five stack arguments, RET 20.
// MIDIHDR.dwUser owns the state. A successful loop resubmission preserves the
// queued-header count; stopping, nonlooping and failed output each decrement it.
// FUNCTION: ROADRASH 0x00434060
#if defined(_WIN64)
void CALLBACK MidiStreamProc(HMIDIOUT hOut, UINT nMessage, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR dwParam2)
#else
void CALLBACK MidiStreamProc(HMIDIOUT hOut, UINT nMessage, DWORD dwInstance, DWORD dwParam1, DWORD dwParam2)
#endif
{
    MIDIHDR *pHeader = (MIDIHDR *)dwParam1;
    MidiState *pState;
    DWORD dwFlags;

    if (nMessage == MOM_DONE) {
        pState = (MidiState *)pHeader->dwUser;
        dwFlags = pState->dwFlags;
        if (!(dwFlags & MIDI_LOOPING) || (dwFlags & MIDI_STOPPING) ||
            midiStreamOut(pState->hStream, pHeader, sizeof(MIDIHDR)))
            --pState->nQueuedHeaders;
    }
}

// LoadAndPlayMidiSong @ 0x004340a0 -- __fastcall(ECX = MIDI asset path).
// The MidiSong owner holds the stream state and its playing flag. Retail leaves
// the result unassigned when StartMidiStream fails; preserve that unspecified
// return rather than inventing a new error code or cleanup.
// FUNCTION: ROADRASH 0x004340a0
int __fastcall LoadAndPlayMidiSong(const char *pszPath)
{
#if defined(_WIN64)
    int nResult = MIDI_SONG_LOAD_FAILED;
#else
    int nResult;
#endif

#if defined(_WIN64)
    if (g_pMidiSong) { ShutdownMidiMusic(); if (g_pMidiSong) return nResult; }
#else
    if (g_pMidiSong) ShutdownMidiMusic();
#endif
    g_pMidiSong = (struct MidiSong *)malloc(sizeof(struct MidiSong));
    if (g_pMidiSong) {
        if (!LoadMidiAsset(&g_pMidiSong->pState, pszPath, MIDI_LOAD_FILE)) {
            g_pMidiSong->bPlaying = 0;
            if (!StartMidiStream(g_pMidiSong->pState, MIDI_START_LOOP)) {
                g_pMidiSong->bPlaying = 1;
                nResult = 0;
            }
#if defined(_WIN64)
            else ShutdownMidiMusic();
#endif
        } else {
            free(g_pMidiSong);
            nResult = MIDI_SONG_LOAD_FAILED;
            g_pMidiSong = 0;
        }
    } else {
        nResult = MIDI_SONG_NO_MEMORY;
    }
    return nResult;
}

// LoadMidiAsset @ 0x00434150 -- __fastcall(ECX = state output, EDX = source), flags on stack, RET 4.
// Only file mode parses data; memory mode returns an empty allocated state. Error
// leaves the output slot untouched. Mapping cleanup is attempted after any file
// open attempt, including failure, through the existing CloseMappedFile guard.
// The view and both handles share one local record, in retail's stack order.
// FUNCTION: ROADRASH 0x00434150
int __fastcall LoadMidiAsset(MidiState **ppState, const void *pSource, DWORD dwFlags)
{
    int bMapped;
    int nResult;
    MidiState *pState;
    struct {
        const void *pView;
        HANDLE hFile;
        HANDLE hMapping;
    } map;

    map.pView = pSource;
    bMapped = 0;
    nResult = 0;
    pState = 0;
    map.hFile = INVALID_HANDLE_VALUE;
    map.hMapping = 0;
    if ((dwFlags & 3) && (dwFlags & 3) != 3) {
        pState = (MidiState *)LocalAlloc(LMEM_ZEROINIT, sizeof(MidiState));
        if (pState) {
            pState->dwSignature = MIDI_STATE_SIGNATURE;
            pState->hStream = 0;
            pState->nQueuedHeaders = 0;
            if (!(dwFlags & MIDI_LOAD_MEMORY)) {
                bMapped = 1;
                map.pView = OpenMappedFile((const char *)map.pView, &map.hFile, &map.hMapping);
                if (map.pView) nResult = ParseMidiFile(pState, (const DWORD *)map.pView, GetFileSize(map.hFile, 0));
                else nResult = MIDI_ASSET_NO_FILE;
            }
        } else nResult = MIDI_ASSET_NO_MEMORY;
    } else nResult = MIDI_ASSET_BAD_FLAGS;
    if (nResult) {
        if (pState) LocalFree(pState);
    } else *ppState = pState;
    if (bMapped) CloseMappedFile(map.pView, map.hFile, map.hMapping);
    return nResult;
}


#if defined(_WIN64)
STATIC_ASSERT(sizeof(MIDIHDR) == 0x70 && offsetof(MIDIHDR, dwUser) == 0x10, MidiHeaderSize);
#else
STATIC_ASSERT(sizeof(MIDIHDR) == 0x40, MidiHeaderSize);
#endif

// ParseMidiFile @ 0x00434230 -- __fastcall(ECX = state, EDX = RIFF bytes), byte count on stack, RET 4.
// The format chunk contains division, output block size and flags. Retail checks
// chunk lengths against the enclosing remainder before subtracting their headers;
// tightening those bounds changes its malformed-input behavior. Error cleanup
// frees the header allocation without clearing the state's now-dangling pointer.
// Blocks are copied with the out-of-line memmove retail calls, not inline memcpy.
// FUNCTION: ROADRASH 0x00434230
#if !defined(_WIN64)
int __fastcall ParseMidiFile(MidiState *pState, const DWORD *pData, DWORD dwBytes)
{
    int nResult = 0;
    DWORD dwRemaining = dwBytes;
    DWORD dwFormatBytes, nHeader;
    struct MidsBlock {
        DWORD dwTickStart;
        DWORD dwBytes;
    } block;
    const DWORD *pChunk;
    MIDIHDR *pHeader;
    MIDIHDR source;

    pState->pHeaders = 0;
    do {
        if (dwRemaining < 12 || pData[0] != MIDI_RIFF_TAG) { nResult = MIDI_ASSET_BAD_DATA; break; }
        pChunk = pData + 2;
        if (*pChunk != MIDI_MIDS_TAG) { nResult = MIDI_ASSET_BAD_DATA; break; }
        dwRemaining -= 8;
        if (pData[1] > dwRemaining) { nResult = MIDI_ASSET_BAD_DATA; break; }
        pChunk++;
        dwRemaining -= 4;
        if (dwRemaining < 8 || pChunk[0] != MIDI_FMT_TAG) { nResult = MIDI_ASSET_BAD_DATA; break; }
        dwFormatBytes = pChunk[1];
        if (dwFormatBytes > dwRemaining || dwFormatBytes < MIDI_FORMAT_BYTES) { nResult = MIDI_ASSET_BAD_DATA; break; }
        pChunk += 2;
        dwRemaining -= 8;
        memcpy(&pState->dwTimeDiv, pChunk, MIDI_FORMAT_BYTES);
        dwRemaining -= dwFormatBytes;
        pChunk = (const DWORD *)((const BYTE *)pChunk + dwFormatBytes);
        if (dwRemaining < 8 || pChunk[0] != MIDI_DATA_TAG || pChunk[1] > dwRemaining || pChunk[1] < 4) {
            nResult = MIDI_ASSET_BAD_DATA;
            break;
        }
        pState->nHeaders = pChunk[2];
        pChunk += 3;
        dwRemaining -= 12;
        pState->pHeaders = (MIDIHDR *)GlobalLock(GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE,
            (pState->dwBufferBytes + sizeof(MIDIHDR)) * pState->nHeaders));
        pHeader = pState->pHeaders;
        if (!pHeader) { nResult = MIDI_ASSET_NO_MEMORY; break; }
        for (nHeader = pState->nHeaders; nHeader; --nHeader) {
            pHeader->lpData = (LPSTR)(pHeader + 1);
            pHeader->dwBufferLength = pState->dwBufferBytes;
            pHeader->dwFlags = 0;
            pHeader->dwUser = (DWORD)pState;
            pHeader->lpNext = 0;
            if (dwRemaining < 8) { nResult = MIDI_ASSET_BAD_DATA; break; }
            block = *(const struct MidsBlock *)pChunk;
            dwRemaining -= 8;
            pChunk += 2;
            if (block.dwBytes > pState->dwBufferBytes || block.dwBytes > dwRemaining) {
                nResult = MIDI_ASSET_BAD_DATA;
                break;
            }
            if (!(pState->dwFormatFlags & MIDI_FORMAT_NO_STREAM_ID)) {
                pHeader->dwBytesRecorded = block.dwBytes;
                memmove(pHeader->lpData, pChunk, block.dwBytes);
            } else {
                source.lpData = (LPSTR)pChunk;
                source.dwBufferLength = source.dwBytesRecorded = block.dwBytes;
                if (DecompressMidiData(&source, pHeader)) { nResult = MIDI_ASSET_BAD_DATA; break; }
            }
            dwRemaining -= block.dwBytes;
            pChunk = (const DWORD *)((const BYTE *)pChunk + block.dwBytes);
            pHeader = (MIDIHDR *)((BYTE *)pHeader + pState->dwBufferBytes + sizeof(MIDIHDR));
        }
    } while (0);
    if (nResult && pState->pHeaders) {
        GlobalUnlock(GlobalHandle(pState->pHeaders));
        GlobalFree(GlobalHandle(pState->pHeaders));
    }
    return nResult;
}
#endif

// DecompressMidiData @ 0x00434420 -- __fastcall(ECX = source header, EDX = output header).
// Compact MIDS events omit the stream-id word. Retail updates dwBytesRecorded
// and clears the error only after copying a nonempty long-event payload. If
// output space falls below twelve bytes while input remains, retail makes no
// progress; do not hide that malformed-input behavior with a production guard.
// Payloads are copied with the out-of-line memmove retail calls, not inline memcpy.
// FUNCTION: ROADRASH 0x00434420
int __fastcall DecompressMidiData(const MIDIHDR *pSource, MIDIHDR *pTarget)
{
    DWORD dwSpace;
    DWORD dwInput;
    DWORD *pRead;
    DWORD *pWrite;
    DWORD dwPayload, dwEvent;
    int nResult;

    pRead = (DWORD *)pSource->lpData;
    pWrite = (DWORD *)pTarget->lpData;
    dwInput = pSource->dwBytesRecorded;
    dwSpace = pTarget->dwBufferLength;
    nResult = 1;
    if (!(dwInput & 3)) {
        while (dwInput) {
            if (dwSpace >= 12) {
                *pWrite++ = *pRead++;
                dwInput -= 4;
                if (dwInput) {
                    *pWrite++ = 0;
                    dwSpace -= 8;
                    dwPayload = 0;
                    dwEvent = *pRead;
                    if (dwEvent & 0x80000000UL) dwPayload = dwEvent & 0xffffff;
                    *pWrite = dwEvent;
                    dwPayload = (dwPayload + 3) & ~3UL;
                    pRead++;
                    pWrite++;
                    dwInput -= 4;
                    dwSpace -= 4;
                    if (dwPayload && (dwPayload <= dwInput) & (dwPayload <= dwSpace)) {
                        memmove(pWrite, pRead, dwPayload);
                        pWrite += dwPayload / 4;
                        pRead += dwPayload / 4;
                        dwSpace -= dwPayload;
                        dwInput -= dwPayload;
                        pTarget->dwBytesRecorded = (char *)pWrite - pTarget->lpData;
                        nResult = 0;
                    }
                }
            }
        }
    }
    return nResult;
}

// InitializeMusicSystem @ 0x00434500 -- __fastcall(ECX = course index), result in AL.
// The first bank is shared drums, the second is course-specific. Only an open
// failure clears the AWE-active flag; failed drum loading unloads bank 1 again,
// while missing paths and failed course-bank loading leave the open device live.
// FUNCTION: ROADRASH 0x00434500
#if !defined(_WIN64)
char __fastcall InitializeMusicSystem(int nCourse)
{
    WORD wCaps;
    char *pszPath;

    if (!AweManager(0, AWE_GET_CAPS, (DWORD)&wCaps, 0)) {
        if (!AweManager(0, AWE_OPEN_DEVICE, (DWORD)&g_dwAweDevice, 0)) {
            g_dwAweDeviceOpen = 1;
            AweManager(g_dwAweDevice, AWE_UNLOAD_BANK, 1, 0);
            AweManager(g_dwAweDevice, AWE_UNLOAD_BANK, 2, 0);
            pszPath = BuildAssetPath("Audio/Music/", "RRDrums", ".SBK");
            if (pszPath) {
                if (!LoadAweSoundBank(1, pszPath, strlen(pszPath))) {
                    pszPath = BuildAssetPath("Audio/Music/", g_apszCourseSoundBankNames[nCourse], ".SBK");
                    if (pszPath && !LoadAweSoundBank(2, pszPath, strlen(pszPath))) return 1;
                } else {
                    AweManager(g_dwAweDevice, AWE_UNLOAD_BANK, 1, 0);
                    return 0;
                }
            }
        } else {
            g_dwAweDeviceOpen = 0;
        }
    }
    return 0;
}

// The descriptor passed to AWEMAN32 ordinal 2 by LoadAweSoundBank below.
#pragma pack(push, 1)
typedef struct SoundBankPath {
    DWORD dwPathLength; // 0x00
    const char *pszPath; // 0x04
    BYTE _pad08[0x0c - 0x08]; // 0x08..0x0b, not initialized by the caller
    WORD wField0c; // 0x0c, zero for ordinal-2 command 0xcc
    BYTE _pad0e[0x10 - 0x0e]; // 0x0e..0x0f, not initialized by the caller
} SoundBankPath;
#pragma pack(pop)
STATIC_ASSERT(sizeof(SoundBankPath) == 0x10, SoundBankPathSize);

// LoadAweSoundBank @ 0x00434620 -- __fastcall(CX = bank, EDX = path), length on stack, RET 4.
// Returns a full EAX boolean: zero on success, one on any ordinal-2 error.
// FUNCTION: ROADRASH 0x00434620
int __fastcall LoadAweSoundBank(WORD wBank, const char *pszPath, DWORD dwPathLength)
{
    SoundBankPath path;

    path.wField0c = 0;
    path.dwPathLength = dwPathLength;
    path.pszPath = pszPath;
    return AweManager(g_dwAweDevice, AWE_LOAD_BANK, wBank, (DWORD)&path) != 0;
}
#endif

// LIBRARY: ROADRASH 0x00455d80
// _AweManager@16
