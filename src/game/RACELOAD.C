#include "../compat/ps1_controls_bridge.h"
#include "../compat/draw_distance_bridge.h"
// PeekMessageA declared ahead of winuser.h and g_bHasJoinedNetwork ahead of g_bIsNetworkHost give
// StepRaceFrame retail's ESI message pump and network-flag OR order; see the note in GAMEFREE.C.
#if defined(_M_IX86) && !defined(_X86_)
#define _X86_
#endif
#include <excpt.h>
#include <stdarg.h>
#include <windef.h>
#include <winbase.h>
#include <malloc.h>
#include <math.h>

struct tagMSG;
__declspec(dllimport) BOOL WINAPI PeekMessageA(struct tagMSG *, HWND, UINT, UINT, UINT);

extern BYTE g_bHasJoinedNetwork, g_bIsNetworkHost; // 0x004c5b00, 0x004c5af9, common/NETQUEUEINCOMMON3.C

#include "RACEWIRE.H"
#include "RACEFADE.H"
#include "RACEINPUT.H"

extern BYTE g_bRaceOver;                          // 0x004753b4, RACETERM.C
#include "RACERCONTROL.H"
extern BYTE g_bRaceMessageIsPinned;               // 0x004c5ba1, common/NETQUEUEINCOMMON3.C
extern BYTE g_bSuppressFramesCatchUp;             // 0x004c5cd1, common/NETQUEUEINCOMMON3.C
char HaveAllClientsFinished(void);                // 0x0042fbd0
int CountActiveRacers(void);                      // 0x00431870
void ServiceRaceAudio(void);                      // 0x00434980
void __fastcall SendRacerInput(struct Racer *pRacer); // 0x004403a0
void __fastcall ProcessGameFrame(int nTicks);     // 0x0044b2e0

#include "TAPICALL.H"
#include "MENUINPUT.H"
#include <windows.h>
#include <string.h>
extern int g_nViewHeight;              // 0x00466678, VIEWWIDTH.C
extern BYTE g_bHiRes;                     // 0x00475380, GAMEFREE.C
extern BYTE g_bInset;                 // GAMEFREE.C
extern CRITICAL_SECTION g_RaceStateCritSec;  // 0x004b88a0, GAMEFREE.C
// Keep these declarations here: their first-declaration order preserves UpdateNetworkCounters' opening loads.
extern HGDIOBJ g_pFontBadlocMedium;
extern HGDIOBJ g_pFontGapArrow;
extern HGDIOBJ g_pFontNewCourier;
extern HGDIOBJ g_pFontChat;
extern HGDIOBJ g_pFontBadlocSmall;

#include "TILENODE.H"

void InitializeRacerSpecs(void);     // 0x004078f0, __cdecl
void InitializeRenderResources(void);   // 0x0044fbc0, __cdecl
void InitializeMafArchive(void);     // 0x0044a360, __cdecl
void ShutdownMafArchive(void);       // 0x0044a470, no arguments
void ShutdownRenderResources(void);      // 0x0044fc70, no arguments

// Socket teardown at 0x00442770, then the packet-pool free at 0x00401b90.
void ShutdownNetworkSockets(void);
void FreeNetworkPacketPool(void);

extern int g_nViewWidth;
extern struct Rider *g_pNearestRider;
extern signed char g_abNetPaceCorrections[RACER_SLOT_COUNT];

void SavePoolRaceMark(void);                               // 0x00414a00
void ShutdownSubsystems(void);                             // 0x0041e210
extern DWORD g_dwNetworkPaceDeadline;
void ResetNetworkGlobals(void);                            // 0x00440440
void InitializeGlobalAssets(void);                         // 0x00441770
// The course is its course tree's root. These callees take its typed residency and root records.
struct TileNode *LoadCourseData(void);                     // 0x00441940
void ResetRenderBuckets(void);                              // 0x00444e30
void __fastcall InitializeMafStreams(struct ResidencyChunk *);              // 0x0044a4d0
void __fastcall PrepareRace(struct TileNode *);            // 0x0044b250
void ResetEntityIds(void);                                 // 0x0044f460
void __fastcall ConfigureScaledViewport(int, int);         // 0x0044fcb0

#include "HUDDRAW.H"

enum {
    SHUTDOWN_FLIP_POLL_MS = 25
};

extern LPDIRECTDRAWSURFACE g_pPrimaryDDSurface; // 0x00475408, GAMEFREE.C
extern HANDLE g_hMafLoaderThread;    // 0x004b7f24, MAF.C

void __fastcall CalculateRaceStandings(int nFrame); // 0x00437990
void RaceShutdownStub(void);         // 0x00444fa0
void ReleaseRaceSimulation(void);    // 0x0044b210
void ShutdownMafStreams(void);       // 0x0044a5d0
void FreeCourseData(void);           // 0x00441a20
void ShutdownGlobalAssets(void);     // 0x004418f0
void RestorePoolRaceMark(void);      // 0x00414a10

extern int g_nCountdownStart;
extern int g_nCountdownRemaining;
extern int g_nRaceEndDelay;
extern PALETTEENTRY g_aBlackPalette[RACE_PALETTE_ENTRIES];
extern LARGE_INTEGER g_liRaceClockOrigin;
extern BYTE g_bSkipRaceFades;
extern int g_nRaceTickCount;

extern DWORD g_dwLatencyProbeFrame;
extern RaceStatePacket g_abNetPaceRecords[NETWORK_CLIENT_COUNT];

// SetupRaceEnvironment @ 0x00442960 -- __cdecl, no arguments.
// InitializeGameSubsystems is the sole caller. The retail body is two CALLs
// followed by a tail JMP to InitializeMafArchive, with no stack frame.
// InitializeRenderResources sets up viewport, render templates and the pool;
// the MAF archive has a separate initialization call.
// FUNCTION: ROADRASH 0x00442960
void SetupRaceEnvironment(void)
{
    InitializeRacerSpecs();
    InitializeRenderResources();
    InitializeMafArchive();
}

// ShutdownRaceState @ 0x00442970 -- no arguments; declared __cdecl.
// CleanupGameSubsystems is the sole caller. Four CALLs precede a tail JMP to
// FreeNetworkPacketPool.
// FUNCTION: ROADRASH 0x00442970
void ShutdownRaceState(void)
{
    ShutdownMafArchive();
    ShutdownRenderResources();
    ShutdownTelephonyLine();
    ShutdownNetworkSockets();
    FreeNetworkPacketPool();
}

// LoadRace @ 0x00442990 -- no arguments, declared __cdecl.
// Per-race setup: the race state lock, GLOBAL.RSC and the course, its MAF streams,
// the 320x240 viewport, the race state, then three race fonts and, in network races,
// the two chat fonts.
// FUNCTION: ROADRASH 0x00442990
void LoadRace(void)
{
    struct TileNode *pCourse;

    if (g_bIsNetworkHost | g_bHasJoinedNetwork) {
        EnterCriticalSection(&g_RaceStateCritSec);
    }
    ShutdownSubsystems();
    SavePoolRaceMark();
    g_dwNetworkPaceDeadline = 1;
    memset(g_abNetPaceCorrections, 0, sizeof(g_abNetPaceCorrections));
    InitializeGlobalAssets();
    pCourse = LoadCourseData();
    if (pCourse && pCourse->pSegment && pCourse->pSegment->pResidency) {
        InitializeMafStreams(pCourse->pSegment->pResidency);
    }
    ConfigureScaledViewport(g_nViewWidth, g_nViewHeight);
    g_pNearestRider = 0;
    g_dwFrameCounter = 0;
    if (g_bIsNetworkHost | g_bHasJoinedNetwork) {
        ResetNetworkGlobals();
    }
    ResetRenderBuckets();
    PrepareRace(pCourse);
    ResetEntityIds();
    if (g_bHiRes) {
        g_pFontBadlocSmall = CreateFont(0x20, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, 0, 0, 4, "Badloc");
        g_pFontBadlocMedium = CreateFont(0x80, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, 0, 0, 4, "Badloc");
        g_pFontGapArrow = CreateFont(0x12, 0, 0, 0, FW_NORMAL, 0, 0, 0, SYMBOL_CHARSET, OUT_TT_PRECIS, 0, 0, 4, "Wingdings");
    } else {
        g_pFontBadlocSmall = CreateFont(0x12, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, 0, 0, 4, "Badloc");
        g_pFontBadlocMedium = CreateFont(0x48, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, 0, 0, 4, "Badloc");
        g_pFontGapArrow = CreateFont(0x0c, 0, 0, 0, FW_NORMAL, 0, 0, 0, SYMBOL_CHARSET, OUT_TT_PRECIS, 0, 0, 4, "Wingdings");
    }
    if (g_bIsNetworkHost | g_bHasJoinedNetwork) {
        if (g_bInset | g_bHiRes) {
            g_pFontChat = CreateFont(0x0f, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, 0, 0, 4, "Arial");
            // STRING: ROADRASH 0x0046e138
            g_pFontNewCourier = CreateFont(0x0f, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, 0, 0, 5, "New Courier");
        } else {
            // STRING: ROADRASH 0x0046e12c
            g_pFontChat = CreateFont(0x0a, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, 0, 0, 4, "Small Fonts");
            g_pFontNewCourier = CreateFont(0x0d, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, 0, 0, 5, "New Courier");
        }
    }
}

// ShutdownRace @ 0x00442c00 -- no arguments, declared __cdecl.
// HandleRaceTransition calls this once the game loop returns. Standings are
// settled unless joined as a client; three black fill and flip passes each poll the flip
// status every 25 ms; the MAF loader thread is joined before course and global
// assets go; the two network fonts are deleted only when linked, the other
// three always, and the pool arena rewinds last.
// FUNCTION: ROADRASH 0x00442c00
void ShutdownRace(void)
{
    DDBLTFX fx;

    g_nRaceEndDelay = 0;
    fx.dwFillColor = 0;
    fx.dwSize = sizeof(fx);
    if (!g_bHasJoinedNetwork) {
        CalculateRaceStandings(g_dwFrameCounter);
    }
    RaceShutdownStub();
    ReleaseRaceSimulation();
    ShutdownMafStreams();

    IDirectDrawSurface_Blt(g_pBackBufferDDSurface, 0, 0, 0, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
    IDirectDrawSurface_Flip(g_pPrimaryDDSurface, 0, DDFLIP_WAIT);
    while (IDirectDrawSurface_GetFlipStatus(g_pPrimaryDDSurface, DDGFS_ISFLIPDONE) ==
           DDERR_WASSTILLDRAWING) {
        Sleep(SHUTDOWN_FLIP_POLL_MS);
    }
    IDirectDrawSurface_Blt(g_pBackBufferDDSurface, 0, 0, 0, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
    IDirectDrawSurface_Flip(g_pPrimaryDDSurface, 0, DDFLIP_WAIT);
    while (IDirectDrawSurface_GetFlipStatus(g_pPrimaryDDSurface, DDGFS_ISFLIPDONE) ==
           DDERR_WASSTILLDRAWING) {
        Sleep(SHUTDOWN_FLIP_POLL_MS);
    }
    IDirectDrawSurface_Blt(g_pBackBufferDDSurface, 0, 0, 0, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
    IDirectDrawSurface_Flip(g_pPrimaryDDSurface, 0, DDFLIP_WAIT);
    while (IDirectDrawSurface_GetFlipStatus(g_pPrimaryDDSurface, DDGFS_ISFLIPDONE) ==
           DDERR_WASSTILLDRAWING) {
        Sleep(SHUTDOWN_FLIP_POLL_MS);
    }

#if !defined(_WIN64)
    WaitForSingleObject(g_hMafLoaderThread, INFINITE);
    CloseHandle(g_hMafLoaderThread);
#endif
    rr95_draw_distance_end(); FreeCourseData();
    ShutdownGlobalAssets();
    if (g_bIsNetworkHost | g_bHasJoinedNetwork) {
        DeleteObject(g_pFontNewCourier);
        DeleteObject(g_pFontChat);
    }
    DeleteObject(g_pFontGapArrow);
    DeleteObject(g_pFontBadlocMedium);
    DeleteObject(g_pFontBadlocSmall);
    RestorePoolRaceMark();
}

// InitializeGameTimer @ 0x00442dd0 -- __cdecl; 180 local or 360 network ticks.
// FUNCTION: ROADRASH 0x00442dd0
void InitializeGameTimer(void)
{
    g_bRaceOver = 0;
    g_nRaceEndDelay = 0;
    g_nCountdownStart = (g_bIsNetworkHost | g_bHasJoinedNetwork) ? 360 : 180;
    g_dwInputMask = 0; rr95_ps1_controls_reset();
    g_nCountdownRemaining = g_nCountdownStart;
    DetectJoystick();
}

// StepRaceFrame @ 0x00442e10 -- __fastcall(ECX = simulation ticks); EAX is the race-over flag.
// Pumps messages and input every frame; the countdown holds the simulation until it
// ends, then restores the full palette. A hosted race down to one racer in its first
// 300 frames ends at once.
// FUNCTION: ROADRASH 0x00442e10
int __fastcall StepRaceFrame(int nTicks)
{
    MSG message;

    g_bSuppressFramesCatchUp = 0;
    if (g_nRaceEndDelay > 0 && HaveAllClientsFinished()) {
        g_bRaceMessageIsPinned = 0;
        g_nRaceEndDelay -= nTicks;
        if (g_nRaceEndDelay <= 0) g_bRaceOver = 1;
    }
    while (PeekMessage(&message, 0, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT) g_bRaceOver = 1;
        else {
            TranslateMessage(&message);
            DispatchMessage(&message);
        }
    }
    g_dwInputMask = PollInput();
    if (g_bIsNetworkHost | g_bHasJoinedNetwork) SendRacerInput(g_pPlayerRacer);
    ServiceRaceAudio();
    if (!g_bRaceOver) {
        if (g_bIsNetworkHost && CountActiveRacers() == 1 && g_dwFrameCounter < 300) {
            g_bRaceOver = 1;
        } else if (g_nCountdownRemaining > 0) {
            g_nCountdownRemaining -= nTicks;
            if (g_nCountdownRemaining <= 0) {
                IDirectDrawPalette_SetEntries(g_pScreenPalette, 0, 0, RACE_PALETTE_ENTRIES, RACE_FULL_PALETTE);
                g_nCountdownRemaining = 0;
            }
        } else {
            ProcessGameFrame(nTicks);
        }
    }
    return g_bRaceOver;
}

// UpdateNetworkCounters @ 0x00442f60 -- __cdecl; periodic network pacing values.
// A joined client publishes the local frame number. The host instead normalizes eligible
// riders' progress around their average, capped to signed-byte correction limits.
// The deadline advances by 57 once per call, not until it catches the current tick.
// FUNCTION: ROADRASH 0x00442f60
void UpdateNetworkCounters(void)
{
    int nTotal;
    int nHigh;
    int nLow;
    int nValue;
    int nIndex;
    int nRange;
    int nCount;
    struct Racer *pBike;
    int anScale[2];
    int nRacer;

    if (g_dwNetworkPaceDeadline < g_dwFrameCounter) {
        g_dwNetworkPaceDeadline += 57;
        if (g_bHasJoinedNetwork) {
            g_abNetPaceRecords[0].bTag = 0;
            g_dwLatencyProbeFrame = g_dwFrameCounter;
            *(DWORD *)(g_abNetPaceRecords[0].abPayload + 1) = g_dwFrameCounter;
            SetNetworkDirtyFlag(0, NETWORK_PACE_TAG, 0);
            return;
        }
        nCount = 1;
        nTotal = nLow = nHigh = g_apRacers.apBikes[0]->pRider->nFinishDistance;
        for (nIndex = 1; nIndex < RACERS_BELOW_COP; ++nIndex) {
            if (RACER_IS_REMOTE(g_apRacers.apBikes[nIndex]) || !g_apRacers.apBikes[nIndex]->nRacerKind) {
                nValue = g_apRacers.apBikes[nIndex]->pRider->nFinishDistance;
                nTotal += nValue;
                if (nHigh < nValue) nHigh = nValue;
                if (nValue < nLow) nLow = nValue;
                ++nCount;
            }
        }
        if (nTotal) {
            nRange = nHigh - nLow;
            if (nRange > 0x4200) anScale[0] = anScale[1] = 64;
            else anScale[0] = anScale[1] = (nRange * 64) / 0x4200;
            nTotal /= nCount;
            if (nLow == nTotal || nHigh == nTotal) {
                memset(g_abNetPaceCorrections, 0, sizeof(g_abNetPaceCorrections));
            } else {
                for (nIndex = 0; nIndex < RACERS_BELOW_COP; ++nIndex) {
                    pBike = g_apRacers.apBikes[nIndex];
                    if (RACER_IS_REMOTE(pBike) || !pBike->nRacerKind) {
                        nRacer = pBike->bSlot;
                        nValue = pBike->pRider->nFinishDistance - nTotal;
                        if (nValue < 0) {
                            nValue = (anScale[0] * nValue) / (nTotal - nLow);
                            if (nValue <= -128) nValue = -128;
                        } else {
                            nValue = (anScale[1] * nValue) / (nHigh - nTotal);
                            if (nValue >= 127) nValue = 127;
                        }
                        g_abNetPaceCorrections[nRacer] = (signed char)nValue;
                    }
                }
            }
        }
    }
}
