#include "../compat/lan_adapter_bridge.h"
#include "RACEFADE.H"
#include <string.h>

// GLOBAL: ROADRASH 0x00467858
double g_adPaletteFadeRamp[RACE_FADE_STEPS] = { 1.0, 1.0 };
// GLOBAL: ROADRASH 0x00467a58
char g_szFadeSemaphoreName[] = "RashFadeSemaphore";
extern int g_nPaletteFadeStepsLeft;

// AnimatePaletteFade @ 0x00415d90 -- __stdcall multimedia timer callback, RET 20.
// The ramp starts at element 1, but the countdown indexes from element 63 to 1.
// Only RGB bytes are written; the scratch palette's flags survive each step.
// FUNCTION: ROADRASH 0x00415d90
#if defined(_WIN64)
void CALLBACK AnimatePaletteFade(UINT nTimer, UINT nMessage, DWORD_PTR dwSemaphore, DWORD_PTR dw1, DWORD_PTR dw2)
#else
void CALLBACK AnimatePaletteFade(UINT nTimer, UINT nMessage, DWORD dwSemaphore, DWORD dw1, DWORD dw2)
#endif
{
    double *pRamp;
    double dScale;
    int nEntry;

    if (g_nPaletteFadeStepsLeft == RACE_FADE_STEPS) {
        pRamp = g_adPaletteFadeRamp + 2;
        do { *pRamp = pRamp[-1] * 0.96; ++pRamp; } while (pRamp < g_adPaletteFadeRamp + RACE_FADE_STEPS);
    }
    if (--g_nPaletteFadeStepsLeft > 0) {
        dScale = g_adPaletteFadeRamp[g_nPaletteFadeStepsLeft];
        for (nEntry = 0; nEntry < RACE_PALETTE_ENTRIES; ++nEntry) {
            g_aFadePalette[nEntry].peRed = (BYTE)(int)(RACE_DIM_PALETTE[nEntry].peRed * dScale);
            g_aFadePalette[nEntry].peGreen = (BYTE)(int)(RACE_DIM_PALETTE[nEntry].peGreen * dScale);
            g_aFadePalette[nEntry].peBlue = (BYTE)(int)(RACE_DIM_PALETTE[nEntry].peBlue * dScale);
        }
        IDirectDrawPalette_SetEntries(g_pScreenPalette, 0, 0, RACE_PALETTE_ENTRIES, g_aFadePalette);
    } else {
        ReleaseSemaphore((HANDLE)dwSemaphore, 1, 0);
    }
}

// AnimatePaletteFadeOut @ 0x00415e90 -- __stdcall multimedia timer callback, RET 20.
// Unlike fade-in, RGB decays in place with truncation on every step. Retail's
// unsigned conversion uses FILD qword, whereas fade-in uses signed FILD dword.
// FUNCTION: ROADRASH 0x00415e90
#if defined(_WIN64)
void CALLBACK AnimatePaletteFadeOut(UINT nTimer, UINT nMessage, DWORD_PTR dwSemaphore, DWORD_PTR dw1, DWORD_PTR dw2)
#else
void CALLBACK AnimatePaletteFadeOut(UINT nTimer, UINT nMessage, DWORD dwSemaphore, DWORD dw1, DWORD dw2)
#endif
{
    PALETTEENTRY *pEntry;

    if (g_nPaletteFadeStepsLeft == RACE_FADE_STEPS)
        memcpy(g_aFadePalette, RACE_DIM_PALETTE, sizeof(g_aFadePalette));
    if (--g_nPaletteFadeStepsLeft > 0) {
        pEntry = g_aFadePalette;
        do {
            pEntry->peRed = (BYTE)(int)((unsigned int)pEntry->peRed * 0.96);
            pEntry->peGreen = (BYTE)(int)((unsigned int)pEntry->peGreen * 0.96);
            pEntry->peBlue = (BYTE)(int)((unsigned int)pEntry->peBlue * 0.96);
            ++pEntry;
        } while (pEntry < g_aFadePalette + RACE_PALETTE_ENTRIES);
        IDirectDrawPalette_SetEntries(g_pScreenPalette, 0, 0, RACE_PALETTE_ENTRIES, g_aFadePalette);
    } else {
        ReleaseSemaphore((HANDLE)dwSemaphore, 1, 0);
    }
}

// RunPaletteFade @ 0x00415f70 -- __fastcall(ECX = multimedia timer callback).
// The original waits even when timeSetEvent fails; only semaphore creation gates it.
// FUNCTION: ROADRASH 0x00415f70
void __fastcall RunPaletteFade(LPTIMECALLBACK pfnCallback)
{
    HANDLE hSemaphore;
    MMRESULT nTimer;

    hSemaphore = rr95_lan_semaphore(0, 0, 42, g_szFadeSemaphoreName);
    if (hSemaphore) {
        g_nPaletteFadeStepsLeft = RACE_FADE_STEPS;
#if defined(_WIN64)
        nTimer = timeSetEvent(14, 1, pfnCallback, (DWORD_PTR)hSemaphore, TIME_PERIODIC);
#else
        nTimer = timeSetEvent(14, 1, pfnCallback, (DWORD)hSemaphore, TIME_PERIODIC);
#endif
        WaitForSingleObject(hSemaphore, INFINITE);
        timeKillEvent(nTimer);
        CloseHandle(hSemaphore);
    }
}
// FADEPALETTE.C and FADELIMIT.C keep the scratch palette and its loop endpoint
// together in native zero storage; AnimatePaletteFadeOut @ 0x00415e90 uses both.

#include <windows.h>

// CharacterToRacerIndex @ 0x00415fc0 -- __fastcall(CL = character number), AL result.
// The roster/menu lookup follows RACEFADE, not SAVELOAD's later checksum helpers.
// FUNCTION: ROADRASH 0x00415fc0
char __fastcall CharacterToRacerIndex(char nCharacter)
{
    switch (nCharacter - 1) {
    default: return 0;
    case 0: return 8;
    case 1: return 7;
    case 2: return 2;
    case 3: return 5;
    case 4: return 4;
    case 5: return 6;
    case 6: return 3;
    case 7: return 1;
    }
}

// The selected racer's index and the course index in the byte after it follow RACEFADE's
// semaphore name and precede RACESTART's initializer literals, as in retail. cl 10 starts every
// separate definition on a four-byte boundary, so the two bytes are one object. The array
// reconstructs that shared storage; the original declaration's form is unknown.
// GLOBAL: ROADRASH 0x00467a6c
char g_abRaceSelection[2] = {0, 0};
