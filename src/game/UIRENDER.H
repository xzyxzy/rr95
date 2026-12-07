#ifndef UIRENDER_H
#define UIRENDER_H

#include "RENDERDD.H"

#pragma pack(push, 1)
typedef struct DialogRegionData {
    RGNDATAHEADER header; // 0x00
    RECT rects[8]; // 0x20
} DialogRegionData;
#pragma pack(pop)

STATIC_ASSERT(sizeof(DialogRegionData) == 0xa0, DialogRegionDataSize);

extern LPDIRECTDRAWSURFACE g_pPrimarySurface;
extern LPDIRECTDRAWSURFACE g_pOverlaySurface;
extern LPDIRECTDRAWSURFACE g_pBackBuffer;
extern LPDIRECTDRAWSURFACE g_pMenuFrontSurface;
extern LPDIRECTDRAWSURFACE g_pMeterSurface;
extern LPDIRECTDRAWSURFACE g_pSceneSurface2;
extern LPDIRECTDRAWSURFACE g_pSceneSurface3;
extern LPDIRECTDRAWSURFACE g_pHudSurface;
extern DialogRegionData g_DialogRedrawRegion;
extern char g_pBackupBuffer[MAX_PATH];

void __fastcall RestoreLostSurface(LPDIRECTDRAWSURFACE pSurface);
char __fastcall LockSurface(LPDIRECTDRAWSURFACE pSurface, DDSURFACEDESC *pDesc);
void __fastcall RestoreBackBuffer(const char *pszName, LPDIRECTDRAWSURFACE pSurface);
void __fastcall RenderDialogAreas(LPDIRECTDRAWSURFACE pDestination, LPDIRECTDRAWSURFACE pSource);
void __fastcall PaintDialogWindow(HWND hWnd);
void __fastcall RefreshDialogFocus(HWND hWnd);
void RefreshDialogMessage(void);
void LoadDashBackground(void);
void __fastcall CaptureScreenshot(int nWidth, int nHeight, int nBits,
                                 const void *pPalette, const void *pPixels);

#endif
