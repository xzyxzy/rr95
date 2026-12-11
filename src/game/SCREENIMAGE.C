#if defined(_WIN64)
#include "../compat/screen_images_native.h"
#endif
#include "../compat/jpeg_windows_types.h"
#include "../compat/restroom_pictures_bridge.h"
// Result, screen and scene art names, then screen-surface recovery, pixel conversion, the screen-image cache,
// JPEG loading, and back-buffer restore and capture, 0x0041d7d0..0x0041ea20.
#include "MENUINPUT.H"
#include <stdio.h>

// The pixel-format flag, ahead of the art-path literals. InitializePixelFormatTable below sets it.
// GLOBAL: ROADRASH 0x00468964
BYTE g_bPixelFormatTableReady = 0;

char *__fastcall GetBikerName(BYTE);

extern signed char g_bScreenArtVariant;
extern char g_szScreenArtName[MAX_PATH];

// GetResultScreenArtName @ 0x0041d7d0 -- __fastcall(ECX = old screen, EDX = new screen), stack = artwork index, RET 4.
// The index is stored as a signed byte even for unsupported screens. Zero cycles 1..6.
// The arms are ordered so cl 10 pools their art paths as retail does; it still lays out
// the arms and the jump table by case value.
// FUNCTION: ROADRASH 0x0041d7d0
char *__fastcall GetResultScreenArtName(int nOldScreen, int nScreen, UINT nArtwork)
{
    if (!nArtwork) {
        if (g_bScreenArtVariant == 6) g_bScreenArtVariant = 1;
        else g_bScreenArtVariant++;
    } else {
        g_bScreenArtVariant = (signed char)nArtwork;
    }
    switch (nScreen) {
    case MENU_SCREEN_RESTROOM:
        if (nOldScreen != MENU_SCREEN_JUKEBOX && nOldScreen != MENU_SCREEN_INPUT &&
            nOldScreen != MENU_SCREEN_GRAPHICS) {
            sprintf(g_szScreenArtName, "Restroom/Rest%d", g_bScreenArtVariant);
            return g_szScreenArtName;
        }
        return 0;
    case MENU_SCREEN_WIN:
        if (g_abLocalPlayer[PLAYER_LEVEL] == LAST_LEVEL && g_abLocalPlayer[PLAYER_COURSES_WON] == ALL_COURSES_WON) return "Results/Finale";
        sprintf(g_szScreenArtName, "Results/Win%d", g_bScreenArtVariant);
        return g_szScreenArtName;
    case MENU_SCREEN_LOSE:
        sprintf(g_szScreenArtName, "Results/Lose%d", g_bScreenArtVariant);
        return g_szScreenArtName;
    case MENU_SCREEN_BUST:
        sprintf(g_szScreenArtName, "Results/Bust%d", g_bScreenArtVariant);
        return g_szScreenArtName;
    case MENU_SCREEN_WRECK:
        sprintf(g_szScreenArtName, "Results/Wreck%d", g_bScreenArtVariant);
        return g_szScreenArtName;
    case MENU_SCREEN_LEVEL:
        sprintf(g_szScreenArtName, "Results/Level%d", g_abLocalPlayer[PLAYER_LEVEL]);
        return g_szScreenArtName;
    case MENU_SCREEN_LOADING:
        sprintf(g_szScreenArtName, "Chars/%s-F", GetBikerName(g_abLocalPlayer[PLAYER_CHARACTER]));
        return g_szScreenArtName;
    }
    return 0;
}

#include "SCREENFLOW.H"

char __fastcall GetRacerResponse(BYTE);

extern BYTE g_bChatUsedMask;
extern char g_szChatArtName[MAX_PATH];

// The bike screen's text id is this plus the bike's place in the showroom lists below.
#define BIKE_TEXT_ID_BASE 128

// GetScreenArtName @ 0x0041d970 -- __fastcall(ECX = old screen, EDX = new screen),
// stack = dialog text id, RET 4. Selects still artwork, not video playback.
// Schmooze avoids previously selected portraits; entry from the Klub resets the
// mask to the player's character. The invalid bike-id path returns id - 128.
// The arms are ordered so cl 10 pools the art names as retail does; it still lays out
// both switches' arms and jump tables by case value.
// FUNCTION: ROADRASH 0x0041d970
char *__fastcall GetScreenArtName(int nOldScreen, int nScreen, int nTextId)
{
    BYTE bRacer;
    char *pszArt;

    switch (nScreen) {
    case MENU_SCREEN_CREDITS: return "Credits";
    case MENU_SCREEN_MAIN: return "Main";
    case MENU_SCREEN_MANO: return "Chars/ManoMano";
    case MENU_SCREEN_TRACKS:
    case MENU_SCREEN_NETWORK_TRACKS:
    case MENU_SCREEN_BULLETIN: return "Postcard";
    case MENU_SCREEN_STREET: return "Street";
    case MENU_SCREEN_OLLEYS: return "Olleys";
    case MENU_SCREEN_KLUB: return "Panzer";
    case MENU_SCREEN_BIKE:
        nTextId -= BIKE_TEXT_ID_BASE;
        switch (nTextId) {
        case 0: return "Bikes/Rat/Banzai";
        case 2: return "Bikes/Rat/Kamikaze";
        case 4: return "Bikes/Rat/Killer";
        case 3: return "Bikes/Rat/Perro";
        case 1: return "Bikes/Rat/Corsair";
        case 5: return "Bikes/Sport/Diablo";
        case 6: return "Bikes/Sport/Kamikaze";
        case 7: return "Bikes/Sport/Stiletto";
        case 8: return "Bikes/Sport/DMG";
        case 9: return "Bikes/Sport/Perro";
        case 10: return "Bikes/Super/Banzai";
        case 11: return "Bikes/Super/Diablo";
        case 12: return "Bikes/Super/Stiletto";
        case 13: return "Bikes/Super/Corsair";
        case 14: return "Bikes/Super/Kamikaze";
        }
#if defined(_WIN64)
        return 0;
#else
        return (char *)nTextId;
#endif
    case MENU_SCREEN_SCHMOOZE:
        if (nOldScreen == MENU_SCREEN_KLUB) {
            g_bChatUsedMask = (BYTE)(1 << (g_abLocalPlayer[PLAYER_CHARACTER] - 1));
        }
        do {
            bRacer = (BYTE)(rand() % 8);
        } while (g_bChatUsedMask & (1 << bRacer));
        g_bChatUsedMask |= (BYTE)(1 << bRacer);
        sprintf(g_szChatArtName, "Chars/%s-%c", GetBikerName((BYTE)(bRacer + 1)),
                GetRacerResponse(bRacer));
        pszArt = g_szChatArtName;
        break;
    default:
        return GetResultScreenArtName(nOldScreen, nScreen, rand() % 6 + 1);
    }
    return pszArt;
}

// GetSceneName @ 0x0041dbc0 -- __fastcall(ECX = screen, EDX = control), EAX = artwork name or null.
// Sierra alone has alternate artwork. Character and bike control ids are not their data-table indices.
// The arms are ordered so cl 10 pools the scene names as retail does; it still lays out
// both switches' arms and jump tables by case value.
// FUNCTION: ROADRASH 0x0041dbc0
char *__fastcall GetSceneName(int nScreen, const MenuControl *pControl)
{
    switch ((int)pControl->dwCtrlId) {
    case CONTROL_CITY:
        return g_abLocalPlayer[PLAYER_COURSES_WON] & 1 ? "Postcard/QCity" : "Postcard/City";
    case CONTROL_SIERRA:
        if (g_abLocalPlayer[PLAYER_COURSES_WON] & 2) return g_bAlternateArtwork ? "Postcard/QSierraR" : "Postcard/QSierra";
        return g_bAlternateArtwork ? "Postcard/SierraR" : "Postcard/Sierra";
    case CONTROL_PENINSULA:
        return g_abLocalPlayer[PLAYER_COURSES_WON] & 4 ? "Postcard/QPenin" : "Postcard/Penin";
    case CONTROL_NAPA:
        return g_abLocalPlayer[PLAYER_COURSES_WON] & 8 ? "Postcard/QNapa" : "Postcard/Napa";
    case CONTROL_PCH:
        return g_abLocalPlayer[PLAYER_COURSES_WON] & 0x10 ? "Postcard/QPCH" : "Postcard/PCH";
    case 13:
        if (nScreen == MENU_SCREEN_NETWORK_TRACKS) return "Postcard/Klub";
        break;
    case 6:
        if (nScreen == MENU_SCREEN_TRACKS) return rr95_restroom_every() ? rr95_restroom_postcard() : rand() % 2 ? "Postcard/RestA" : "Postcard/RestB";
        break;
    case 32: return "Chars/Axle-N";
    case 33: return "Chars/Bose-N";
    case 34: return "Chars/Cydney-N";
    case 35: return "Chars/Jon-N";
    case 36: return "Chars/Pearl-N";
    case 37: return "Chars/Rhonda-N";
    case 38: return "Chars/Jim-N";
    case 39: return "Chars/Mike-N";
    case 48:
        if (nScreen == MENU_SCREEN_BULLETIN) return "Postcard/Klub";
        if (nScreen == MENU_SCREEN_STREET) return "Street/Klub";
        break;
    case 50: return "Street/Olley";
    case 8:
        if (nScreen == MENU_SCREEN_STREET) return "Street/Home";
        break;
    case 96: return "Showroom/Rat/Banzai";
    case 98: return "Showroom/Rat/Kamikaze";
    case 100: return "Showroom/Rat/Killer";
    case 99: return "Showroom/Rat/Perro";
    case 97: return "Showroom/Rat/Corsair";
    case 101: return "Showroom/Sport/Diablo";
    case 102: return "Showroom/Sport/Kamikaze";
    case 103: return "Showroom/Sport/Stiletto";
    case 104: return "Showroom/Sport/DMG";
    case 105: return "Showroom/Sport/Perro";
    case 106: return "Showroom/Super/Banzai";
    case 107: return "Showroom/Super/Diablo";
    case 108: return "Showroom/Super/Stiletto";
    case 109: return "Showroom/Super/Corsair";
    case 110: return "Showroom/Super/Kamikaze";
    case 90:
        switch (nScreen) {
        case MENU_SCREEN_RAT: return "Showroom/Rat/Bikes";
        case MENU_SCREEN_SPORT: return "Showroom/Sport/Bikes";
        case MENU_SCREEN_SUPER: return "Showroom/Super/Bikes";
        }
        return 0;
    case 290:
        if (nScreen == MENU_SCREEN_NETWORK_TRACKS) return rr95_restroom_every() ? rr95_restroom_postcard() : rand() % 2 ? "Postcard/RestA" : "Postcard/RestB";
        break;
    }
    return 0;
}

// Screen-surface recovery, pixel conversion, the screen-image cache, JPEG loading, and back-buffer restore and capture, 0x0041df60..0x0041ea20.
#include "UIRENDER.H"

#define RESTORE_GROUP_MENU 1
#define RESTORE_GROUP_RACE (-1)

// Keep the pixel table ahead of recovery so its SDK pointer comparisons retain retail's operand order.
extern WORD g_awRgb555ToPixel[32768];

void RestorePoolScratchMark(void); // 0x004149f0

// RestoreLostSurface @ 0x0041df60 -- __fastcall(ECX = surface).
// Restores lost surfaces and their contents.
// The three menu surfaces and four race surfaces are restored as separate groups.
// FUNCTION: ROADRASH 0x0041df60
void __fastcall RestoreLostSurface(LPDIRECTDRAWSURFACE pSurface)
{
    if (IDirectDrawSurface_IsLost(pSurface)) {
        int nRestoreGroup = 0;
        if (pSurface == g_pBackBuffer || pSurface == g_pOverlaySurface ||
            g_pPrimarySurface == pSurface) {
            IDirectDrawSurface_Restore(g_pBackBuffer);
            IDirectDrawSurface_Restore(g_pOverlaySurface);
            IDirectDrawSurface_Restore(g_pPrimarySurface);
            nRestoreGroup = RESTORE_GROUP_MENU;
        } else if (g_pMeterSurface == pSurface || g_pHudSurface == pSurface ||
                   g_pSceneSurface2 == pSurface || g_pSceneSurface3 == pSurface) {
            IDirectDrawSurface_Restore(g_pMeterSurface);
            IDirectDrawSurface_Restore(g_pHudSurface);
            IDirectDrawSurface_Restore(g_pSceneSurface2);
            IDirectDrawSurface_Restore(g_pSceneSurface3);
            nRestoreGroup = RESTORE_GROUP_RACE;
        } else {
            IDirectDrawSurface_Restore(pSurface);
        }
        if (nRestoreGroup && !IDirectDrawSurface_IsLost(pSurface)) {
            if (nRestoreGroup == RESTORE_GROUP_MENU) {
                RestoreBackBuffer(g_pBackupBuffer, g_pBackBuffer);
                RefreshDialogFocus(0);
                RefreshDialogMessage();
                return;
            }
            LoadDashBackground();
        }
    }
}

// LockSurface @ 0x0041e060 -- __fastcall(ECX = surface, EDX = descriptor); AL is success.
// FUNCTION: ROADRASH 0x0041e060
char __fastcall LockSurface(LPDIRECTDRAWSURFACE pSurface, DDSURFACEDESC *pDesc)
{
    if (pSurface) {
        RestoreLostSurface(pSurface);
        pDesc->dwSize = sizeof(*pDesc);
        if (!IDirectDrawSurface_Lock(pSurface, 0, pDesc, DDLOCK_WAIT, 0)) {
            return 1;
        }
    }
    return 0;
}

// InitializePixelFormatTable @ 0x0041e090 -- __fastcall(ECX = pixel format).
// FUNCTION: ROADRASH 0x0041e090
void __fastcall InitializePixelFormatTable(DDPIXELFORMAT *pFormat)
{
    pFormat->dwSize = sizeof(*pFormat);
    IDirectDrawSurface_GetPixelFormat(g_pMenuFrontSurface, pFormat);
    if (!g_bPixelFormatTableReady) {
        WORD *pOutput = g_awRgb555ToPixel;
        int nRedShift = 11;
        int nGreenShift = 11;
        int nBlueShift = 11;
        WORD wBit;
        WORD wBlue;
        WORD wGreenBits;
        WORD wRedBits;
        WORD wGreen;
        WORD wRed;
        DWORD dwMask;

        wBit = 0x8000;
        dwMask = pFormat->dwRBitMask;
        while (!(dwMask & wBit)) {
            wBit >>= 1;
            --nRedShift;
        }
        wBit = 0x8000;
        dwMask = pFormat->dwGBitMask;
        while (!(dwMask & wBit)) {
            wBit >>= 1;
            --nGreenShift;
        }
        wBit = 0x8000;
        dwMask = pFormat->dwBBitMask;
        while (!(dwMask & wBit)) {
            wBit >>= 1;
            --nBlueShift;
        }
        for (wRed = 0; wRed < 32; ++wRed) {
            wRedBits = (WORD)(wRed << nRedShift);
            for (wGreen = 0; wGreen < 32; ++wGreen) {
                wBlue = 0;
                wGreenBits = (WORD)(wGreen << nGreenShift);
                while (wBlue < 32) {
                    *pOutput++ = (WORD)(((WORD)(wBlue << nBlueShift) & pFormat->dwBBitMask) |
                                       (wRedBits & pFormat->dwRBitMask) |
                                       (wGreenBits & pFormat->dwGBitMask));
                    ++wBlue;
                }
            }
        }
        g_bPixelFormatTableReady = 1;
    }
}

#include "SCRATCH.H"

#if !defined(_WIN64)
extern ScreenScratchState g_ScreenImageCache;

DWORD *__fastcall ReservePoolScratch(unsigned int nBytes);

enum { SCRATCH_FRAME_BYTES = SCREEN_FRAME_BYTES, SCRATCH_BYTES = SCREEN_CACHE_SLOTS * SCREEN_FRAME_BYTES };

// InitializeScreenScratchBuffers @ 0x0041e1c0 -- __cdecl; initialize nine scratch-frame records.
// FUNCTION: ROADRASH 0x0041e1c0
void InitializeScreenScratchBuffers(void)
{
    BYTE *pSlot;
    DWORD nOffset;
    BYTE *pScratch = (BYTE *)g_ScreenImageCache.pAllocation;
    if (!pScratch) pScratch = (BYTE *)ReservePoolScratch(SCRATCH_BYTES);
    g_ScreenImageCache.pAllocation = pScratch;
    if (pScratch) {
        nOffset = 0;
        pSlot = (BYTE *)&g_ScreenImageCache.records[0].pFrame;
        do {
            *(void **)pSlot = pScratch + nOffset;
            nOffset += SCRATCH_FRAME_BYTES;
            pSlot += sizeof(ScreenScratchRecord);
            g_ScreenImageCache.pAllocation = pScratch;
        } while (pSlot < (BYTE *)&g_ScreenImageCache.pAllocation);
    }
}

// Cached screen frames and rank-based replacement.

// ShutdownSubsystems @ 0x0041e210 -- no arguments, declared __cdecl.
// Called by LoadRace, CleanupGameSubsystems and ReleaseDisplaySurfaces.
// Restore scratch only if its allocation is published;
// clear the 792-byte lookup region on every invocation, including empty scratch.
// FUNCTION: ROADRASH 0x0041e210
void ShutdownSubsystems(void)
{
    if (g_ScreenImageCache.pAllocation) {
        RestorePoolScratchMark();
        g_ScreenImageCache.pAllocation = 0;
    }
    memset(g_ScreenImageCache.records, 0, sizeof(g_ScreenImageCache.records));
}

char *__fastcall BuildAssetPath(const char *, const char *, const char *);
void __fastcall LoadImageFile(const char *pszPath, const char *pszName, void *pPixels);

// LoadScreenImage @ 0x0041e240 -- __fastcall(ECX = name); nine-frame cache with rank-zero replacement.
// Postcard/Street detail images begin with a copy of their cached base frame.
// FUNCTION: ROADRASH 0x0041e240
WORD *__fastcall LoadScreenImage(const char *pszName)
{
    int nHit;
    int nFree;
    int nIndex;
    int nBase;
    ScreenScratchRecord *pRecord;
    char *pszPath;

    if (g_ScreenImageCache.pAllocation) {
        nHit = -1;
        nFree = nHit;
        for (nIndex = 0; nIndex < SCREEN_CACHE_SLOTS; nIndex++) {
            if (nHit != -1) break;
            if (!strcmp(g_ScreenImageCache.records[nIndex].szName, pszName)) nHit = nIndex;
            else if (!g_ScreenImageCache.records[nIndex].nRank) nFree = nIndex;
        }
        if (nHit == -1) {
            pszPath = rr95_restroom_asset(BuildAssetPath, "Images/", pszName, ".JPG");
            if (!pszPath) {
                pszPath = rr95_restroom_asset(BuildAssetPath, "Images/", pszName, ".RRI");
                if (!pszPath) return 0;
            }
            if (!strcmp(pszName, "Postcard")) g_ScreenImageCache.nPostcardSlot = nFree;
            else if (!strcmp(pszName, "Street")) g_ScreenImageCache.nStreetSlot = nFree;
            else {
                if (!strncmp(pszName, "Postcard/", 9)) nBase = g_ScreenImageCache.nPostcardSlot;
                else if (!strncmp(pszName, "Street/", 7)) nBase = g_ScreenImageCache.nStreetSlot;
                else goto load;
                memcpy(g_ScreenImageCache.records[nFree].pFrame,
                       g_ScreenImageCache.records[nBase].pFrame, SCREEN_FRAME_BYTES);
            }
load:
            nHit = nFree;
            LoadImageFile(pszPath, pszName, g_ScreenImageCache.records[nFree].pFrame);
        }
        pRecord = g_ScreenImageCache.records;
        do {
            if (pRecord->nRank > g_ScreenImageCache.records[nHit].nRank) --pRecord->nRank;
            ++pRecord;
        } while (pRecord < g_ScreenImageCache.records + 9);
        g_ScreenImageCache.records[nHit].nRank = 8;
        strcpy(g_ScreenImageCache.records[nHit].szName, pszName);
        return (WORD *)g_ScreenImageCache.records[nHit].pFrame;
    }
    return 0;
}

#include "jpeg/jpeglib.h"

STATIC_ASSERT(sizeof(struct jpeg_decompress_struct) == 0x1a8, JpegContextSize);
STATIC_ASSERT(sizeof(struct jpeg_error_mgr) == 0x84, JpegErrorSize);
STATIC_ASSERT(sizeof(jpeg_component_info) == 0x54, JpegComponentSize);
STATIC_ASSERT(offsetof(struct jpeg_decompress_struct, dct_method) == 0x44, JpegDctOffset);
STATIC_ASSERT(offsetof(struct jpeg_decompress_struct, dither_mode) == 0x4c, JpegDitherOffset);
STATIC_ASSERT(offsetof(struct jpeg_decompress_struct, output_scanline) == 0x78, JpegScanlineOffset);

enum { IMAGE_FRAME_WIDTH = 640, IMAGE_FRAME_HEIGHT = 480, IMAGE_FRAME_STRIDE = 0x500 };

// LoadImageFile @ 0x0041e430 -- __fastcall(ECX = path, EDX = unused name), pixels on stack, RET 4.
// The game uses IJG 6 with its own RGB555 converter and five-bit range table.
// Non-full-screen images overlay the cache at row 230 and width-dependent x offsets.
// FUNCTION: ROADRASH 0x0041e430
void __fastcall LoadImageFile(const char *pszPath, const char *pszName, void *pPixels)
{
    struct jpeg_decompress_struct context;
    struct jpeg_error_mgr error;
    FILE *pFile;
    JSAMPROW pRow;
    int nRows;
    int nWidth;

    if (pszPath && (pFile = fopen(pszPath, "rb")) != NULL) {
        pRow = (JSAMPROW)pPixels;
        context.err = jpeg_std_error(&error);
        jpeg_create_decompress(&context);
        jpeg_stdio_src(&context, pFile);
        jpeg_read_header(&context, TRUE);
        context.dct_method = JDCT_IFAST;
        context.dither_mode = JDITHER_FS;
        jpeg_start_decompress(&context);
        nRows = context.image_height;
        nWidth = context.image_width;
        if (nRows != IMAGE_FRAME_HEIGHT) pRow += 0x47e00;
        if (nWidth != IMAGE_FRAME_WIDTH && nWidth != 243)
            pRow += nWidth == 397 ? 0x1e6 : 0x124;
        do {
            jpeg_read_scanlines(&context, &pRow, 1);
            pRow += IMAGE_FRAME_STRIDE;
        } while (--nRows);
        jpeg_finish_decompress(&context);
        jpeg_destroy_decompress(&context);
        fclose(pFile);
    }
}
#endif


void __fastcall RemapPalette(WORD *pDestination, const WORD *pSource, int nCount);
void __fastcall TranslatePaletteEntry(WORD *pDestination, const WORD *pSource, int nCount);

// RestoreBackBuffer @ 0x0041e540 -- __fastcall(ECX = image name, EDX = surface to present).
// Only with a loaded image and a non-null pSurface: converts the 640x480 image into g_pBackBuffer and a half-bright
// copy into g_pOverlaySurface, BltFasts pSurface to the primary surface and records the name in g_pBackupBuffer.
// FUNCTION: ROADRASH 0x0041e540
void __fastcall RestoreBackBuffer(const char *pszName, LPDIRECTDRAWSURFACE pSurface)
{
    DDSURFACEDESC desc;
    WORD *pImage;
    const WORD *pSource;
    WORD *pDestination;
    int nRows;

    if (pszName) {
        SetCursor(LoadCursor(0, IDC_WAIT));
        ShowCursor(1);
        pImage = LoadScreenImage(pszName);
        if (pImage && pSurface) {
            if (LockSurface(g_pBackBuffer, &desc)) {
                pSource = pImage;
                pDestination = (WORD *)desc.lpSurface;
                nRows = 480;
                do {
                    RemapPalette(pDestination, pSource, 640);
                    pDestination = (WORD *)((BYTE *)pDestination + desc.lPitch);
                    pSource += 640;
                } while (--nRows);
                IDirectDrawSurface_Unlock(g_pBackBuffer, 0);
            }
            if (LockSurface(g_pOverlaySurface, &desc)) {
                pDestination = (WORD *)desc.lpSurface;
                nRows = 480;
                do {
                    TranslatePaletteEntry(pDestination, pImage, 640);
                    pDestination = (WORD *)((BYTE *)pDestination + desc.lPitch);
                    pImage += 640;
                } while (--nRows);
                IDirectDrawSurface_Unlock(g_pOverlaySurface, 0);
            }
            RestoreLostSurface(g_pPrimarySurface);
            IDirectDrawSurface_BltFast(g_pPrimarySurface, 0, 0,
                                                           pSurface, 0, DDBLTFAST_WAIT);
            InvalidateRect(g_dwMainWindow, 0, 1);
            strcpy(g_pBackupBuffer, pszName);
        }
        ShowCursor(0);
        SetCursor(LoadCursor(0, IDC_ARROW));
    }
}

// RemapPalette @ 0x0041e6b0 -- __fastcall(ECX = destination, EDX = source), positive pixel count.
// FUNCTION: ROADRASH 0x0041e6b0
void __fastcall RemapPalette(WORD *pDestination, const WORD *pSource, int nCount)
{
    do {
        *pDestination++ = g_awRgb555ToPixel[*pSource++];
    } while (--nCount);
}

// TranslatePaletteEntry @ 0x0041e6e0 -- __fastcall(ECX = destination, EDX = source), positive pixel count.
// The byte-offset mask halves each RGB555 channel before the display-format lookup.
// FUNCTION: ROADRASH 0x0041e6e0
void __fastcall TranslatePaletteEntry(WORD *pDestination, const WORD *pSource, int nCount)
{
    do {
        *pDestination++ = *(WORD *)((BYTE *)g_awRgb555ToPixel + (*pSource++ & 0x7bde));
    } while (--nCount);
}

#include "HUDDRAW.H"
#include "RACEFADE.H"

extern BYTE g_bHiRes, g_bInset;

// CaptureGameBuffers @ 0x0041e710 -- __cdecl; converts the indexed surface to bottom-up BMP rows.
// A successful GetEntries deliberately selects the stored race palette; failure
// selects the API's output buffer. RGBQUAD reserved bytes are not written in retail.
// FUNCTION: ROADRASH 0x0041e710
void CaptureGameBuffers(void)
{
    int nWidth, nHeight, nRow, nColor;
    BYTE *pPixels, *pDestination, *pSource;
    DDSURFACEDESC desc;
    RGBQUAD colors[RACE_PALETTE_ENTRIES];
    PALETTEENTRY entries[RACE_PALETTE_ENTRIES];

    if (!g_bInset) {
        nWidth = g_dwScreenWidth;
        nHeight = g_dwScreenHeight;
    } else {
        nWidth = 640;
        nHeight = 480;
    }
    pPixels = (BYTE *)malloc(nWidth * nHeight);
    if (pPixels) {
        if (IDirectDrawPalette_GetEntries(g_pScreenPalette, 0, 0, RACE_PALETTE_ENTRIES, entries)) {
            for (nColor = 0; nColor < RACE_PALETTE_ENTRIES; ++nColor) {
                colors[nColor].rgbRed = entries[nColor].peRed;
                colors[nColor].rgbGreen = entries[nColor].peGreen;
                colors[nColor].rgbBlue = entries[nColor].peBlue;
            }
        } else {
            for (nColor = 0; nColor < RACE_PALETTE_ENTRIES; ++nColor) {
                colors[nColor].rgbRed = RACE_FULL_PALETTE[nColor].peRed;
                colors[nColor].rgbGreen = RACE_FULL_PALETTE[nColor].peGreen;
                colors[nColor].rgbBlue = RACE_FULL_PALETTE[nColor].peBlue;
            }
        }
        if (LockSurface(g_pBackBufferDDSurface, &desc)) {
            pDestination = pPixels + (nHeight - 1) * nWidth;
            pSource = (BYTE *)desc.lpSurface;
            nRow = nHeight;
            while (nRow) {
                memcpy(pDestination, pSource, nWidth);
                pSource += desc.lPitch;
                pDestination -= nWidth;
                --nRow;
            }
            IDirectDrawSurface_Unlock(g_pBackBufferDDSurface, 0);
            CaptureScreenshot(nWidth, nHeight, 8, colors, pPixels);
        }
        free(pPixels);
    }
}

#include <io.h>

extern char g_szGamePath[256];

// CaptureScreenshot @ 0x0041e880 -- __fastcall(ECX = width, EDX = height); writes a BMP through Win32.
// FUNCTION: ROADRASH 0x0041e880
void __fastcall CaptureScreenshot(int nWidth, int nHeight, int nBits, const void *pPalette, const void *pPixels)
{
    char szPath[MAX_PATH];
    int nIndex = 0;
    HANDLE hFile;
    int nPixelBytes;
    DWORD nPaletteBytes;

    do {
        sprintf(szPath, "%s/Image%03d.BMP", g_szGamePath, nIndex++);
    } while (!access(szPath, 0));
    hFile = CreateFile(szPath, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (hFile != INVALID_HANDLE_VALUE) {
        BITMAPINFOHEADER info;
        BITMAPFILEHEADER file;
        DWORD dwWritten;

        nPaletteBytes = pPalette ? 1024 : 0;
        nPixelBytes = nBits * nHeight * nWidth / 8;
        file.bfOffBits = nPaletteBytes + 54;
        file.bfSize = nPixelBytes + file.bfOffBits;
        file.bfReserved2 = 0;
        file.bfReserved1 = 0;
        file.bfType = 0x4d42;
        if (WriteFile(hFile, &file, sizeof(file), &dwWritten, 0)) {
            info.biSize = sizeof(info);
            info.biWidth = nWidth;
            info.biHeight = nHeight;
            info.biPlanes = 1;
            info.biBitCount = (WORD)nBits;
            info.biCompression = 0;
            info.biSizeImage = 0;
            info.biXPelsPerMeter = 0;
            info.biYPelsPerMeter = 0;
            info.biClrUsed = 1U << nBits;
            info.biClrImportant = 0;
            if (WriteFile(hFile, &info, sizeof(info), &dwWritten, 0) &&
                (!nPaletteBytes || WriteFile(hFile, pPalette, nPaletteBytes, &dwWritten, 0))) {
                WriteFile(hFile, pPixels, nPixelBytes, &dwWritten, 0);
            }
        }
        CloseHandle(hFile);
    }
}

// CaptureScreen @ 0x0041ea20 -- no arguments; the zero-argument stdcall ABI matches cdecl.
// Retail reads a contiguous 640x480 16-bit image, ignoring descriptor pitch, and writes bottom-up BGR.
// FUNCTION: ROADRASH 0x0041ea20
void __stdcall CaptureScreen(void)
{
    int nRedShift = 0;
    BYTE *pPixels = (BYTE *)malloc(640 * 480 * 3);
    int nGreenShift, nBlueShift;
    DDPIXELFORMAT format;
    DDSURFACEDESC desc = {.dwSize = sizeof desc};
    WORD wBit;
    WORD *pSource;
    BYTE *pDestination;
    int nRows, nColumns;

    if (pPixels) {
        nGreenShift = 0;
        nBlueShift = 0;
        format.dwSize = sizeof(format);
        IDirectDrawSurface_GetPixelFormat(g_pMenuFrontSurface, &format);
        for (wBit = 1; !(format.dwRBitMask & wBit); wBit += wBit) ++nRedShift;
        for (wBit = 1; !(format.dwGBitMask & wBit); wBit += wBit) ++nGreenShift;
        for (wBit = 1; !(format.dwBBitMask & wBit); wBit += wBit) ++nBlueShift;
        RestoreLostSurface(g_pMenuFrontSurface);
        if (IDirectDrawSurface_Lock(g_pMenuFrontSurface, NULL, &desc, DDLOCK_WAIT | DDLOCK_READONLY, NULL) == DD_OK) {
            pSource = (WORD *)desc.lpSurface;
            pDestination = pPixels + 640 * 479 * 3;
            nRows = 480;
            do {
                nColumns = 640;
                do {
                    *pDestination++ = (BYTE)((((*pSource & format.dwBBitMask) >> nBlueShift) * 255) /
                                              (format.dwBBitMask >> nBlueShift));
                    *pDestination++ = (BYTE)((((*pSource & format.dwGBitMask) >> nGreenShift) * 255) /
                                              (format.dwGBitMask >> nGreenShift));
                    *pDestination++ = (BYTE)((((*pSource++ & format.dwRBitMask) >> nRedShift) * 255) /
                                              (format.dwRBitMask >> nRedShift));
                } while (--nColumns);
                pDestination -= 640 * 6;
            } while (--nRows);
            IDirectDrawSurface_Unlock(g_pMenuFrontSurface, 0);
            CaptureScreenshot(640, 480, 24, 0, pPixels);
        }
        free(pPixels);
    }
}
