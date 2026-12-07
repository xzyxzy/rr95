#ifndef HUDDRAW_H
#define HUDDRAW_H

#include "UIRENDER.H"

extern DWORD g_dwRaceLoopActive;
extern int g_dwInsetX, g_dwInsetY, g_dwScreenWidth, g_dwScreenHeight;
extern LPDIRECTDRAWSURFACE g_pBackBufferDDSurface;
void __fastcall DrawHorizonBitmap(int nX, int nY);
void RenderHudOverlay(void);
// DrawHudBar @ 0x0044cc50 -- __fastcall(ECX = nitro units, EDX = x), y on stack.
void __fastcall DrawHudBar(int, int, int);
void __fastcall DrawHudElement(int nValue, int nX, int nY, char bVertical);

#endif
