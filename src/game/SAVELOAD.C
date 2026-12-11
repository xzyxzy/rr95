#if defined(_WIN64)
#include "../compat/racer_data_native.h"
#endif
#include "../compat/rider_colors_bridge.h"
#include "SAVEGAME.H"
#include <string.h>
#include "SOUNDLOAD.H"

#include "RACESELECT.H"
extern char g_szSaveFilePath[MAX_PATH];
extern BYTE g_abLocalPlayer[SAVE_STATE_BYTES], g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES],
    g_bUnsavedChanges;

// CalculateChecksum @ 0x0042efc0 -- __fastcall(ECX = bytes, EDX = length).
// SaveGameData and LoadUserSaveData check the 156 bytes after the checksum word.
// Preserve the sum before the weighted product and the direct byte reads.
// FUNCTION: ROADRASH 0x0042efc0
DWORD __fastcall CalculateChecksum(BYTE *pBytes, DWORD nLength)
{
    int nAlternating = 0;
    DWORD dwWeighted = 0;
    DWORD dwSum = 0;
    while (nLength) {
        dwSum += *pBytes;
        dwWeighted += *pBytes * nLength;
        if (nLength & 1) {
            nAlternating += *pBytes;
        } else {
            nAlternating -= *pBytes;
        }
        ++pBytes;
        --nLength;
    }
    return ((nAlternating << 16) | (dwSum & 0xffff)) ^ dwWeighted;
}

// SaveGameData @ 0x0042f000 -- __cdecl; one 0xa0-byte WriteFile for the state and ten rider-spec columns.
// OPEN_ALWAYS does not truncate an existing longer file. The image ignores short
// writes; the failure path passes both the path and strerror text to the variadic reporter.
// FUNCTION: ROADRASH 0x0042f000
void SaveGameData(void)
{
    DWORD dwWritten;
    HANDLE hFile = CreateFile(g_szSaveFilePath, GENERIC_WRITE, 0, 0,
                              OPEN_ALWAYS, FILE_FLAG_SEQUENTIAL_SCAN, 0);

    if (hFile != INVALID_HANDLE_VALUE) {
#if !defined(_WIN64)
        DWORD *pSource;
        int nBikes;
        DWORD *pDestination;
#endif

        memset(g_aSaveFileImage, 0, sizeof(g_aSaveFileImage));
        memcpy(g_aSaveFileImage + 2, g_abLocalPlayer, SAVE_STATE_BYTES);
#if defined(_WIN64)
        rr95_save_racer_attitudes(g_aSaveFileImage + 10, g_bSelectedRacerIndex);
#else
        pDestination = g_aSaveFileImage + 10;
        nBikes = RACER_SPEC_COUNT;
        pSource = (DWORD *)(g_abBikeSpecDataTable + g_bSelectedRacerIndex * 12);
        do {
            int nFields;
            DWORD *pTuple = pSource;
            nFields = SAVE_RIDER_WORDS;
            do {
                *pDestination++ = *pTuple++;
            } while (--nFields);
            pSource += RACER_SPEC_DWORDS;
        } while (--nBikes);
#endif
        g_aSaveFileImage[1] = 0xcafedead;
        g_aSaveFileImage[0] = CalculateChecksum((BYTE *)(g_aSaveFileImage + 1), sizeof(g_aSaveFileImage) - sizeof(DWORD));
        if (!WriteFile(hFile, g_aSaveFileImage, sizeof(g_aSaveFileImage), &dwWritten, 0)) {
            ShowErrorMessage(0, g_pLocaleStrings[SAVE_WRITE_ERROR_TEXT], g_szSaveFilePath, strerror(GetLastError()));
        } else {
            g_bUnsavedChanges = 0; rr95_rider_colors_saved(g_szSaveFilePath);
        }
        CloseHandle(hFile);
    }
}

#include <windows.h>
#include "NETSESSION.H"
#include "PHONEFMT.H"

// The racer index's zero default lives in RACESETUPSTATE.C.
extern DWORD g_aSaveFileImage[SAVE_IMAGE_WORDS];
extern BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES];

extern char g_szSaveFilePath[MAX_PATH];
extern BYTE g_bUnsavedChanges;
void InitializeRacerSpecs(void);
char __fastcall CharacterToRacerIndex(char);

// LoadUserSaveData @ 0x0042f110 -- __cdecl; magic 0xcafedead and 156-byte checksum.
// The ten saved three-dword tuples overlay one rider column in the bike templates.
// FUNCTION: ROADRASH 0x0042f110
void LoadUserSaveData(void)
{
    DWORD nRead;
    HANDLE hFile = CreateFile(g_szSaveFilePath, GENERIC_READ, 0, 0,
                              OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, 0);
    if (hFile != INVALID_HANDLE_VALUE) {
        if (!ReadFile(hFile, g_aSaveFileImage, sizeof(g_aSaveFileImage), &nRead, 0)) {
            ShowErrorMessage(0, g_pLocaleStrings[368], g_szSaveFilePath, strerror(GetLastError()));
        } else if (nRead != sizeof(g_aSaveFileImage) || g_aSaveFileImage[1] != 0xcafedead) {
            ShowErrorMessage(0, g_pLocaleStrings[369], g_szSaveFilePath);
        } else if (CalculateChecksum((BYTE *)(g_aSaveFileImage + 1), sizeof(g_aSaveFileImage) - sizeof(DWORD)) !=
                   g_aSaveFileImage[0]) {
            ShowErrorMessage(0, g_pLocaleStrings[370], g_szSaveFilePath);
        } else {
#if !defined(_WIN64)
            DWORD *pSource;
            int nBikes;
            DWORD *pDestination;
#endif
            InitializeRacerSpecs();
            memcpy(g_abLocalPlayer, g_aSaveFileImage + 2, SAVE_STATE_BYTES);
            g_bSelectedRacerIndex = CharacterToRacerIndex(g_abLocalPlayer[PLAYER_CHARACTER]);
#if defined(_WIN64)
            rr95_load_racer_attitudes(g_aSaveFileImage + 10, g_bSelectedRacerIndex);
#else
            pSource = g_aSaveFileImage + 10;
            nBikes = RACER_SPEC_COUNT;
            pDestination = (DWORD *)(g_abBikeSpecDataTable + g_bSelectedRacerIndex * 12);
            do {
                int nFields;
                DWORD *pTuple = pDestination;
                nFields = SAVE_RIDER_WORDS;
                do {
                    *pTuple++ = *pSource++;
                } while (--nFields);
                pDestination += RACER_SPEC_DWORDS;
            } while (--nBikes);
#endif
            SetGameMode(2);
            g_bUnsavedChanges = 0; rr95_rider_colors_loaded(g_szSaveFilePath);
        }
        CloseHandle(hFile);
    }
}
