#include "../compat/widescreen_bridge.h"
#include "../compat/bike_shadows_bridge.h"
#include "../compat/distance_haze_bridge.h"
#include "../compat/full_color_twin_bridge.h"
#include "../compat/race_resolution_bridge.h"
#include "../compat/course_map_bridge.h"
#include "../compat/clouds_bridge.h"
#include "../compat/upstream_declarations.h"
// Stored render viewport dimensions.
// Separate from DISPCEL.C to preserve the original cross-function call.

#include <windows.h>

extern DWORD g_dwRenderLeftBound;
extern DWORD g_dwRenderTop;
extern DWORD g_dwRenderWidth;
extern DWORD g_dwRenderBottom;

// SetRenderDimensions @ 0x0044c3f0 -- __fastcall(ECX = x, EDX = y,
// stack = width, height). ConfigureScaledViewport is the sole binary caller.
// RET 8 removes the two stack arguments; height is stored as an inclusive end.
// FUNCTION: ROADRASH 0x0044c3f0
void __fastcall SetRenderDimensions(DWORD dwX, DWORD dwY, DWORD dwWidth, DWORD dwHeight)
{
    g_dwRenderLeftBound = dwX;
    g_dwRenderTop = dwY;
    g_dwRenderWidth = dwWidth;
    g_dwRenderBottom = dwHeight - 1;
}

// OpenAssetFile @ 0x0044c420 -- __fastcall(ECX = path), EAX = file handle.
// FUNCTION: ROADRASH 0x0044c420
HANDLE __fastcall OpenAssetFile(const char *pszPath)
{
    return CreateFile(pszPath, GENERIC_READ, FILE_SHARE_READ, 0,
                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
}

#include "UIRENDER.H"

// With the SDK included, this declaration order keeps the width/height products,
// row bound and BltFast span minima in retail's operand order.
extern int g_nHorizonHalfMaxX;
extern BYTE g_bHiRes;
extern int g_nHorizonHeight;
extern int g_nHorizonStripWidth;
extern int g_nHorizonHalfWidth;

// LoadHorizonBitmap @ 0x0044c440 -- __fastcall(ECX = horizon file path).
// Each source row contains both halves; the two locked surfaces have independent pitches.
// FUNCTION: ROADRASH 0x0044c440
int __fastcall LoadHorizonBitmap(const char *pszPath)
{
    int nResult = 0;
    BYTE *pPixels;
    HANDLE hFile;
    DWORD nRead;
    DDSURFACEDESC first;
    DDSURFACEDESC second;
    BYTE *pFirst;
    BYTE *pSecond;
    BYTE *pSource;

    g_nHorizonStripWidth = g_bHiRes ? 720 : 360;
    g_nHorizonHalfWidth = g_nHorizonStripWidth / 2;
    g_nHorizonHalfMaxX = g_nHorizonHalfWidth - 1;
    pPixels = (BYTE *)LocalAlloc(LPTR, g_nHorizonStripWidth * g_nHorizonHeight);
    if (pPixels) {
        hFile = OpenAssetFile(pszPath);
        if (hFile != INVALID_HANDLE_VALUE) {
            if (ReadFile(hFile, pPixels, g_nHorizonStripWidth * g_nHorizonHeight, &nRead, 0)) {
                if (LockSurface(g_pSceneSurface2, &first)) {
                    if (LockSurface(g_pSceneSurface3, &second)) {
                        pFirst = first.lpSurface;
                        pSecond = second.lpSurface;
                        pSource = rr95_clouds_horizon(pszPath, pPixels, g_nHorizonStripWidth, g_nHorizonHeight); g_nHorizonHalfWidth = rr95_race_px(g_nHorizonHalfWidth); g_nHorizonStripWidth = 2 * g_nHorizonHalfWidth; g_nHorizonHalfMaxX = g_nHorizonHalfWidth - 1;
                        for (nResult = 0; nResult < rr95_race_px(g_nHorizonHeight); nResult++) {
                            memcpy(pFirst, pSource, g_nHorizonHalfWidth);
                            pFirst += first.lPitch;
                            pSource += g_nHorizonHalfWidth;
                            memcpy(pSecond, pSource, g_nHorizonHalfWidth);
                            pSecond += second.lPitch;
                            pSource += g_nHorizonHalfWidth;
                        }
                        nResult = 1;
                        IDirectDrawSurface_Unlock(g_pSceneSurface3, 0);
                    }
                    IDirectDrawSurface_Unlock(g_pSceneSurface2, 0);
                }
            }
            CloseHandle(hFile);
        }
        LocalFree(pPixels);
    }
    return nResult;
}

// LoadMeterBitmap @ 0x0044c5d0 -- __fastcall(ECX = meter bitmap path).
// The comparison remains 64 even when the low-resolution loader halves the height.
// FUNCTION: ROADRASH 0x0044c5d0
int __fastcall LoadMeterBitmap(const char *pszPath)
{
    return LoadBitmapToSurface(pszPath, 190, 64, g_pMeterSurface) == 64;
}

#include "HUDDRAW.H"

// LoadBitmapToSurface @ 0x0044c5f0 -- __fastcall(ECX = path, EDX = width), height and surface on stack.
// Only complete rows from ReadFile are copied; the backbuffer is exempt from low-resolution scaling.
// FUNCTION: ROADRASH 0x0044c5f0
DWORD __fastcall LoadBitmapToSurface(const char *pszPath, int nWidth, int nHeight, LPDIRECTDRAWSURFACE pSurface)
{
    DWORD nResult = 0;
    BYTE *pPixels;
    HANDLE hFile;
    DWORD nRead;
    DDSURFACEDESC desc;
    BYTE *pDestination;
    BYTE *pSource;
    int nRows;

    if (!g_bHiRes && pSurface != g_pBackBufferDDSurface) {
        nWidth >>= 1;
        nHeight >>= 1;
    }
    pPixels = (BYTE *)LocalAlloc(LPTR, nHeight * nWidth);
    if (pPixels) {
        hFile = OpenAssetFile(pszPath);
        if (hFile != INVALID_HANDLE_VALUE) {
            if (ReadFile(hFile, pPixels, nHeight * nWidth, &nRead, 0)) {
                nHeight = nRead / nWidth;
                if (LockSurface(pSurface, &desc)) {
                    pDestination = desc.lpSurface;
                    pSource = pPixels;
                    if (rr95_race_scale8 != RR_RACE_SCALE_ONE) rr95_race_scale_art(pDestination, desc.lPitch, pSource, nWidth, nHeight); else if (nHeight > 0) {
                        nRows = nHeight;
                        do {
                            memcpy(pDestination, pSource, nWidth);
                            pDestination += desc.lPitch;
                            pSource += nWidth;
                        } while (--nRows);
                    }
                    IDirectDrawSurface_Unlock(pSurface, 0);
                    nResult = nHeight;
                }
            }
            CloseHandle(hFile);
        }
        LocalFree(pPixels);
    }
    return nResult;
}

extern DWORD g_dwHudSurfaceRows;

// LoadHudBitmap @ 0x0044c710 -- __fastcall(ECX = dashboard path); cache the loaded row count.
// FUNCTION: ROADRASH 0x0044c710
int __fastcall LoadHudBitmap(const char *pszPath)
{
    g_dwHudSurfaceRows = LoadBitmapToSurface(pszPath, 640, 122, g_pHudSurface);
    return g_dwHudSurfaceRows != 0;
}

// ReadAssetHeader @ 0x0044c730 -- __fastcall(ECX = path, EDX = 1024-byte output).
// Retail checks the byte count, ignores ReadFile's BOOL, and does not close here.
// FUNCTION: ROADRASH 0x0044c730
int __fastcall ReadAssetHeader(const char *pszPath, void *pBuffer)
{
    DWORD nRead;
    HANDLE hFile = OpenAssetFile(pszPath);
    if (hFile != INVALID_HANDLE_VALUE) {
        ReadFile(hFile, pBuffer, 1024, &nRead, 0);
        if (nRead == 1024) {
            return 1;
        }
    }
    return 0;
}

extern BYTE g_bSnapshotRequest, g_bBackBufferDDLocked;
extern int g_nCountdownStart, g_nCountdownRemaining;
extern LPDIRECTDRAWSURFACE g_pPrimaryDDSurface;
BYTE RenderHUD(void);
void CaptureGameBuffers(void);

// PresentFrameWithHUD @ 0x0044c780 -- __cdecl, EAX = 1; unlocks the back buffer, draws the HUD and flips.
// The HUD is skipped while the countdown still holds its starting value.
// FUNCTION: ROADRASH 0x0044c780
int PresentFrameWithHUD(void)
{
    if (g_dwRaceLoopActive) {
        if (g_bBackBufferDDLocked) {
            IDirectDrawSurface_Unlock(g_pBackBufferDDSurface, 0);
            g_bBackBufferDDLocked = 0;
        }
        if (g_nCountdownRemaining != g_nCountdownStart) { rr95_course_map_draw(); RenderHUD(); }
        if (g_bSnapshotRequest) {
            CaptureGameBuffers();
            g_bSnapshotRequest = 0;
        }
        RestoreLostSurface(g_pPrimaryDDSurface);
        IDirectDrawSurface_Flip(g_pPrimaryDDSurface, 0, DDFLIP_WAIT);
    }
    return 1;
}

extern BYTE g_bHiRes, g_bInset;
extern int g_nMatteLoadCount, g_nHorizonStripWidth, g_nHorizonHalfWidth, g_nHorizonHeight;

// DrawHorizonBitmap @ 0x0044c800 -- __fastcall(ECX = horizontal sky offset, EDX = vertical offset).
// DrawHorizon @ 0x00443a80 is the sole caller.
// Wraps between two sky surfaces, with up to three BltFast calls; the inset matte
// preload counter comparison is unsigned, as established by CMP/JNC.
// FUNCTION: ROADRASH 0x0044c800
void __fastcall DrawHorizonBitmap(int nX, int nY)
{
    int nRemaining;
    LPDIRECTDRAWSURFACE pFirst, pSecond;
    RECT rect;

    if (g_dwRaceLoopActive) {
        nX = rr95_race_px(nX); nRemaining = g_dwScreenWidth;
        RestoreLostSurface(g_pBackBufferDDSurface);
        RestoreLostSurface(g_pSceneSurface2);
        RestoreLostSurface(g_pSceneSurface3);
        if (g_bInset && (DWORD)g_nMatteLoadCount++ < 3)
            LoadBitmapToSurface(BuildAssetPath("Images/", "Matte", ".BOB"), 640, 480, g_pBackBufferDDSurface), rr95_twin_after_matte();
        while (nX >= g_nHorizonStripWidth) nX -= g_nHorizonStripWidth;
        while (nX < 0) nX += g_nHorizonStripWidth;
        rect.top = nY;
        rect.bottom = rr95_race_px(g_nHorizonHeight);
        if (nX < g_nHorizonHalfWidth) {
            pFirst = g_pSceneSurface2;
            pSecond = g_pSceneSurface3;
        } else {
            pFirst = g_pSceneSurface3;
            pSecond = g_pSceneSurface2;
            nX -= g_nHorizonHalfWidth;
        }
        if (nX) {
            rect.left = g_nHorizonHalfWidth - nX;
            rect.right = g_nHorizonHalfWidth;
            IDirectDrawSurface_BltFast(g_pBackBufferDDSurface, rr95_wide_scene_inset(g_dwInsetX), g_dwInsetY + nY,
                                                pSecond, &rect, DDBLTFAST_WAIT);
            nRemaining -= nX;
        }
        rect.left = 0;
        rect.right = g_nHorizonHalfWidth < nRemaining ? g_nHorizonHalfWidth : nRemaining;
        IDirectDrawSurface_BltFast(g_pBackBufferDDSurface, rr95_wide_scene_inset(g_dwInsetX) + nX, g_dwInsetY + nY,
                                            pFirst, &rect, DDBLTFAST_WAIT);
        nRemaining -= rect.right; nRemaining = rr95_wide_sky_extend(rr95_wide_scene_inset(g_dwInsetX) + nX + rect.right, g_dwInsetY + nY, &pSecond, pFirst, &rect, nRemaining);
        rect.right = g_nHorizonHalfWidth < nRemaining ? g_nHorizonHalfWidth : nRemaining;
        if (rect.right)
            IDirectDrawSurface_BltFast(g_pBackBufferDDSurface, g_dwScreenWidth - rect.right + rr95_wide_scene_inset(g_dwInsetX),
                                                g_dwInsetY + nY, pSecond, &rect, DDBLTFAST_WAIT);
    }
}

// RenderHudOverlay @ 0x0044c9c0 -- __cdecl; overlays the dashboard at the bottom of the selected resolution.
// The low-resolution arm's int view reproduces retail's reload of the row count there; read plainly,
// that arm reuses the count already loaded for rect.bottom.
// FUNCTION: ROADRASH 0x0044c9c0
void RenderHudOverlay(void)
{
    RECT rect;
    int nY;

    if (g_dwRaceLoopActive) {
        rect.left = 0;
        rect.top = 0;
        rect.bottom = g_dwHudSurfaceRows;
        if (g_bHiRes) { rect.right = 640; nY = 480 - g_dwHudSurfaceRows; }
        else { rect.right = 320; nY = 240 - *(int *)&g_dwHudSurfaceRows; }
        RestoreLostSurface(g_pBackBufferDDSurface);
        RestoreLostSurface(g_pHudSurface);
        rr95_race_hud_blt(g_pBackBufferDDSurface, g_dwInsetX, g_dwInsetY + nY,
                                            g_pHudSurface, &rect, DDBLTFAST_WAIT | DDBLTFAST_SRCCOLORKEY);
    }
}

// DrawHudElement @ 0x0044ca50 -- __fastcall(ECX = value, EDX = x), y and vertical flag on stack, RET 8.
// Horizontal bars draw the background before a one-pixel-inset fill. Vertical
// bars draw the fill first, then the remaining empty region at the same position.
// FUNCTION: ROADRASH 0x0044ca50
void __fastcall DrawHudElement(int nValue, int nX, int nY, char bVertical)
{
    RECT background, fill;

    if (g_dwRaceLoopActive) {
        if (g_bHiRes) {
            if (bVertical) {
                fill.top = 0;
                fill.bottom = 31;
                background.top = 32;
                background.left = fill.left = 11;
                background.right = fill.right = 62;
                background.bottom = 63 - nValue;
            } else {
                fill.left = 62;
                fill.right = nValue * 2 + 62;
                fill.bottom = 16;
                background.left = 62;
                background.top = 16;
                fill.top = 0;
                background.right = 126;
                background.bottom = 34;
            }
        } else if (bVertical) {
            fill.top = 0;
            fill.bottom = 15;
            background.top = 16;
            background.left = fill.left = 6;
            background.right = fill.right = 31;
            background.bottom = 31 - (nValue >> 1);
        } else {
            fill.left = 31;
            fill.right = nValue + 31;
            fill.bottom = 8;
            background.left = 31;
            background.top = 8;
            fill.top = 0;
            background.right = 64;
            background.bottom = 18;
        }
        RestoreLostSurface(g_pBackBufferDDSurface);
        RestoreLostSurface(g_pMeterSurface); if (!bVertical && g_bMiniDash == 1 && rr95_race_scale8 != RR_RACE_SCALE_ONE) { rr95_race_minidash_health(g_pBackBufferDDSurface, g_dwInsetX + nX, g_dwInsetY + nY, g_pMeterSurface, &background, &fill); return; }
        if (bVertical) {
            rr95_race_hud_blt(g_pBackBufferDDSurface, g_dwInsetX + nX, g_dwInsetY + nY,
                                                g_pMeterSurface, &fill, DDBLTFAST_WAIT);
            rr95_race_hud_blt(g_pBackBufferDDSurface, g_dwInsetX + nX, g_dwInsetY + nY,
                                                g_pMeterSurface, &background, DDBLTFAST_WAIT);
        } else {
            rr95_race_hud_blt(g_pBackBufferDDSurface, g_dwInsetX + nX, g_dwInsetY + nY,
                                                g_pMeterSurface, &background, DDBLTFAST_WAIT);
            rr95_race_hud_blt(g_pBackBufferDDSurface, g_dwInsetX + nX + 1, g_dwInsetY + nY + 1,
                                                g_pMeterSurface, &fill, DDBLTFAST_WAIT);
        }
    }
}

// DrawHudBar @ 0x0044cc50 -- __fastcall(ECX = nitro units, EDX = x), y on stack, RET 4.
// Zero units still draw the background; nonzero units add the keyed fill without clamping.
// FUNCTION: ROADRASH 0x0044cc50
void __fastcall DrawHudBar(int nValue, int nX, int nY)
{
    RECT background, fill;

    if (g_dwRaceLoopActive) {
        if (g_bHiRes) {
            fill.left = background.left = 62;
            fill.top = 44;
            background.right = 172;
            background.bottom = 64;
            fill.right = nValue * 11 + 62;
            background.top = fill.bottom = 54;
        } else {
            fill.left = background.left = 31;
            fill.right = nValue * 5 + 31;
            background.top = fill.bottom = 27;
            fill.top = 22;
            background.right = 81;
            background.bottom = 32;
        }
        RestoreLostSurface(g_pBackBufferDDSurface);
        RestoreLostSurface(g_pMeterSurface);
        rr95_race_hud_blt(g_pBackBufferDDSurface, g_dwInsetX + nX, g_dwInsetY + nY,
                                            g_pMeterSurface, &background, DDBLTFAST_WAIT | DDBLTFAST_SRCCOLORKEY);
        if (nValue)
            rr95_race_hud_blt(g_pBackBufferDDSurface, g_dwInsetX + nX, g_dwInsetY + nY,
                                                g_pMeterSurface, &fill, DDBLTFAST_WAIT | DDBLTFAST_SRCCOLORKEY);
    }
}

#include "POLYGON.H"
#include "SPRITEQUAD.H"
// The four corners' bits, and the mask of an entirely collinear quad.
enum { POLYGON_ALL_CORNERS = 15, POLYGON_ALL_COLLINEAR = 0xff };

// ComputePolygonClipFlags @ 0x0044cd70 -- __fastcall(ECX = four x/y pairs), AL = mask.
// Signed cross products classify each corner. Collinear corners inherit their
// predecessor's orientation over three passes; an entirely collinear quad is 0xff.
// FUNCTION: ROADRASH 0x0044cd70
BYTE __fastcall ComputePolygonClipFlags(int *pPoints)
{
    BYTE bZero = 0;
    BYTE bPositive = 0;
    int nCross;
    int nEdgeX, nEdgeY;

    nCross = (pPoints[7] - pPoints[1]) * (pPoints[2] - pPoints[0]) +
             (pPoints[6] - pPoints[0]) * (pPoints[1] - pPoints[3]);
    if (nCross > 0) bPositive = 1;
    else if (!nCross) bZero = 1;

    nCross = (pPoints[4] - pPoints[2]) * (pPoints[1] - pPoints[3]) +
             (pPoints[0] - pPoints[2]) * (pPoints[3] - pPoints[5]);
    if (nCross > 0) bPositive |= 2;
    else if (!nCross) bZero |= 2;

    nEdgeY = pPoints[5] - pPoints[7];
    nEdgeX = pPoints[6] - pPoints[4];
    nCross = (pPoints[3] - pPoints[5]) * nEdgeX +
             (pPoints[2] - pPoints[4]) * nEdgeY;
    if (nCross > 0) bPositive |= 4;
    else if (!nCross) bZero |= 4;

    nCross = (pPoints[1] - pPoints[7]) * nEdgeX +
             (pPoints[0] - pPoints[6]) * nEdgeY;
    if (nCross > 0) bPositive |= 8;
    else if (!nCross) bZero |= 8;

    if (bZero == POLYGON_ALL_CORNERS) return POLYGON_ALL_COLLINEAR;
    bPositive |= ((bPositive >> 3) | (bPositive << 1)) & bZero;
    bPositive |= ((bPositive >> 3) | (bPositive << 1)) & bZero;
    bPositive |= ((bPositive >> 3) | (bPositive << 1)) & bZero;
    return bPositive;
}

#pragma pack(push, 1)
struct PolygonEdge {
    int nStartY; // 0x00
    int nEndY; // 0x04
    int nX; // 0x08, signed 16.16
    int nStepX; // 0x0c, signed 16.16
    BYTE bActive; // 0x10
    BYTE _pad11[0x14 - 0x11]; // 0x11
};

#pragma pack(pop)

typedef struct PolygonEdge PolygonEdge;
STATIC_ASSERT(sizeof(PolygonEdge) == 0x14, PolygonEdgeSize);

// ClipPolygonEdges @ 0x0044ce60 -- __fastcall(ECX = four x/y pairs, EDX = flags).
// Returns a boolean in AL. The corner mask repairs concave/crossed quads before
// reordering; midpoint division truncates toward zero. Texture orientation mode
// also toggles the current quad queue node's bFlipX for reversed winding.
// FUNCTION: ROADRASH 0x0044ce60
BYTE __fastcall ClipPolygonEdges(int *pPoints, DWORD dwFlags)
{
    BYTE bReverse;
    int nFirst;
    int nSecond;
    int nX;
    int nY;
    int nOtherX;
    int nOtherY;

    switch (ComputePolygonClipFlags(pPoints)) {
    case 1:
        pPoints[0] = (pPoints[6] + pPoints[2]) / 2;
        pPoints[1] = (pPoints[7] + pPoints[3]) / 2;
        bReverse = 1;
        break;
    case 2:
        pPoints[2] = (pPoints[0] + pPoints[4]) / 2;
        pPoints[3] = (pPoints[5] + pPoints[1]) / 2;
        bReverse = 1;
        break;
    case 3:
        nX = pPoints[4]; pPoints[4] = pPoints[6]; pPoints[6] = nX;
        nY = pPoints[5]; pPoints[5] = pPoints[7]; pPoints[7] = nY;
        bReverse = 0;
        break;
    case 4:
        pPoints[4] = (pPoints[6] + pPoints[2]) / 2;
        pPoints[5] = (pPoints[7] + pPoints[3]) / 2;
        bReverse = 1;
        break;
    case 5:
        return 0;
    case 6:
        nX = pPoints[0]; pPoints[0] = pPoints[6]; pPoints[6] = nX;
        nY = pPoints[1]; pPoints[1] = pPoints[7]; pPoints[7] = nY;
        bReverse = 0;
        break;
    case 7:
        pPoints[6] = (pPoints[0] + pPoints[4]) / 2;
        pPoints[7] = (pPoints[5] + pPoints[1]) / 2;
        bReverse = 0;
        break;
    case 8:
        pPoints[6] = (pPoints[0] + pPoints[4]) / 2;
        pPoints[7] = (pPoints[5] + pPoints[1]) / 2;
        bReverse = 1;
        break;
    case 9:
        nX = pPoints[2]; pPoints[2] = pPoints[4]; pPoints[4] = nX;
        nY = pPoints[3]; pPoints[3] = pPoints[5]; pPoints[5] = nY;
        bReverse = 0;
        break;
    case 10:
        return 0;
    case 11:
        pPoints[4] = (pPoints[6] + pPoints[2]) / 2;
        pPoints[5] = (pPoints[7] + pPoints[3]) / 2;
        bReverse = 0;
        break;
    case 12:
        nX = pPoints[0]; pPoints[0] = pPoints[2]; pPoints[2] = nX;
        nY = pPoints[1]; pPoints[1] = pPoints[3]; pPoints[3] = nY;
        bReverse = 0;
        break;
    case 13:
        pPoints[2] = (pPoints[0] + pPoints[4]) / 2;
        pPoints[3] = (pPoints[5] + pPoints[1]) / 2;
        bReverse = 0;
        break;
    case 14:
        pPoints[0] = (pPoints[6] + pPoints[2]) / 2;
        pPoints[1] = (pPoints[7] + pPoints[3]) / 2;
        bReverse = 0;
        break;
    case 15:
        bReverse = 0;
        break;
    case 0:
        bReverse = 1;
        break;
    case 0xff:
        bReverse = 1;
        break;
    default:
        return 0;
    }

    if (dwFlags & POLYGON_TEXTURE_ORIENTATION) {
        nFirst = bReverse;
        if (nFirst) g_pQuadQueueNextNode->bFlipX = !g_pQuadQueueNextNode->bFlipX;
    } else if (dwFlags & POLYGON_X_ORDER) {
        // In this branch nSecond tracks the leftmost corner and nFirst the next one.
        if (pPoints[2] > pPoints[0]) { nSecond = 0; nFirst = 1; }
        else { nSecond = 1; nFirst = 0; }
        if (pPoints[4] < pPoints[nSecond * 2]) {
            nFirst = nSecond;
            nSecond = 2;
        } else if (pPoints[4] < pPoints[nFirst * 2]) nFirst = 2;
        if (pPoints[6] < pPoints[nSecond * 2]) {
            nFirst = nSecond;
            nSecond = 3;
        } else if (pPoints[6] < pPoints[nFirst * 2]) nFirst = 3;
        if (pPoints[nSecond * 2 + 1] <= pPoints[nFirst * 2 + 1]) nFirst = nSecond;
    } else {
        if (pPoints[3] > pPoints[1]) { nFirst = 0; nSecond = 1; }
        else { nFirst = 1; nSecond = 0; }
        if (pPoints[5] < pPoints[nFirst * 2 + 1]) {
            nSecond = nFirst;
            nFirst = 2;
        } else if (pPoints[5] < pPoints[nSecond * 2 + 1]) nSecond = 2;
        if (pPoints[7] < pPoints[nFirst * 2 + 1]) {
            nSecond = nFirst;
            nFirst = 3;
        } else if (pPoints[7] < pPoints[nSecond * 2 + 1]) nSecond = 3;
        if (bReverse) nFirst = g_abTopEdgeStartCornerReversed[nFirst + nSecond * 4];
        else nFirst = g_abTopEdgeStartCorner[nFirst + nSecond * 4];
    }

    if (bReverse) {
        switch (nFirst) {
        case 0:
            nX = pPoints[2]; pPoints[2] = pPoints[6]; pPoints[6] = nX;
            nY = pPoints[3]; pPoints[3] = pPoints[7]; pPoints[7] = nY;
            break;
        case 1:
            nX = pPoints[0]; pPoints[0] = pPoints[2]; pPoints[2] = nX;
            nY = pPoints[1]; pPoints[1] = pPoints[3]; pPoints[3] = nY;
            nOtherX = pPoints[4]; pPoints[4] = pPoints[6]; pPoints[6] = nOtherX;
            nOtherY = pPoints[5]; pPoints[5] = pPoints[7]; pPoints[7] = nOtherY;
            break;
        case 2:
            nX = pPoints[0]; pPoints[0] = pPoints[4]; pPoints[4] = nX;
            nY = pPoints[1]; pPoints[1] = pPoints[5]; pPoints[5] = nY;
            break;
        case 3:
            nX = pPoints[0]; pPoints[0] = pPoints[6]; pPoints[6] = nX;
            nY = pPoints[1]; pPoints[1] = pPoints[7]; pPoints[7] = nY;
            nOtherX = pPoints[2]; pPoints[2] = pPoints[4]; pPoints[4] = nOtherX;
            nOtherY = pPoints[3]; pPoints[3] = pPoints[5]; pPoints[5] = nOtherY;
            break;
        }
    } else {
        switch (nFirst) {
        case 1:
            nX = pPoints[2];
            pPoints[2] = pPoints[4]; pPoints[4] = pPoints[6];
            pPoints[6] = pPoints[0]; pPoints[0] = nX;
            nY = pPoints[3];
            pPoints[3] = pPoints[5]; pPoints[5] = pPoints[7];
            pPoints[7] = pPoints[1]; pPoints[1] = nY;
            break;
        case 2:
            nX = pPoints[0]; pPoints[0] = pPoints[4]; pPoints[4] = nX;
            nY = pPoints[1]; pPoints[1] = pPoints[5]; pPoints[5] = nY;
            nOtherX = pPoints[2]; pPoints[2] = pPoints[6]; pPoints[6] = nOtherX;
            nOtherY = pPoints[3]; pPoints[3] = pPoints[7]; pPoints[7] = nOtherY;
            break;
        case 3:
            nX = pPoints[6];
            pPoints[6] = pPoints[4]; pPoints[4] = pPoints[2];
            pPoints[2] = pPoints[0]; pPoints[0] = nX;
            nY = pPoints[7];
            pPoints[7] = pPoints[5]; pPoints[5] = pPoints[3];
            pPoints[3] = pPoints[1]; pPoints[1] = nY;
            break;
        }
    }
    return 1;
}

// The back-buffer lock byte, both start-corner maps and the flat-polygon mask form
// the polygon clipper's block in retail order; FillFlatColorQuad's next-corner literals follow it.
// GLOBAL: ROADRASH 0x00475620
BYTE g_bBackBufferDDLocked = 0;
// GLOBAL: ROADRASH 0x00475628
signed char g_abTopEdgeStartCorner[16] = {
    -1, 0, -1, 3, 0, -1, 1, -1, -1, 1, -1, 2, 3, -1, 2, -1
};
// GLOBAL: ROADRASH 0x00475638
signed char g_abTopEdgeStartCornerReversed[16] = {
    -1, 1, -1, 0, 1, -1, 2, -1, -1, 2, -1, 3, 0, -1, 3, -1
};
// GLOBAL: ROADRASH 0x00475648
DWORD g_dwFlatPolygonMask = 0x10;

// RasterizeQuadQueue @ 0x0044d300 follows below; the fill pair from
// 0x0044d620 follows it. Their mask and the two corner maps above
// remain here; RENDERLIST.C owns the shared race-loop flag.

#include "TEXTURE.H"
#include "SKINBLIT.H"

#include "DYNFRAME.H"

// RasterizeQuadQueue @ 0x0044d300 -- no arguments, C default __cdecl; always returns 1.
// BuildSceneRenderList supplies the linked 64-byte nodes. Outside the race loop, or
// after a failed surface lock, the queue is left intact. Accepted processing consumes it,
// including culled/null-resource nodes; each cull updates only bounds reached so far.
// FUNCTION: ROADRASH 0x0044d300
DWORD RasterizeQuadQueue(void)
{
    DWORD dwFlags;
    DDSURFACEDESC desc;
    struct DynamicFrame *pTexture;
    int *pPoints;
    int nBound;
    BYTE *pFlipX;
    BYTE *pFlipY;

    if (!g_dwRaceLoopActive) return 1;
    if (!g_bBackBufferDDLocked) {
        if (LockSurface(g_pBackBufferDDSurface, &desc)) {
            g_dwRenderPitch = desc.lPitch;
            g_bBackBufferDDLocked = 1;
            g_pFrameBuffer = (BYTE *)desc.lpSurface + desc.lPitch * g_dwInsetY + rr95_wide_scene_inset(g_dwInsetX);
        }
    }
    if (g_bBackBufferDDLocked) {
        rr95_distance_haze_raster(); for (; g_pQuadQueueNextNode; g_pQuadQueueNextNode = g_pQuadQueueNextNode->pNext) {
            pTexture = g_pQuadQueueNextNode->pTexture;
            if (!pTexture) continue;
            rr95_distance_haze_quad(g_pQuadQueueNextNode->bPad3F); rr95_distance_haze_at(g_pQuadQueueNextNode); dwFlags = pTexture->dwFlags;
            pPoints = g_pQuadQueueNextNode->aPoints;
            nBound = pPoints[6];
            if (pPoints[4] <= nBound) nBound = pPoints[4];
            if (pPoints[2] <= nBound) nBound = pPoints[2];
            if (pPoints[0] <= nBound) nBound = pPoints[0];
            g_nClipLowX = nBound;
            if (nBound > (int)g_dwRenderWidth) continue;
            nBound = pPoints[6];
            if (nBound <= pPoints[4]) nBound = pPoints[4];
            if (nBound <= pPoints[2]) nBound = pPoints[2];
            if (nBound <= pPoints[0]) nBound = pPoints[0];
            g_nClipHighX = nBound;
            if (nBound < (int)g_dwRenderLeftBound) continue;
            nBound = pPoints[5];
            if (pPoints[7] <= nBound) nBound = pPoints[7];
            if (pPoints[3] <= nBound) nBound = pPoints[3];
            if (pPoints[1] <= nBound) nBound = pPoints[1];
            g_nClipLowY = nBound;
            if (nBound > (int)g_dwRenderBottom) continue;
            nBound = pPoints[5];
            if (nBound <= pPoints[7]) nBound = pPoints[7];
            if (nBound <= pPoints[3]) nBound = pPoints[3];
            if (nBound <= pPoints[1]) nBound = pPoints[1];
            g_nClipHighY = nBound;
            if (nBound < (int)g_dwRenderTop) continue;

            if (g_dwFlatPolygonMask & dwFlags) {
                if (pTexture->dwMagic == TEXTURE_FLAT_NODE) FillFlatColorQuad(pPoints, g_pQuadQueueNextNode->bIndex);
                else FillFlatColorQuad(pPoints, (BYTE)pTexture->dwFlatColor);
                continue;
            }
            if (!ClipPolygonEdges(pPoints, dwFlags)) continue;
            if (dwFlags & TEXTURE_REMAP_SKIN) BlitRemappedSkinBitmap(g_pQuadQueueNextNode);

            g_aTextureQuadVertices[0].nX = (short)pPoints[0];
            g_aTextureQuadVertices[0].nY = (short)pPoints[1];
            pFlipX = &g_pQuadQueueNextNode->bFlipX;
            if (*pFlipX) g_aTextureQuadVertices[0].wU = (WORD)g_pQuadQueueNextNode->nSrcRight - 1;
            else g_aTextureQuadVertices[0].wU = (WORD)g_pQuadQueueNextNode->nSrcLeft + 1;
            pFlipY = &g_pQuadQueueNextNode->bFlipY;
            g_aTextureQuadVertices[0].wV = *pFlipY ? (WORD)g_pQuadQueueNextNode->nSrcBottom - 1 : (WORD)g_pQuadQueueNextNode->nSrcTop + 1;
            g_aTextureQuadVertices[1].nX = (short)pPoints[2];
            g_aTextureQuadVertices[1].nY = (short)pPoints[3];
            g_aTextureQuadVertices[1].wU = *pFlipX ? (WORD)g_pQuadQueueNextNode->nSrcLeft + 1 : (WORD)g_pQuadQueueNextNode->nSrcRight - 1;
            g_aTextureQuadVertices[1].wV = *pFlipY ? (WORD)g_pQuadQueueNextNode->nSrcBottom - 1 : (WORD)g_pQuadQueueNextNode->nSrcTop + 1;
            g_aTextureQuadVertices[2].nX = (short)pPoints[4];
            g_aTextureQuadVertices[2].nY = (short)pPoints[5];
            g_aTextureQuadVertices[2].wU = *pFlipX ? (WORD)g_pQuadQueueNextNode->nSrcLeft + 1 : (WORD)g_pQuadQueueNextNode->nSrcRight - 1;
            g_aTextureQuadVertices[2].wV = *pFlipY ? (WORD)g_pQuadQueueNextNode->nSrcTop + 1 : (WORD)g_pQuadQueueNextNode->nSrcBottom - 1;
            g_aTextureQuadVertices[3].nX = (short)pPoints[6];
            g_aTextureQuadVertices[3].nY = (short)pPoints[7];
            g_aTextureQuadVertices[3].wU = *pFlipX ? (WORD)g_pQuadQueueNextNode->nSrcRight - 1 : (WORD)g_pQuadQueueNextNode->nSrcLeft + 1;
            g_aTextureQuadVertices[3].wV = *pFlipY ? (WORD)g_pQuadQueueNextNode->nSrcTop + 1 : (WORD)g_pQuadQueueNextNode->nSrcBottom - 1;
            rr95_bike_shadows_quad((dwFlags & TEXTURE_REMAP_SKIN) != 0, g_pQuadQueueNextNode->bIndex); rr95_twin_quad((dwFlags & TEXTURE_REMAP_SKIN) != 0, g_pQuadQueueNextNode->bIndex, g_pQuadQueueNextNode); DrawTexturedQuad(); rr95_bike_shadow_lut = 0; rr95_twin_quad(0, 0, 0);
        }
    }
    return 1;
}

// Included on purpose: its declarations are part of the count FillFlatColorQuad compiles under.
#include <process.h>

// FillFlatColorQuad @ 0x0044d620 -- __fastcall(ECX = four x/y pairs, DL = color).
// The queue supplies inclusive y bounds and an exclusive right edge. Degenerate
// corners select different endpoint ownership tables. Division is split into
// signed quotient/remainder before 16.16 conversion, including for negative slopes.
// FUNCTION: ROADRASH 0x0044d620
void __fastcall FillFlatColorQuad(int *pPoints, BYTE bColor)
{
    const BYTE *pNext;
    int nDx1;
    int nDy0;
    int nStart;
    int nEnd;
    int nY;
    int nRight;
    PolygonEdge edges[4];
    int nX;
    int nDy1;
    BYTE *pRow;
    int nLeft;
    PolygonEdge active[2]; // the row's two edges, in either order

    if (g_nClipHighY > (int)g_dwRenderBottom) g_nClipHighY = g_dwRenderBottom;
    pRow = g_pFrameBuffer + g_nClipLowY * g_dwRenderPitch;
    if (g_nClipLowY == g_nClipHighY) {
        nLeft = g_nClipLowX;
        if (nLeft <= (int)g_dwRenderLeftBound) nLeft = g_dwRenderLeftBound;
        nRight = g_nClipHighX;
        if ((int)g_dwRenderWidth <= nRight) nRight = g_dwRenderWidth;
        FillBuffer(nRight - nLeft, bColor, pRow + nLeft);
        return;
    }

    ClipPolygonEdges(pPoints, 0);
    // STRING: ROADRASH 0x0047567c
    if (pPoints[2] == pPoints[0] && pPoints[1] == pPoints[3]) pNext = (const BYTE *)"\0\3\1\2\0\3\1\2";
    // STRING: ROADRASH 0x00475670
    else if (pPoints[2] == pPoints[4] && pPoints[5] == pPoints[3]) pNext = (const BYTE *)"\3\1\0\2\3\1\0\2";
    // STRING: ROADRASH 0x00475664
    else if (pPoints[6] == pPoints[4] && pPoints[5] == pPoints[7]) pNext = (const BYTE *)"\3\0\2\1\3\0\2\1";
    // STRING: ROADRASH 0x00475658
    else if (pPoints[6] == pPoints[0] && pPoints[1] == pPoints[7]) pNext = (const BYTE *)"\2\0\1\3\2\0\1\3";
    // STRING: ROADRASH 0x0047564c
    else pNext = (const BYTE *)"\2\3\0\1\3\0\1\2";

    if (pPoints[1] == pPoints[3]) edges[0].bActive = 0;
    else {
        int nDx0;
        if (pPoints[1] < pPoints[3]) {
            nDx0 = pPoints[2] - pPoints[0];
            nDy0 = pPoints[3] - pPoints[1];
            edges[0].nStartY = pPoints[1];
            edges[0].nEndY = pPoints[3];
            if (edges[0].nEndY < pPoints[pNext[0] * 2 + 1]) --edges[0].nEndY;
            nX = pPoints[0];
        } else {
            nDx0 = pPoints[0] - pPoints[2];
            nDy0 = pPoints[1] - pPoints[3];
            edges[0].nStartY = pPoints[3];
            edges[0].nEndY = pPoints[1];
            if (edges[0].nEndY < pPoints[pNext[4] * 2 + 1]) --edges[0].nEndY;
            nX = pPoints[2];
        }
        edges[0].bActive = 1;
        edges[0].nX = nX << 16;
        if (nDy0) edges[0].nStepX = ((nDx0 % nDy0) << 16) / nDy0 + ((nDx0 / nDy0) << 16);
    }
    if (pPoints[5] == pPoints[3]) edges[1].bActive = 0;
    else {
        if (pPoints[3] < pPoints[5]) {
            nDx1 = pPoints[4] - pPoints[2];
            nDy1 = pPoints[5] - pPoints[3];
            edges[1].nStartY = pPoints[3];
            edges[1].nEndY = pPoints[5];
            if (edges[1].nEndY < pPoints[pNext[1] * 2 + 1]) --edges[1].nEndY;
            edges[1].nX = pPoints[2] << 16;
        } else {
            nDx1 = pPoints[2] - pPoints[4];
            nDy1 = pPoints[3] - pPoints[5];
            edges[1].nStartY = pPoints[5];
            edges[1].nEndY = pPoints[3];
            if (edges[1].nEndY < pPoints[pNext[5] * 2 + 1]) --edges[1].nEndY;
            edges[1].nX = pPoints[4] << 16;
        }
        edges[1].bActive = 1;
        if (nDy1) edges[1].nStepX = ((nDx1 % nDy1) << 16) / nDy1 + ((nDx1 / nDy1) << 16);
    }
    if (pPoints[5] == pPoints[7]) edges[2].bActive = 0;
    else {
        int nDy2;
        int nDx2;
        if (pPoints[5] < pPoints[7]) {
            nDx2 = pPoints[6] - pPoints[4];
            nDy2 = pPoints[7] - pPoints[5];
            edges[2].nStartY = pPoints[5];
            edges[2].nEndY = pPoints[7];
            if (edges[2].nEndY < pPoints[pNext[2] * 2 + 1]) --edges[2].nEndY;
            edges[2].nX = pPoints[4] << 16;
        } else {
            nDx2 = pPoints[4] - pPoints[6];
            nDy2 = pPoints[5] - pPoints[7];
            edges[2].nStartY = pPoints[7];
            edges[2].nEndY = pPoints[5];
            if (edges[2].nEndY < pPoints[pNext[6] * 2 + 1]) --edges[2].nEndY;
            edges[2].nX = pPoints[6] << 16;
        }
        edges[2].bActive = 1;
        if (nDy2) edges[2].nStepX = ((nDx2 % nDy2) << 16) / nDy2 + ((nDx2 / nDy2) << 16);
    }
    if (pPoints[1] == pPoints[7]) edges[3].bActive = 0;
    else {
        int nDx3;
        int nDy3;
        if (pPoints[7] < pPoints[1]) {
            nDx3 = pPoints[0] - pPoints[6];
            nDy3 = pPoints[1] - pPoints[7];
            edges[3].nStartY = pPoints[7];
            edges[3].nEndY = pPoints[1];
            if (edges[3].nEndY < pPoints[pNext[3] * 2 + 1]) --edges[3].nEndY;
            edges[3].nX = pPoints[6] << 16;
        } else {
            nDx3 = pPoints[6] - pPoints[0];
            nDy3 = pPoints[7] - pPoints[1];
            edges[3].nStartY = pPoints[1];
            edges[3].nEndY = pPoints[7];
            if (edges[3].nEndY < pPoints[pNext[7] * 2 + 1]) --edges[3].nEndY;
            edges[3].nX = pPoints[0] << 16;
        }
        edges[3].bActive = 1;
        if (nDy3) edges[3].nStepX = ((nDx3 % nDy3) << 16) / nDy3 + ((nDx3 / nDy3) << 16);
    }

    {
        BYTE bRight;
        PolygonEdge *pEdge;

        bRight = 0;
        active[0].bActive = 0;
        for (nY = g_nClipLowY; nY <= g_nClipHighY; ++nY) {
            if (!active[0].bActive || !bRight) {
                for (pEdge = edges; pEdge < edges + 4; ++pEdge) {
                    if (pEdge->nStartY == nY && pEdge->bActive) {
                        if (!active[0].bActive) active[0] = *pEdge;
                        else if (!bRight) {
                            active[1] = *pEdge;
                            bRight = active[1].bActive;
                        }
                    }
                }
            }
            if ((int)g_dwRenderTop <= nY) {
                if (active[0].nX < active[1].nX) { nStart = active[0].nX >> 16; nEnd = active[1].nX; }
                else { nStart = active[1].nX >> 16; nEnd = active[0].nX; }
                nEnd >>= 16;
                // Read through int views: plain casts move FillFlatColorQuad off
                // retail's registers.
                if (nStart < *(int *)&g_dwRenderLeftBound) nStart = g_dwRenderLeftBound;
                if (*(int *)&g_dwRenderWidth < nEnd) nEnd = g_dwRenderWidth;
                if (nStart < nEnd) FillBuffer(nEnd - nStart, bColor, pRow + nStart);
            }
            if (active[0].nEndY == nY) active[0].bActive = 0;
            else active[0].nX += active[0].nStepX;
            if (active[1].nEndY == nY) bRight = 0;
            else active[1].nX += active[1].nStepX;
            pRow += g_dwRenderPitch;
        }
    }
}

// FillBuffer @ 0x0044db30 -- __fastcall(ECX = byte count, DL = color), stack = destination.
// Retail is inline assembly: bytes up to dword alignment, a dword fill, then the byte tail.
// FUNCTION: ROADRASH 0x0044db30
void __fastcall FillBuffer(int nCount, BYTE bColor, BYTE *pDestination);
