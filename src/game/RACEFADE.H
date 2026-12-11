#ifndef RACEFADE_H
#define RACEFADE_H

#include "RENDERDD.H"
#include <mmsystem.h>

enum { RACE_FADE_STEPS = 64, RACE_PALETTE_ENTRIES = 256 };
extern LPDIRECTDRAWPALETTE g_pScreenPalette;
extern BYTE g_abHalfBrightPalette[RACE_PALETTE_ENTRIES * sizeof(PALETTEENTRY)];
extern BYTE g_abFullBrightPalette[RACE_PALETTE_ENTRIES * sizeof(PALETTEENTRY)];
extern int g_nPaletteFadeStepsLeft;
extern PALETTEENTRY g_aFadePalette[RACE_PALETTE_ENTRIES];
extern double g_adPaletteFadeRamp[RACE_FADE_STEPS];
#define RACE_DIM_PALETTE ((PALETTEENTRY *)g_abHalfBrightPalette)
#define RACE_FULL_PALETTE ((PALETTEENTRY *)g_abFullBrightPalette)

#if defined(_WIN64)
void CALLBACK AnimatePaletteFade(UINT nTimer, UINT nMessage, DWORD_PTR dwSemaphore, DWORD_PTR dw1, DWORD_PTR dw2);
void CALLBACK AnimatePaletteFadeOut(UINT nTimer, UINT nMessage, DWORD_PTR dwSemaphore, DWORD_PTR dw1, DWORD_PTR dw2);
#else
void CALLBACK AnimatePaletteFade(UINT nTimer, UINT nMessage, DWORD dwSemaphore, DWORD dw1, DWORD dw2);
void CALLBACK AnimatePaletteFadeOut(UINT nTimer, UINT nMessage, DWORD dwSemaphore, DWORD dw1, DWORD dw2);
#endif
void __fastcall RunPaletteFade(LPTIMECALLBACK pfnCallback);

#endif
