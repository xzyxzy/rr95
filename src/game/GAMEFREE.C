#include "../compat/skip_intro_bridge.h"
#include "../compat/lan_adapter_bridge.h"
#include "../compat/race_resolution_bridge.h"
#include "../compat/widescreen_bridge.h"
#include "../compat/upstream_declarations.h"
#include "../compat/language_bridge.h"
// The message-pump imports below come ahead of winuser.h, in this order: only it gives retail's
// ESI = Peek, EBP = Get, EDI = Translate, EBX = Dispatch (0x00448313). winuser.h's order swaps Peek and Get.
#if defined(_M_IX86) && !defined(_X86_)
#define _X86_
#endif
#include <excpt.h>
#include <stdarg.h>
#include <windef.h>
#include <winbase.h>
#include <wingdi.h>

struct tagMSG;

#include <winuser.h>
// Game and display teardown, 0x00448080..0x004480f0. Keep both public entry points.
#include <windows.h>
#include "MENUINPUT.H"
#include "RENDERDD.H"

extern LPDIRECTDRAW g_pDirectDraw;
extern CRITICAL_SECTION g_RaceStateCritSec;
extern CRITICAL_SECTION g_RaceSyncLock;
extern CRITICAL_SECTION g_NetSendLock;

extern char *g_pszLocaleBuffer;
void ReleaseLocaleFonts(void);
void __fastcall FreeLocalizedStrings(void *, void *);
void ReleaseDisplaySurfaces(void);
// EAX passthrough preserves WinMain's return ABI; exit never returns at runtime.

// ReleaseGameResources @ 0x00448080 -- __fastcall(ECX = exit status).
// The original leaves exit as a CALL.
// FUNCTION: ROADRASH 0x00448080
int __fastcall ReleaseGameResources(int nCode)
{
    typedef int (__cdecl *ExitFn)(int);
    ReleaseLocaleFonts();
    rr95_language_release_tables(); FreeLocalizedStrings(g_pLocaleStrings, g_pszLocaleBuffer);
    if (g_pDirectDraw) {
        ReleaseDisplaySurfaces();
        IDirectDraw_RestoreDisplayMode(g_pDirectDraw);
    }
    DeleteCriticalSection(&g_RaceSyncLock);
    DeleteCriticalSection(&g_RaceStateCritSec);
    DeleteCriticalSection(&g_NetSendLock);
    if (g_dwMainWindow) {
        DestroyWindow(g_dwMainWindow);
    }
    return ((ExitFn)exit)(nCode);
}

// Definitions follow in this file; preserve these declaration positions
// so ReleaseDisplaySurfaces @ 0x004480f0 retains cl 10's instruction selection.
extern LPDIRECTDRAWSURFACE g_pBackBuffer;
extern LPDIRECTDRAWSURFACE g_pOverlaySurface;
extern LPDIRECTDRAWSURFACE g_pPrimarySurface;
extern LPDIRECTDRAWSURFACE g_pMenuFrontSurface;
extern LPDIRECTDRAWSURFACE g_pPrimaryDDSurface;
extern LPDIRECTDRAWSURFACE g_pMeterSurface;
extern LPDIRECTDRAWSURFACE g_pSceneSurface2;
extern LPDIRECTDRAWSURFACE g_pSceneSurface3;
extern LPDIRECTDRAWSURFACE g_pHudSurface;
extern LPDIRECTDRAWPALETTE g_pScreenPalette;

void ShutdownSubsystems(void);

// ReleaseDisplaySurfaces @ 0x004480f0 -- __cdecl, distinct from scratch shutdown 0x0041e210.
// FUNCTION: ROADRASH 0x004480f0
void ReleaseDisplaySurfaces(void)
{
    ShutdownSubsystems();
    if (g_pOverlaySurface) {
        IDirectDrawSurface_Release(g_pOverlaySurface);
        g_pOverlaySurface = 0;
    }
    if (g_pBackBuffer) {
        IDirectDrawSurface_Release(g_pBackBuffer);
        g_pBackBuffer = 0;
    }
    if (g_pPrimarySurface) {
        IDirectDrawSurface_Release(g_pPrimarySurface);
        g_pPrimarySurface = 0;
    }
    if (g_pMenuFrontSurface) {
        IDirectDrawSurface_Release(g_pMenuFrontSurface);
        g_pMenuFrontSurface = 0;
    }
    if (g_pScreenPalette) {
        IDirectDrawPalette_Release(g_pScreenPalette);
        g_pScreenPalette = 0;
    }
    if (g_pHudSurface) {
        IDirectDrawSurface_Release(g_pHudSurface);
        g_pHudSurface = 0;
    }
    if (g_pMeterSurface) {
        IDirectDrawSurface_Release(g_pMeterSurface);
        g_pMeterSurface = 0;
    }
    if (g_pSceneSurface3) {
        IDirectDrawSurface_Release(g_pSceneSurface3);
        g_pSceneSurface3 = 0;
    }
    if (g_pSceneSurface2) {
        IDirectDrawSurface_Release(g_pSceneSurface2);
        g_pSceneSurface2 = 0;
    }
    if (g_pPrimaryDDSurface) {
        IDirectDrawSurface_Release(g_pPrimaryDDSurface);
        g_pPrimaryDDSurface = 0;
    }
}


#pragma pack(push, 1)
typedef struct DialupDialogControl {
    WORD wX;          // 0x00
    WORD wY;          // 0x02
    WORD wWidth;      // 0x04
    WORD wHeight;     // 0x06
    DWORD dwId;       // 0x08
    DWORD dwStringId; // 0x0c
} DialupDialogControl;
#pragma pack(pop)

// Application-state data in retail order: settings/process/surface/session
// slots, dial-up table, intro latch, text path and startup configuration.
// The complete 0x160-byte image occupies 0x00475370..0x004754cf.
// ReadVideoSettings @ 0x00448b90 reads the music choices as dwords and the
// resolution flags as individual bytes. WinMain @ 0x00448200 initializes the
// locale-table pointer. Keep the image widths, defaults and natural alignment.
// GLOBAL: ROADRASH 0x00475370
int g_nSelectedMusicGroup = 0;
// GLOBAL: ROADRASH 0x00475374
int g_dwCurrentSongIndex = 0;
// GLOBAL: ROADRASH 0x00475378
char **g_pLocaleStrings = 0;
// GLOBAL: ROADRASH 0x0047537c
BYTE g_bDataNotOnCdRom = 1;
// GLOBAL: ROADRASH 0x00475380
BYTE g_bHiRes = 1;
// GLOBAL: ROADRASH 0x00475384
BYTE g_bHiResBikers = 1;
// GLOBAL: ROADRASH 0x00475388
BYTE g_bHiResCars = 1;
// GLOBAL: ROADRASH 0x0047538c
int g_dwVideoMode = 2;

// The seven video fields retain their original byte/dword widths and defaults.
// InitResolution @ 0x00448870 and ReadVideoSettings @ 0x00448b90 are their
// principal writers; no setup or registry logic changes with this ownership.
// GLOBAL: ROADRASH 0x00475390
BYTE g_bInset = 0;
// GLOBAL: ROADRASH 0x00475394
int g_dwInsetX = 0;
// GLOBAL: ROADRASH 0x00475398
int g_dwInsetY = 0;
// GLOBAL: ROADRASH 0x0047539c
int g_dwScreenWidth = 640;
// GLOBAL: ROADRASH 0x004753a0
int g_dwScreenHeight = 480;
// GLOBAL: ROADRASH 0x004753a4
BYTE g_bAlternateArtwork = 0;
// GLOBAL: ROADRASH 0x004753a8
BYTE g_bOpponentList = 1;

// Existing game-state words follow the video fields, as in the retail image.
// GLOBAL: ROADRASH 0x004753ac
BYTE g_bUnsavedChanges = 0;
// GLOBAL: ROADRASH 0x004753b0
DWORD g_dwGameMode = 0;
// GLOBAL: ROADRASH 0x004753b4
BYTE g_bRaceOver = 0;
// GLOBAL: ROADRASH 0x004753b8
BYTE g_bGamePaused = 0;
// GLOBAL: ROADRASH 0x004753bc
int g_nCountdownStart = 0;
// GLOBAL: ROADRASH 0x004753c0
int g_nCountdownRemaining = 0;
// Race/results timer, signed in retail.
// GLOBAL: ROADRASH 0x004753c4
int g_nRaceEndDelay = 0;
// g_nLoadingCourse aliases the loading control's nNextScreen in SCREENSTATE.H.
// GLOBAL: ROADRASH 0x004753c8
BYTE g_bDemoMode = 1;
// LoadRootMafFamily @ 0x0044a380 and other pooled loaders pass this byte as
// their allocation flags. It occupies the real slot before the aligned table.
// GLOBAL: ROADRASH 0x004753cc
BYTE g_bPreferVxdAllocation = 1;

// LoadFamiliesArchive @ 0x0044a3d0 reads each mode switch as one byte. WinMain @
// 0x00448200 stores the instance/window handles separately; PushDialogCursor @ 0x0041f490
// and PopDialogCursor @ 0x0041f4c0 access only the depth byte, not a DWORD.
// GLOBAL: ROADRASH 0x004753d0
BYTE g_bMapFamiliesArchive = 1;
// GLOBAL: ROADRASH 0x004753d4
BYTE g_bReadWholeFamiliesArchive = 0;
// GLOBAL: ROADRASH 0x004753d8
HINSTANCE g_hInstance = 0;
// GLOBAL: ROADRASH 0x004753dc
HWND g_dwMainWindow = 0;
// GLOBAL: ROADRASH 0x004753e0
BYTE g_nDialogCursorDepth = 0;

// WinMain @ 0x00448200 initializes the frequency through QueryPerformanceFrequency
// and saves GetCurrentThreadId's DWORD. StartMusicThread @ 0x00402c40 passes the
// separate music-thread slot to CreateThread. Preserve the natural eight-byte
// alignment of LARGE_INTEGER; RunGameLoop @ 0x004163d0 reads both halves.
// GLOBAL: ROADRASH 0x004753e8
LARGE_INTEGER g_liPerfFrequency = {0};
// GLOBAL: ROADRASH 0x004753f0
DWORD g_dwMainThreadId = 0;
// GLOBAL: ROADRASH 0x004753f4
DWORD g_dwMusicThreadId = 0;

// ReleaseDisplaySurfaces @ 0x004480f0 handles independent interface slots, not
// one shared pointer. The attached-surface output at 0x00448a5c and its copy at
// 0x00448a7e also retain separate storage. All pointers start null in the image.
// GLOBAL: ROADRASH 0x004753f8
LPDIRECTDRAWSURFACE g_pBackBuffer = 0;
// GLOBAL: ROADRASH 0x004753fc
LPDIRECTDRAWSURFACE g_pOverlaySurface = 0;
// GLOBAL: ROADRASH 0x00475400
LPDIRECTDRAWSURFACE g_pPrimarySurface = 0;
// GLOBAL: ROADRASH 0x00475404
LPDIRECTDRAWSURFACE g_pMenuFrontSurface = 0;
// GLOBAL: ROADRASH 0x00475408
LPDIRECTDRAWSURFACE g_pPrimaryDDSurface = 0;
// GLOBAL: ROADRASH 0x0047540c
LPDIRECTDRAWSURFACE g_pAttachedBackBuffer = 0;
// GLOBAL: ROADRASH 0x00475410
LPDIRECTDRAWSURFACE g_pBackBufferDDSurface = 0;
// GLOBAL: ROADRASH 0x00475414
LPDIRECTDRAWSURFACE g_pMeterSurface = 0;
// GLOBAL: ROADRASH 0x00475418
LPDIRECTDRAWSURFACE g_pSceneSurface2 = 0;
// GLOBAL: ROADRASH 0x0047541c
LPDIRECTDRAWSURFACE g_pSceneSurface3 = 0;
// GLOBAL: ROADRASH 0x00475420
LPDIRECTDRAWSURFACE g_pHudSurface = 0;
// GLOBAL: ROADRASH 0x00475424
LPDIRECTDRAWPALETTE g_pScreenPalette = 0;

// Session and dial-up tests at 0x00431740 and 0x00448f14 read one byte. Preserve
// the original widths and defaults, including the separate DWORD initialized to 5.
// GLOBAL: ROADRASH 0x00475428
BYTE g_dwSessionCounter = 0;
// GLOBAL: ROADRASH 0x0047542c
BYTE g_bCheckDialup = 1;
// GLOBAL: ROADRASH 0x00475430
DWORD g_dwDefaultNetworkTimeout = 5;
// Read and cleared as a byte at 0x004486d7/0x004486f4.
// GLOBAL: ROADRASH 0x00475434
BYTE g_bShowSplashOnce = 1;

// The dialog-init loop at 0x0044930a walks five 0x10-byte records, including the
// final zero-id record for the dialog itself. Native alignment places the whole
// unchanged table directly after the surface/session words.
// GLOBAL: ROADRASH 0x00475438
DialupDialogControl g_aDialupDialogLayout[5] = {
    {8, 8, 304, 60, 4007, 436},
    {32, 68, 120, 30, IDOK, 437},
    {168, 68, 120, 30, IDCANCEL, 438},
    {8, 104, 312, 24, 5001, 439},
    {160, 120, 320, 160, 0, 440}
};

// PlayScreenTransitionVideo @ 0x00449150 reads the intro latch at 0x004491ff
// and clears it at 0x00449292. The following arrays retain native alignment.
// GLOBAL: ROADRASH 0x00475488
BYTE g_bIntroPending = 1;

// FindGameCdRoot @ 0x004497c0 mutates this same 25-byte path.
// GLOBAL: ROADRASH 0x00475490
char g_szTextDllPath[] = "x:/RoadRash/Text/enu.dll";
// WinMain @ 0x00448200 copies the same eight DWORDs at 0x00448231.
// The dot word, g_wDotPath, follows this image at 0x004754d0.
// GLOBAL: ROADRASH 0x004754b0
BYTE g_abGameConfig[32] = {0, 0, 0, 0, 1, 1, 0, 1};

// Program entry and command-line handling for ROADRASH.EXE.
//
// Byte-match decompilation. Every function here is annotated with its address
// in the retail binary so reccmp can compare our codegen against the original.
//
// Observations from disassembling WinMain @ 0x00448200 that constrain the
// source shape, recorded here because they are not recoverable from the
// pseudocode alone:
//
//   * No frame pointer. The prologue is a bare `sub esp,0x20` followed by
//     `push ebx/esi/edi/ebp`, so the build uses frame-pointer omission. The
//     0x20 frame is exactly `int nScreen; MSG msg;` -- 4 + 28 bytes, with
//     nScreen at the lower address.
//   * The four message-loop import thunks (PeekMessageA, GetMessageA,
//     TranslateMessage, DispatchMessageA) are hoisted into ESI/EBP/EDI/EBX
//     once at 0x00448313..0x00448325, *outside* the loop, and the loop body
//     starts at 0x0044832b. That is loop-invariant code motion: an -O2-class
//     optimizer, not -Od.
//   * The 0x100..0x106 message filter compiles to a byte index table at
//     0x0044847c feeding a jump table at 0x00448470, so it was a `switch` in
//     the original source, not a chain of `if`s.
//   * There are two separate `xor eax,eax` epilogues (0x00448458 and
//     0x00448464) which were never folded together. That means two distinct
//     `return 0;` statements in the source, so the early-out chain is written
//     below as two `if` groups rather than one.
//   * `ret 0x10` confirms WINAPI/__stdcall with the usual four arguments.
//   * Callees reached via `mov ecx,<x>; call` are __fastcall; the register
//     each argument arrives in is noted at the declaration.

#include <commctrl.h>


// ---------------------------------------------------------------------------
// Globals touched by WinMain, with their retail addresses.
// ---------------------------------------------------------------------------

extern char  g_szSaveFilePath[MAX_PATH]; // 0x004b8900

// ---------------------------------------------------------------------------
// Callees, with the calling convention the call sites prove.
// ---------------------------------------------------------------------------

void  InitializePoolArena(void);                          // 0x00414a80
char *FindGameCdRoot(void);                           // 0x004497c0

// __fastcall(ECX = the path returned by FindGameCdRoot).
char __fastcall ParseCommandLine(char *pszPath);           // 0x00448490

char  ReadVideoSettings(void);                            // 0x00448b90
HINSTANCE LoadLocaleLibrary(void);                        // 0x0042f340

// __fastcall(ECX = module, EDX = resource base ID), pointer output on the stack.
char **__fastcall LoadLocalizedStrings(HINSTANCE hMod, UINT nBaseId, char **ppBuffer);   // 0x0042f5d0

void  LoadUserSaveData(void);                             // 0x0042f110
char  InitializeGameConfiguration(void);                  // 0x00448f90

// __fastcall(ECX = hInstance, EDX = hPrevInstance), nCmdShow on the stack.
// Note lpCmdLine is deliberately not forwarded.
char __fastcall CreateMainWindow(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                                 int nCmdShow);            // 0x004495f0

void  InitializeGameSubsystems(void);                     // 0x004490d0

// __fastcall(ECX = g_dwDefaultNetworkTimeout).
void __fastcall SetNetworkTimeout(DWORD dwSeconds);       // 0x0043b270

void  StartTimerEvent(void);                              // 0x0043b210
char  InitializeRenderer(void);                           // 0x004485d0

// __fastcall(ECX = the screen id).
char __fastcall PlayScreenTransitionVideo(int nScreen);   // 0x00449150
void __fastcall SwitchScreen(int nScreen);                // 0x00421df0
void __fastcall StartRaceFromCourseSelect(int nScreen);   // 0x004160c0

char  InitResolution(void);                               // 0x00448870
void  RunGameLoop(void);                                  // 0x004163d0
int   HandleRaceTransition(void);                         // 0x00416120
void  StopTimerEvent(void);                               // 0x0043b240
void  CleanupGameSubsystems(void);                        // 0x00449110
void  ReleasePoolArena(void);                             // 0x00414ae0

// __fastcall(ECX = 0 at the only call site).


// The screen id WinMain starts on, and the sentinel wParam that means "quit"
// when the modal GetMessage pump falls through.
enum {
    SCREEN_INITIAL   = 7,
    RACE_WPARAM_QUIT = 6
};

// FUNCTION: ROADRASH 0x00448200
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   LPSTR lpCmdLine, int nCmdShow)
{
    int nScreen;
    MSG msg;

    nScreen = SCREEN_INITIAL;

    srand(time(NULL));

    // 32-byte config snapshot. The original emits this as `rep movsd` of
    // 8 dwords, with ESI/EDI loaded all the way back at 0x00448211 -- hoisted
    // across the two calls above, which is legal because both are callee-saved.
    // memcpy with a constant size is what reproduces that: -O2 implies -Oi, so
    // the intrinsic expands inline instead of calling the CRT. Writing the
    // dword loop by hand does NOT work; cl 10.00 leaves it as a real loop.
    memcpy(g_abLocalPlayer, g_abGameConfig, sizeof(g_abGameConfig));

    g_dwMainThreadId = GetCurrentThreadId();
    QueryPerformanceFrequency(&g_liPerfFrequency);

    InitializePoolArena();

    // First early-out group -- compiles to the epilogue at 0x00448464.
    if (!ParseCommandLine(FindGameCdRoot())
        || !ReadVideoSettings()
        || (g_hInstance = LoadLocaleLibrary()) == NULL
        || (g_pLocaleStrings =
                LoadLocalizedStrings(g_hInstance, 0, &g_pszLocaleBuffer)) == NULL) {
        return 0;
    }

    if (g_szSaveFilePath[0] != '\0') {
        LoadUserSaveData();
    }

    // Second early-out group -- the separate epilogue at 0x00448458.
    if (!InitializeGameConfiguration()
        || !CreateMainWindow(hInstance, hPrevInstance, nCmdShow)) {
        return 0;
    }

    InitializeGameSubsystems();
    InitCommonControls();

    msg.wParam = SCREEN_INITIAL;

    // 0x004482e4 pushes 0x80, which is HIGH_PRIORITY_CLASS, not the 0x20 of
    // NORMAL_PRIORITY_CLASS. The game deliberately raises its own priority.
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    SetNetworkTimeout(g_dwDefaultNetworkTimeout);
    StartTimerEvent();

    while (InitializeRenderer()) {
        // Drain anything pending, swallowing raw keyboard input so it reaches
        // the game's own poll instead of the dialog manager.
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            switch (msg.message) {
            case WM_KEYDOWN:
            case WM_KEYUP:
            case WM_CHAR:
            case WM_SYSKEYDOWN:
            case WM_SYSKEYUP:
            case WM_SYSCHAR:
                break;
            default:
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
        }

        if (!PlayScreenTransitionVideo(nScreen)) {
            break;
        }

        SwitchScreen(nScreen);

        // Modal pump: the front-end screen runs until it posts a quit.
        while (GetMessage(&msg, NULL, 0, 0)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }

        if (msg.wParam == RACE_WPARAM_QUIT) {
            break;
        }

        SetCursor(LoadCursor(NULL, IDC_WAIT));
        StartRaceFromCourseSelect(msg.wParam);
        SetCursor(LoadCursor(NULL, IDC_ARROW));

        ShowCursor(FALSE);
        InitResolution();
        RunGameLoop();

        g_bUnsavedChanges = 1;
        nScreen = HandleRaceTransition();

        ShowCursor(TRUE);
    }

    StopTimerEvent();
    CleanupGameSubsystems();
    ReleasePoolArena();

    return ReleaseGameResources(0);
}

// ParseCommandLine reads exactly this WORD at 0x00448570 to seed ".".
// GLOBAL: ROADRASH 0x004754d0
WORD g_wDotPath = '.';
extern char g_szGamePath[256];
void __fastcall WarnInvalidArgument(const char *, const char *);

// ParseCommandLine @ 0x00448490 -- __fastcall(ECX = resolved install path).
// Mutates argv[0]; the optional -s consumes the following save filename.
// FUNCTION: ROADRASH 0x00448490
char __fastcall ParseCommandLine(char *pszPath)
{
    char *pszName;
    char **ppArg = __argv;
    int nArgs = __argc;
    char *pBackslash = strrchr(*ppArg, '\\');
    char *pSlash = strrchr(*ppArg, '/');
    pszName = pSlash > pBackslash ? pSlash : pBackslash;
    if (pszName) {
        *pszName = 0;
    }
    if (!pszPath) {
        return 0;
    }
    if (pszName) {
        char *pDot;
        ++pszName;
        pDot = strchr(pszName, '.');
        if (pDot) {
            *pDot = 0;
        }
    }
    while (--nArgs) {
        char *pszArg = *++ppArg;
        if (*pszArg == '-') {
            switch (pszArg[1]) {
            case 's':
                if (--nArgs) {
                    strcpy(g_szSaveFilePath, *++ppArg);
                } else {
                    WarnInvalidArgument(pszArg, pszName);
                }
                break;
            default:
                WarnInvalidArgument(pszArg, pszName);
                break;
            }
        } else {
            strcpy(g_szSaveFilePath, pszArg);
        }
    }
    SetCurrentDirectory(pszPath);
    *(WORD *)g_szGamePath = g_wDotPath;
    return 1;
}

#include <stdio.h>
#include "PHONEFMT.H"

char *__fastcall LoadLocalizedString(int);

// WarnInvalidArgument @ 0x00448590 -- __fastcall(ECX = argument, EDX = executable name).
// Distinct from ShowErrorMessage, the cdecl formatter at 0x00443120 that it calls.
// FUNCTION: ROADRASH 0x00448590
void __fastcall WarnInvalidArgument(const char *pszArgument, const char *pszName)
{
    char szMessage[256];
    sprintf(szMessage, LoadLocalizedString(3), pszArgument, pszName);
    ShowErrorMessage(LoadLocalizedString(1), szMessage);
}

#include "UIRENDER.H"



void InitializeScreenScratchBuffers(void);
void __fastcall InitializePixelFormatTable(DDPIXELFORMAT *);
HGDIOBJ __fastcall RenderTextShadow(HDC, int, int, COLORREF, int);

enum {
    RENDER_WIDTH = 640, RENDER_HEIGHT = 480,
    DESC_CAPS = DDSD_CAPS, DESC_OFFSCREEN = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT,
    SURFACE_PRIMARY = DDSCAPS_PRIMARYSURFACE, SURFACE_OFFSCREEN = DDSCAPS_OFFSCREENPLAIN
};

// InitializeRenderer @ 0x004485d0 -- __cdecl; AL reports surface setup success.
// FUNCTION: ROADRASH 0x004485d0
char InitializeRenderer(void)
{
    HDC hDc;
    DDSURFACEDESC desc;
    HGDIOBJ hOldFont;

    ReleaseDisplaySurfaces();
    IDirectDraw_SetDisplayMode(g_pDirectDraw, RENDER_WIDTH, RENDER_HEIGHT, 8);
    if (!IDirectDraw_SetDisplayMode(g_pDirectDraw, RENDER_WIDTH, RENDER_HEIGHT, 16)) {
        desc.dwSize = sizeof(desc);
        desc.dwFlags = DESC_CAPS;
        desc.ddsCaps.dwCaps = SURFACE_PRIMARY;
        if (!IDirectDraw_CreateSurface(g_pDirectDraw, &desc, &g_pMenuFrontSurface, 0)) {
            desc.dwFlags = DESC_OFFSCREEN;
            desc.ddsCaps.dwCaps = SURFACE_OFFSCREEN;
            desc.dwWidth = RENDER_WIDTH;
            desc.dwHeight = RENDER_HEIGHT;
            InitializePixelFormatTable(&desc.ddpfPixelFormat);
            if (!IDirectDraw_CreateSurface(g_pDirectDraw, &desc, &g_pPrimarySurface, 0) &&
                !IDirectDraw_CreateSurface(g_pDirectDraw, &desc, &g_pBackBuffer, 0) &&
                !IDirectDraw_CreateSurface(g_pDirectDraw, &desc, &g_pOverlaySurface, 0)) {
                InitializeScreenScratchBuffers();
                if (g_bShowSplashOnce) {
                    RestoreBackBuffer("Splash", g_pBackBuffer);
                    g_bShowSplashOnce = 0;
                    ShowCursor(0);
                    if (!IDirectDrawSurface_GetDC(g_pPrimarySurface, &hDc)) {
                        hOldFont = RenderTextShadow(hDc, 175, 36, 0xf0ffde, 40);
                        RenderTextShadow(hDc, 381, 30, 0xb4b4b4, 440);
                        SelectObject(hDc, hOldFont);
                        IDirectDrawSurface_ReleaseDC(g_pPrimarySurface, hDc);
                    }
                }
                return 1;
            }
            ReleaseDisplaySurfaces();
        }
        IDirectDraw_RestoreDisplayMode(g_pDirectDraw);
    }
    return 0;
}

// Splash-text helper and game-display surface setup, 0x00448790..0x00448a90.

// Macros rather than an enum: enum constants move RenderTextShadow off retail's registers.
#define TEXT_WIDTH 640
#define TEXT_HEIGHT 480
#define SPLASH_FONT_PITCH 0x4

// RenderTextShadow @ 0x00448790 -- __fastcall(ECX = DC, EDX = string index), RET 12.
// FUNCTION: ROADRASH 0x00448790
HGDIOBJ __fastcall RenderTextShadow(HDC hDc, int nString, int nHeight, COLORREF dwColor, int nY)
{
    RECT rect;
    HGDIOBJ hOldFont;
    rect.left = 4;
    rect.top = nY + 2;
    rect.right = TEXT_WIDTH;
    rect.bottom = TEXT_HEIGHT;
    hOldFont = SelectObject(hDc, CreateFont(nHeight, 0, 0, 0, FW_BOLD, 0, 0, 0,
                                         0, OUT_TT_PRECIS, 0, 0, SPLASH_FONT_PITCH, "Arial Narrow"));
    SetBkMode(hDc, TRANSPARENT);
    SetTextColor(hDc, 0);
    DrawText(hDc, g_pLocaleStrings[nString], -1, &rect, DT_CENTER | DT_WORDBREAK | DT_EXPANDTABS | DT_NOPREFIX | DT_PATH_ELLIPSIS);
    rect.top = nY;
    rect.left = 0;
    SetTextColor(hDc, dwColor);
    DrawText(hDc, g_pLocaleStrings[nString], -1, &rect, DT_CENTER | DT_WORDBREAK | DT_EXPANDTABS | DT_NOPREFIX | DT_PATH_ELLIPSIS);
    return hOldFont;
}

#include "RACEFADE.H"

extern PALETTEENTRY g_aInitialBlankPalette[256];
extern int g_nHorizonHeight;

char __fastcall CreatePrimarySurface(DDSURFACEDESC *, DWORD);

enum {
    GAME_WIDTH = 640, GAME_HEIGHT = 480,
    PALETTE_FLAGS = DDPCAPS_8BIT | DDPCAPS_INITIALIZE | DDPCAPS_ALLOW256, COLORKEY_SOURCE = DDCKEY_SRCBLT,
    FLIP_DESC_FLAGS = DDSD_CAPS | DDSD_BACKBUFFERCOUNT, FLIP_SURFACE_CAPS = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX,
    BACKBUFFER_CAPS = DDSCAPS_BACKBUFFER, OFFSCREEN_DESC_FLAGS = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH, OFFSCREEN_CAPS = DDSCAPS_OFFSCREENPLAIN
};

// InitResolution @ 0x00448870 -- __cdecl; AL reports game-surface setup success.
// FUNCTION: ROADRASH 0x00448870
char InitResolution(void)
{
    DDSURFACEDESC desc;
    union {
        DDCAPS emulationCaps;
        DDCOLORKEY colorKey;
    } scratch;
    DDCAPS driverCaps;
    int nScale = 1 - g_bHiRes;
    DWORD nBackBuffers;
    HRESULT nResult;

    g_dwScreenWidth = rr95_wide_screen_width(GAME_WIDTH >> nScale);
    g_dwScreenHeight = rr95_race_px(GAME_HEIGHT >> nScale);
    ReleaseDisplaySurfaces();
    if (g_bInset && !g_bHiRes) {
        g_dwInsetX = 160;
        g_dwInsetY = 120;
        nResult = IDirectDraw_SetDisplayMode(g_pDirectDraw, GAME_WIDTH, GAME_HEIGHT, 8);
    } else {
        g_dwInsetY = 0;
        g_dwInsetX = rr95_wide_dash_inset();
        nResult = IDirectDraw_SetDisplayMode(g_pDirectDraw, g_dwScreenWidth, g_dwScreenHeight, 8);
    }
    if (!nResult) {
        nBackBuffers = 1;
        if (g_bHiRes || g_bInset) {
            scratch.emulationCaps.dwSize = sizeof(scratch.emulationCaps);
            driverCaps.dwSize = sizeof(driverCaps);
            if (!IDirectDraw_GetCaps(g_pDirectDraw, &driverCaps, &scratch.emulationCaps) &&
                driverCaps.dwVidMemTotal > 0x100000) {
                nBackBuffers = 2;
            }
        }
        desc.dwSize = sizeof(desc);
        if (CreatePrimarySurface(&desc, nBackBuffers)) {
            if (CreateOffscreenSurfaces(&desc, nScale, (BYTE)(nBackBuffers == 2)) &&
                !IDirectDraw_CreatePalette(g_pDirectDraw, PALETTE_FLAGS,
                                                  g_aInitialBlankPalette, &g_pScreenPalette, 0)) {
                scratch.colorKey.dwColorSpaceHighValue = 0;
                scratch.colorKey.dwColorSpaceLowValue = 0;
                IDirectDrawSurface_SetColorKey(g_pMeterSurface, COLORKEY_SOURCE, &scratch.colorKey);
                scratch.colorKey.dwColorSpaceHighValue = 0;
                scratch.colorKey.dwColorSpaceLowValue = 0;
                IDirectDrawSurface_SetColorKey(g_pHudSurface, COLORKEY_SOURCE, &scratch.colorKey);
                IDirectDrawSurface_SetPalette(g_pPrimaryDDSurface, g_pScreenPalette);
                return 1;
            }
            ReleaseDisplaySurfaces();
        }
        IDirectDraw_RestoreDisplayMode(g_pDirectDraw);
    }
    return 0;
}

// CreatePrimarySurface @ 0x00448a30 -- __fastcall(ECX = descriptor, EDX = back buffers).
// FUNCTION: ROADRASH 0x00448a30
char __fastcall CreatePrimarySurface(DDSURFACEDESC *pDesc, DWORD nBackBuffers)
{
    DDSCAPS *pCaps;
    pDesc->dwBackBufferCount = nBackBuffers;
    pDesc->dwFlags = FLIP_DESC_FLAGS;
    pCaps = &pDesc->ddsCaps;
    pCaps->dwCaps = FLIP_SURFACE_CAPS;
    if (!IDirectDraw_CreateSurface(g_pDirectDraw, pDesc, &g_pPrimaryDDSurface, 0)) {
        pCaps->dwCaps = BACKBUFFER_CAPS;
        if (!IDirectDrawSurface_GetAttachedSurface(g_pPrimaryDDSurface, pCaps, &g_pAttachedBackBuffer)) {
            g_pBackBufferDDSurface = g_pAttachedBackBuffer;
            return 1;
        }
    }
    return 0;
}

// CreateOffscreenSurfaces @ 0x00448a90 -- __fastcall(ECX = descriptor, EDX = scale), RET 4.
// FUNCTION: ROADRASH 0x00448a90
char __fastcall CreateOffscreenSurfaces(DDSURFACEDESC *pDesc, int nScale, BYTE bDoubleBuffer)
{
    pDesc->dwFlags = OFFSCREEN_DESC_FLAGS;
    pDesc->ddsCaps.dwCaps = OFFSCREEN_CAPS;
    pDesc->dwWidth = rr95_race_px(720 >> (nScale + 1));
    if (g_bHiRes && !bDoubleBuffer) g_nHorizonHeight = 297;
    else g_nHorizonHeight = 320 >> nScale;
    pDesc->dwHeight = rr95_race_px(g_nHorizonHeight);
    if (!IDirectDraw_CreateSurface(g_pDirectDraw, pDesc, &g_pSceneSurface2, 0) &&
        !IDirectDraw_CreateSurface(g_pDirectDraw, pDesc, &g_pSceneSurface3, 0)) {
        pDesc->dwWidth = rr95_race_px(190 >> nScale);
        pDesc->dwHeight = rr95_race_px(64 >> nScale);
        if (!IDirectDraw_CreateSurface(g_pDirectDraw, pDesc, &g_pMeterSurface, 0)) {
            pDesc->dwWidth = rr95_race_px(GAME_WIDTH >> nScale);
            pDesc->dwHeight = rr95_race_px(122 >> nScale);
            if (!IDirectDraw_CreateSurface(g_pDirectDraw, pDesc, &g_pHudSurface, 0)) {
                return 1;
            }
        }
    }
    return 0;
}

#include "CHATSTATE.H"
#include "MIXERUI.H"
#include "ROSTERUI.H"

// RACESTART.C and HUD.C define the mini-dash and chat-state flags.
extern signed char g_bMiniDash;
extern signed char g_bChatState;

// RECORDS.H's value; including that header moves LoadChatMessages.
#define PLAYER_NAME 12

LONG __fastcall LoadControlSettings(HKEY hKey);

// Registry helpers live beside their retail code neighbors in MIXERUI.C and
// CHATLOAD.C. Keep these named prototypes at the same declaration boundary.
void __fastcall LoadMixerSettings(HKEY hKey);
void __fastcall LoadChatMessages(HKEY hKey);

// ReadVideoSettings @ 0x00448b90 -- __cdecl; registry values retain image defaults on failure.
// FUNCTION: ROADRASH 0x00448b90
char ReadVideoSettings(void)
{
    HKEY hKey;
    DWORD nPathBytes;
    union {
        DWORD nBytes;
        char szMessage[256];
    } scratch;
    char *pSlash;

    if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95",
                     0, KEY_ALL_ACCESS, &hKey)) {
        nPathBytes = 256;
        if (!RegQueryValueEx(hKey, "Path", 0, 0, (BYTE *)g_szGamePath, &nPathBytes)) {
            while ((pSlash = strchr(g_szGamePath, '/')) != 0) {
                *pSlash = '\\';
            }
            if (g_szGamePath[nPathBytes - 2] == '\\') {
                g_szGamePath[nPathBytes - 2] = 0;
            }
        }

        scratch.nBytes = 1;
        RegQueryValueEx(hKey, "HiRes", 0, 0, &g_bHiRes, &scratch.nBytes);
        if (g_bHiRes) g_bHiRes = 1;
        scratch.nBytes = 1;
        RegQueryValueEx(hKey, "Inset", 0, 0, &g_bInset, &scratch.nBytes);
        if (g_bInset) g_bInset = 1;
        scratch.nBytes = 1;
        RegQueryValueEx(hKey, "HiResBikers", 0, 0, &g_bHiResBikers, &scratch.nBytes);
        if (g_bHiResBikers) g_bHiResBikers = 1;
        scratch.nBytes = 1;
        RegQueryValueEx(hKey, "HiResCars", 0, 0, &g_bHiResCars, &scratch.nBytes);
        if (g_bHiResCars) g_bHiResCars = 1;
        scratch.nBytes = 1;
        RegQueryValueEx(hKey, "AlternateArtwork", 0, 0, &g_bAlternateArtwork, &scratch.nBytes);
        if (g_bAlternateArtwork) g_bAlternateArtwork = 1;
        scratch.nBytes = 1;
        RegQueryValueEx(hKey, "OpponentList", 0, 0, &g_bOpponentList, &scratch.nBytes);
        if (g_bOpponentList) g_bOpponentList = 1;

        scratch.nBytes = 1;
        RegQueryValueEx(hKey, "MiniDash", 0, 0, (BYTE *)&g_bMiniDash, &scratch.nBytes);
        if (g_bMiniDash > 2) g_bMiniDash = 2;
        else if (g_bMiniDash < 0) g_bMiniDash = 0;
        scratch.nBytes = 1;
        RegQueryValueEx(hKey, "ChatState", 0, 0, (BYTE *)&g_bChatState, &scratch.nBytes);
        if (g_bChatState > 2) g_bChatState = 2;
        else if (g_bChatState < 0) g_bChatState = 0;
        scratch.nBytes = 4;
        RegQueryValueEx(hKey, "VideoMode", 0, 0, (BYTE *)&g_dwVideoMode, &scratch.nBytes);
        if (g_dwVideoMode > 2) g_dwVideoMode = 2;
        else if (g_dwVideoMode < 0) g_dwVideoMode = 0;
        scratch.nBytes = 20;
        RegQueryValueEx(hKey, "Name", 0, 0, g_abLocalPlayer + PLAYER_NAME, &scratch.nBytes);
        scratch.nBytes = 4;
        RegQueryValueEx(hKey, "Group", 0, 0, (BYTE *)&g_nSelectedMusicGroup, &scratch.nBytes);
        if (g_nSelectedMusicGroup > 5) g_nSelectedMusicGroup = 5;
        else if (g_nSelectedMusicGroup < 0) g_nSelectedMusicGroup = 0;
        scratch.nBytes = 4;
        RegQueryValueEx(hKey, "Track", 0, 0, (BYTE *)&g_dwCurrentSongIndex, &scratch.nBytes);
        if (g_dwCurrentSongIndex > 13) g_dwCurrentSongIndex = 13;
        else if (g_dwCurrentSongIndex < 0) g_dwCurrentSongIndex = 0;

        LoadMixerSettings(hKey);
        LoadChatMessages(hKey);
        LoadControlSettings(hKey);
        scratch.nBytes = 1;
        RegQueryValueEx(hKey, "CheckDialup", 0, 0, &g_bCheckDialup, &scratch.nBytes);
        if (g_bCheckDialup) g_bCheckDialup = 1;
        RegCloseKey(hKey);
        return 1;
    }

    strcpy(scratch.szMessage, LoadLocalizedString(2));
    ShowErrorMessage(LoadLocalizedString(0), scratch.szMessage);
    return 0;
}

// ProcessNetworkPlayers @ 0x00430e90 stops its 0x20-byte name cursor at
// 0x0049740c, four bytes inside the following chat state. Preserve that adjacency.
// ROSTERDATA.CPP preserves the roster/chat boundary in native .bss storage.

// Game configuration, drive classification and subsystem lifecycle, 0x00448f90..0x00449110.
#include "RACESYNC.H"

// Data/ and .RSC are pooled literals first emitted by LoadBikeSpec
// @ 0x00405e30. The configuration names are this unit's own pooled literals;
// LoadFamiliesArchive shares the Families literal.

extern HANDLE g_hAudioSyncSemaphore;
char LoadLocaleFonts(void);
char *__fastcall BuildAssetPath(const char *, const char *, const char *);
char __fastcall IsPathNotOnCdRom(const char *);
int __fastcall ReadAssetHeader(const char *, void *);

// InitializeGameConfiguration @ 0x00448f90 -- __cdecl, AL success.
// Palette RGB halves while the fourth byte is copied unchanged.
// FUNCTION: ROADRASH 0x00448f90
char InitializeGameConfiguration(void)
{
    if (LoadLocaleFonts()) {
        const char *pszPath = BuildAssetPath("Data/", "Families", ".RSC");
        if (pszPath) {
            g_bDataNotOnCdRom = IsPathNotOnCdRom(pszPath);
            pszPath = BuildAssetPath("Data/", "Palette", ".RAW");
            if (pszPath && ReadAssetHeader(pszPath, g_abFullBrightPalette)) {
                int nOffset;
                g_abFullBrightPalette[0] = g_abFullBrightPalette[1] = g_abFullBrightPalette[2] = 0;
                nOffset = 0;
                do {
                    BYTE bRed = g_abFullBrightPalette[nOffset];
                    BYTE bReserved = g_abFullBrightPalette[nOffset + 3];
                    g_abHalfBrightPalette[nOffset] = bRed >> 1;
                    g_abHalfBrightPalette[nOffset + 1] = g_abFullBrightPalette[nOffset + 1] >> 1;
                    g_abHalfBrightPalette[nOffset + 2] = g_abFullBrightPalette[nOffset + 2] >> 1;
                    g_abHalfBrightPalette[nOffset + 3] = bReserved;
                    nOffset += 4;
                } while (nOffset < (int)sizeof(g_abFullBrightPalette));
                InitializeCriticalSection(&g_RaceSyncLock);
                InitializeCriticalSection(&g_RaceStateCritSec);
                InitializeCriticalSection(&g_NetSendLock);
                g_hAudioSyncSemaphore = rr95_lan_semaphore(0, 0, 1, "Audio synchonization");
                return 1;
            }
        }
    }
    return 0;
}

// IsPathNotOnCdRom @ 0x00449090 -- __fastcall(ECX = path), AL result.
// True when the path's drive type is not CD-ROM.
// FUNCTION: ROADRASH 0x00449090
char __fastcall IsPathNotOnCdRom(const char *pszPath)
{
    char szFullPath[MAX_PATH];
    GetFullPathName(pszPath, MAX_PATH, szFullPath, 0);
    szFullPath[3] = 0;
    return GetDriveType(szFullPath) != DRIVE_CDROM;
}

// Process-wide subsystem lifecycle follows the configuration helpers in retail.

extern BOOL g_bScreenSaverWasActive;

void DetectKeyboardLayout(void);          // 0x0040e5f0, __cdecl
void SetupRaceEnvironment(void);          // 0x00442960, __cdecl
void RegisterMusicThreadMessages(void);   // 0x00402fc0, __cdecl
void ShutdownRaceState(void);             // 0x00442970, __cdecl

// __fastcall(ECX/CL = whether to shut down the DirectSound device as well).
void __fastcall StopMusicThread(char bShutdownDevice); // 0x00402f50

// InitializeGameSubsystems @ 0x004490d0 -- __cdecl, no arguments.
// WinMain is the sole caller. Save and conditionally disable the screen saver,
// then initialize keyboard mapping, race resources and music-thread messages.
// The binary ignores both SystemParametersInfo return values and hoists the
// shared import into ESI across the two calls.
// FUNCTION: ROADRASH 0x004490d0
void InitializeGameSubsystems(void)
{
    SystemParametersInfo(SPI_GETSCREENSAVEACTIVE, 0, &g_bScreenSaverWasActive, 0);
    if (g_bScreenSaverWasActive) {
        SystemParametersInfo(SPI_SETSCREENSAVEACTIVE, 0, 0, 0);
    }

    DetectKeyboardLayout();
    SetupRaceEnvironment();
    RegisterMusicThreadMessages();
}

// CleanupGameSubsystems @ 0x00449110 -- __cdecl, no arguments.
// WinMain is the sole caller and ignores EAX. Stop the music thread with device
// shutdown enabled, close its synchronization handle, then release subsystem
// and race state. Restore the screen saver only if initialization found it on;
// the binary ignores the return values of CloseHandle and SystemParametersInfo.
// MSVC 4.0 also reproduces the retail push/pop EBX pair, although this wrapper
// never otherwise uses that register.
// FUNCTION: ROADRASH 0x00449110
void CleanupGameSubsystems(void)
{
    StopMusicThread(1);
    CloseHandle(g_hAudioSyncSemaphore);
    ShutdownSubsystems();
    ShutdownRaceState();

    if (g_bScreenSaverWasActive) {
        SystemParametersInfo(SPI_SETSCREENSAVEACTIVE, g_bScreenSaverWasActive, 0, 0);
    }
}

char CheckDialupAdapter(void);

// PlayScreenTransitionVideo @ 0x00449150 -- __fastcall(ECX = screen), AL success.
// A win outside network play sets the course's PLAYER_COURSES_WON bit in the player record, g_abLocalPlayer. A screen
// with no clip runs the intro once, then NoVideo; AL is 0 only when the dial-up warning closes with IDOK.
// FUNCTION: ROADRASH 0x00449150
char __fastcall PlayScreenTransitionVideo(int nScreen)
{
    const char *pszVideo = 0;
    int nDelay = 6;
    BYTE bTrackMask;
    // Arms are emitted by case value; this source order gives retail's clip-name pool.
    switch (nScreen) {
    case MENU_SCREEN_WIN:
        if (g_dwGameMode != GAME_MODE_NETWORK) {
            switch (g_abLocalPlayer[PLAYER_COURSE]) {
            case 1: bTrackMask = 1; break;
            case 2: bTrackMask = 2; break;
            case 3: bTrackMask = 4; break;
            case 4: bTrackMask = 8; break;
            case 5: bTrackMask = 16; break;
            }
            g_abLocalPlayer[PLAYER_COURSES_WON] |= bTrackMask;
        }
        if (g_abLocalPlayer[PLAYER_COURSES_WON] == ALL_COURSES_WON) {
            if (g_abLocalPlayer[PLAYER_LEVEL] == LAST_LEVEL) {
                pszVideo = "FinalWin";
                nDelay = 0;
            } else {
                pszVideo = "Level";
            }
        } else {
            pszVideo = "Win";
        }
        break;
    case MENU_SCREEN_LOSE: pszVideo = "Lose"; nDelay = 10; break;
    case MENU_SCREEN_BUST: pszVideo = "Busted"; break;
    case MENU_SCREEN_WRECK: pszVideo = "Wreck"; break;
    }
    if (pszVideo) {
        PlayVideoClip(pszVideo, nDelay, 4);
        return 1;
    }
    if (g_bIntroPending) {
        if (!rr95_skip_intro_enabled()) Sleep(2222);
        RestoreBackBuffer("Credits", 0);
        RestoreBackBuffer("Main", 0);
        ShowCursor(1);
        if (CheckDialupAdapter() && DialogBoxParam(0, MAKEINTRESOURCE(500), g_dwMainWindow, (DLGPROC)DialupWarningDialogProc, 0)) {
            return 0;
        }
        if (rr95_skip_intro()) return 1; PlayVideoClip("StudLogo", 0, 32);
        PlayVideoClip("PapyLogo", 0, 32);
        PlayVideoClip("Intro", 0, 4);
        g_bIntroPending = 0;
        return 1;
    }
    PlayVideoClip("NoVideo", 0, 4);
    return 1;
}

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

STATIC_ASSERT(sizeof(DialupDialogControl) == 0x10, DialupDialogControlSize);

#include "INPUT.H"

// DialupWarningDialogProc @ 0x004492e0 -- __stdcall(HWND, UINT, WPARAM, LPARAM), RET 16.
// The final layout record configures the dialog itself; '+' extends a label upward.
// FUNCTION: ROADRASH 0x004492e0
BOOL CALLBACK DialupWarningDialogProc(HWND hWnd, UINT nMsg, WPARAM wParam, LPARAM lParam)
{
    switch (nMsg) {
    case WM_INITDIALOG: {
        DWORD *pId;
        DialupDialogControl *pControl = g_aDialupDialogLayout;
        do {
            HWND hControl;
            pId = &pControl->dwId;
            if (*pId) {
                hControl = GetDlgItem(hWnd, *pId);
            } else {
                hControl = hWnd;
            }
            SetControlFont(hControl);
            if (pControl->wWidth) {
                do {
                    if (pControl->dwStringId) {
                        const char *pszText = g_pLocaleStrings[pControl->dwStringId];
                        if (*pszText == '+') {
                            SetWindowText(hControl, pszText + 1);
                            MoveWindow(hControl, pControl->wX, pControl->wY - 8,
                                       pControl->wWidth, pControl->wHeight + 8, 0);
                            ShowWindow(hControl, SW_SHOWNORMAL);
                            break;
                        }
                        SetWindowText(hControl, pszText);
                    }
                    MoveWindow(hControl, pControl->wX, pControl->wY,
                               pControl->wWidth, pControl->wHeight, 0);
                    ShowWindow(hControl, SW_SHOWNORMAL);
                } while (0);
            } else {
                ShowWindow(hControl, SW_HIDE);
            }
            ++pControl;
            if (!*pId) {
                break;
            }
        } while (1);
        return 1;
    }
    case WM_COMMAND: {
        short nId = (short)wParam;
        if (nId != 5001) {
            HKEY hKey;
            if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95",
                              0, KEY_ALL_ACCESS, &hKey)) {
                g_bCheckDialup = IsDlgButtonChecked(hWnd, 5001) == 0;
                RegSetValueEx(hKey, "CheckDialup", 0, REG_BINARY, &g_bCheckDialup, 1);
                RegCloseKey(hKey);
            }
            EndDialog(hWnd, nId == IDOK);
        }
        return 1;
    }
    }
    (void)lParam;
    return 0;
}

// CheckDialupAdapter @ 0x00449470 -- __cdecl, AL result.
// Registry access and fixed 16-byte adapter comparison mirror the retail checks.
// FUNCTION: ROADRASH 0x00449470
char CheckDialupAdapter(void)
{
    HKEY hDevice;
    HKEY hRoot;
    DWORD nNameLength;
    HKEY hBindings;
    DWORD nDescriptionLength;
    DWORD nDataLength;
    DWORD dwType;
    char szName[32];
    BYTE aDescription[80];
    BYTE aData[256];
    if (g_bCheckDialup && !RegOpenKeyEx(HKEY_LOCAL_MACHINE, "Enum\\Root\\Net", 0, KEY_ALL_ACCESS, &hRoot)) {
        DWORD nIndex = 0;
        int bEnumerated;
        for (;;) {
            nNameLength = 32;
            bEnumerated = RegEnumKeyEx(hRoot, nIndex, szName, &nNameLength, 0, 0, 0, 0) == 0;
            if (bEnumerated) {
                if (!RegOpenKeyEx(hRoot, szName, 0, KEY_ALL_ACCESS, &hDevice)) {
                    nDescriptionLength = 80;
                    if (!RegQueryValueEx(hDevice, "DeviceDesc", 0, 0, aDescription, &nDescriptionLength)) {
                        if (!memcmp(aDescription, "Dial-Up Adapter", sizeof("Dial-Up Adapter"))) {
                            if (!RegOpenKeyEx(hDevice, "Bindings", 0, KEY_ALL_ACCESS, &hBindings)) {
                                nDataLength = 256;
                                nNameLength = 32;
                                if (!RegEnumValue(hBindings, 0, szName, &nNameLength, 0, &dwType, aData, &nDataLength)) {
                                    RegCloseKey(hBindings);
                                    RegCloseKey(hDevice);
                                    RegCloseKey(hRoot);
                                    return 1;
                                }
                                RegCloseKey(hBindings);
                            }
                        }
                    }
                    RegCloseKey(hDevice);
                }
                ++nIndex;
            } else {
                break;
            }
        }
        RegCloseKey(hRoot);
    }
    return 0;
}

// Main-window creation and DirectDraw initialization, 0x004495f0..0x00449730.

LRESULT CALLBACK RashRootWndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK RashInfoWndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK MainDialogProc(HWND, UINT, WPARAM, LPARAM);
char InitializeDirectDraw(void);

// CreateMainWindow @ 0x004495f0 -- __fastcall(ECX = instance, EDX = previous), RET 4.
// Three registered classes share a background brush; the root window uses a null instance.
// FUNCTION: ROADRASH 0x004495f0
char __fastcall CreateMainWindow(HINSTANCE hInstance, HINSTANCE hPrevInstance, int nCmdShow)
{
    WNDCLASS wc;
    if (!hPrevInstance) {
        wc.cbClsExtra = 0;
        wc.cbWndExtra = 0;
        wc.style = CS_GLOBALCLASS;
        wc.lpfnWndProc = (WNDPROC)RashRootWndProc;
        wc.hInstance = hInstance;
        wc.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(102));
        wc.hCursor = 0;
        wc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
        wc.lpszMenuName = 0;
        wc.lpszClassName = "RashRoot";
        if (!RegisterClass(&wc)) {
            return 0;
        }
        wc.hIcon = 0;
        wc.lpfnWndProc = (WNDPROC)RashInfoWndProc;
        wc.lpszClassName = "RashInfo";
        if (!RegisterClass(&wc)) {
            return 0;
        }
        wc.lpfnWndProc = (WNDPROC)MainDialogProc;
        wc.cbWndExtra = 2;
        wc.lpszClassName = "RashButton";
        if (!RegisterClass(&wc)) {
            return 0;
        }
    }
    g_dwMainWindow = CreateWindowEx(WS_EX_TOPMOST, "RashRoot", "Road Rash", WS_POPUP,
                                   0, 0, 640, 480, 0, 0, 0, 0);
    if (g_dwMainWindow) {
        ShowWindow(g_dwMainWindow, nCmdShow);
        UpdateWindow(g_dwMainWindow);
        return InitializeDirectDraw();
    }
    return 0;
}

// InitializeDirectDraw @ 0x00449730 -- __cdecl, AL = 1 on success.
// The SDK declaration and import library both use DirectDrawCreate's stdcall ABI.
// FUNCTION: ROADRASH 0x00449730
char InitializeDirectDraw(void)
{
    DDCAPS driverCaps;
    DDCAPS emulationCaps;

    if (!DirectDrawCreate(0, &g_pDirectDraw, 0)) {
        emulationCaps.dwSize = sizeof(emulationCaps);
        driverCaps.dwSize = sizeof(driverCaps);
        if (!IDirectDraw_GetCaps(g_pDirectDraw, &driverCaps, &emulationCaps)) {
            if (driverCaps.dwCaps & DDCAPS_NOHARDWARE) {
                ShowErrorMessage(0, g_pLocaleStrings[314]);
            }
        }
        if (!IDirectDraw_SetCooperativeLevel(g_pDirectDraw, g_dwMainWindow,
                DDSCL_FULLSCREEN | DDSCL_ALLOWREBOOT | DDSCL_EXCLUSIVE | DDSCL_ALLOWMODEX)) {
            return 1;
        }
    }
    return 0;
}
