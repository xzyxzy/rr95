#include "../compat/race_music_bridge.h"
#include "../compat/widescreen_bridge.h"
#include "../compat/native_120hz_bridge.h"
#include "../compat/vibration_bridge.h"
#include "../compat/course_map_bridge.h"
#include "../compat/achievements_bridge.h"
#include "../compat/cd_player_bridge.h"
#include "../compat/opponents_bridge.h"
#include "BIKEIMPACT.H"
#include <string.h>
#include "INPUT.H"

extern BYTE g_bRaceOver, g_bPlayerFinishOrder;
extern int g_nRaceEndDelay, g_nGameRaceState;

extern BYTE g_bRaceMessageIsPinned;
extern char g_szHudRaceMessage[256];

enum { RACE_OUTCOME_FROM_PLACE = 127, RACE_OUTCOME_PODIUM = 2, RACE_WAIT_MESSAGE = 430 };

#include <windows.h>
#include "SAVEGAME.H"
#include "RESULT.H"

#include "RACESELECT.H"
extern DWORD g_dwSavedNetworkTimeout; // adjacent to the fade palette in RACEFADE.C
extern int g_nGameRaceState;

DWORD GetNetworkTimeout(void);
void __fastcall SetNetworkTimeout(DWORD);
void __fastcall ReleaseJoystick(UINT);
void __fastcall StopMusicThread(char);
void LoadRace(void);

#include "LOBBY.H"

extern signed char g_bChatState;
// GAMEFREE's mini-dash setting opens this object's block, ahead of the horizon names, as in retail.
// GLOBAL: ROADRASH 0x00467a98
signed char g_bMiniDash = 0;
extern BYTE g_bOpponentList;

void __fastcall ShutdownAudioOutput(int);
void ShutdownRace(void);
void __fastcall CaptureJoystick(HWND, UINT);
int __fastcall CheckNetworkTimeout(int);

enum {
    RACE_END_STATE_2 = 2,
    RACE_END_STATE_3 = 3,
    RACE_END_STATE_4 = 4,
    RACE_RESULT_1 = 1,
    RACE_RESULT_2 = 2
};

// Transport storage is native in RACEWIRE.C; preserve its declaration here.
extern int g_nNetworkTransport;
extern BYTE g_bRaceChallengeInProgress, g_bPlayerFinishOrder;

extern BYTE g_abLocalPlayer[32];
// RECORDS.H's value; including that header moves GetBikeClassName.
#define PLAYER_BIKE 4

#include "MENU.H"

// GLOBAL: ROADRASH 0x00467aa0
char *g_apszHorizonNames[COURSE_COUNT] = { "City", "Sierra", "Penin", "Napa", "PCH" };

extern BYTE g_bHiRes;
char IsMetricUnits(void);
char *GetBikeClassName(void);
char *__fastcall BuildAssetPath(const char *, const char *, const char *);
int __fastcall LoadHorizonBitmap(const char *);
int __fastcall LoadMeterBitmap(const char *);
int __fastcall LoadHudBitmap(const char *);

#include "RACEWIRE.H"
#include "RACEFADE.H"

#include "HUDDRAW.H"
#include "NETSTATEIN.H"
#include "MENUINPUT.H"
#include "MIDIASSET.H"
extern LARGE_INTEGER g_liPerfFrequency;           // 0x004753e8, GAMEFREE.C
extern PALETTEENTRY g_aBlackPalette[RACE_PALETTE_ENTRIES]; // all black, RACELOAD.C
extern LARGE_INTEGER g_liRaceClockOrigin;                // race epoch, RACELOAD.C
extern BYTE g_bSkipRaceFades;                         // fade cut, RACELOAD.C
extern int g_nRaceTickCount;                          // frame mark, RACELOAD.C
extern DWORD g_dwNetRemoteFrame;                        // NETGLOBALS.C
extern BYTE g_bSuppressFramesCatchUp;             // 0x004c5cd1, common/NETQUEUEINCOMMON3.C
void StartPerformanceTimer(void);                 // 0x004163b0
void __fastcall ClearRiderSlot(int nClient);      // 0x004309f0
void AnnounceRaceExit(void);                    // 0x00430e00
void __fastcall SetNetworkTimeout(DWORD dwSeconds); // 0x0043b270
void InitializeGameTimer(void);                   // 0x00442dd0
int __fastcall StepRaceFrame(int nTicks);         // 0x00442e10
void RenderGameScreen(void);                      // 0x004439f0
void __fastcall ProcessGameFrame(int nTicks);     // 0x0044b2e0

enum { RACE_TICK_RATE = 60, RACE_MAX_CATCH_UP = 20, SERIAL_START_SETTLE_MS = 66 };

// EndRaceWithOutcome @ 0x00416010 -- __fastcall(ECX = outcome, EDX = delay); the first pending outcome wins.
// FUNCTION: ROADRASH 0x00416010
void __fastcall EndRaceWithOutcome(int nState, int nDelay)
{
    if (!g_nRaceEndDelay && !g_bRaceOver) {
        if (nState == RACE_OUTCOME_FROM_PLACE) {
            g_nGameRaceState = ((g_bHasJoinedNetwork | g_bIsNetworkHost) ? 1 : 3) <= rr95_opponents_place(g_bPlayerFinishOrder);
            g_nGameRaceState += RACE_OUTCOME_PODIUM;
        } else g_nGameRaceState = nState;
        if (nDelay > 0) g_nRaceEndDelay = nDelay;
        else g_bRaceOver = 1;
        if (g_bIsNetworkHost) {
            g_bRaceMessageIsPinned = 1;
            strcpy(g_szHudRaceMessage, g_pLocaleStrings[RACE_WAIT_MESSAGE]);
        }
    }
}

// StartRaceFromCourseSelect @ 0x004160c0 -- __fastcall(ECX = 1-based course, low byte used).
// Keep the caller's integer ABI; narrow only the two course stores.
// FUNCTION: ROADRASH 0x004160c0
void __fastcall StartRaceFromCourseSelect(int nScreen)
{
    g_dwSavedNetworkTimeout = GetNetworkTimeout();
    SetNetworkTimeout(g_dwSavedNetworkTimeout * 3);
    if (g_dwGameMode != GAME_MODE_NETWORK) {
        g_abLocalPlayer[PLAYER_CLIENT] = 0;
    }
    g_abLocalPlayer[PLAYER_COURSE] = (BYTE)nScreen;
    g_bCurrentCourseIndex = (BYTE)nScreen - 1;
    ReleaseJoystick(0);
    StopMusicThread(0);
    LoadRace();
    g_nGameRaceState = 1;
}

// HandleRaceTransition @ 0x00416120 -- __cdecl; teardown and registry writes precede every return path.
// FUNCTION: ROADRASH 0x00416120
int HandleRaceTransition(void)
{
    HKEY hKey;

    rr95_vibration_stop(); rr95_race_music_stop(); ShutdownAudioOutput(1); rr95_cd_player_end_race();
    ShutdownRace();
    CaptureJoystick(g_dwMainWindow, 0);
    if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95",
                      0, KEY_ALL_ACCESS, &hKey)) {
        RegSetValueEx(hKey, "ChatState", 0, REG_BINARY, (BYTE *)&g_bChatState, 1);
        RegSetValueEx(hKey, "MiniDash", 0, REG_BINARY, (BYTE *)&g_bMiniDash, 1);
        RegSetValueEx(hKey, "OpponentList", 0, REG_BINARY, &g_bOpponentList, 1);
        RegCloseKey(hKey);
    }
    if (g_bRaceChallengeInProgress) {
        g_abLocalPlayer[PLAYER_COURSE] = 0;
        CloseDialogSession(0);
        g_bRaceChallengeInProgress = 0;
        return MENU_SCREEN_MANO;
    }
    if (g_bIsNetworkHost | g_bHasJoinedNetwork) {
        g_abLocalPlayer[PLAYER_COURSE] = 0;
        if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI || g_bHasJoinedNetwork) {
            if (CheckNetworkTimeout(g_bIsNetworkHost)) return MENU_SCREEN_MANO;
        }
    } else {
        g_abLocalPlayer[PLAYER_FINISH_PLACE] = g_bPlayerFinishOrder;
    }
    if (!g_dwGameMode) return MENU_SCREEN_MAIN;

    rr95_achievements_race_end(); switch (g_nGameRaceState) {
    case RACE_END_STATE_2:
        return MENU_SCREEN_WIN;
    case RACE_END_STATE_3:
        return MENU_SCREEN_LOSE;
    case RACE_END_STATE_4:
        if (g_bIsNetworkHost | g_bHasJoinedNetwork) {
            RecordRaceResult(g_abLocalPlayer[PLAYER_CLIENT], 0, RACE_RESULT_2, 0xffffffff, 1);
        }
        return MENU_SCREEN_BUST;
    default:
        if (g_bIsNetworkHost | g_bHasJoinedNetwork) {
            RecordRaceResult(g_abLocalPlayer[PLAYER_CLIENT], 0, RACE_RESULT_1, 0xffffffff, 1);
        }
        return MENU_SCREEN_WRECK;
    }
}

// GetBikeClassName @ 0x004162c0 -- __cdecl; bike types 0..14 select dashboard paths.
// Out-of-range values are returned as pointer-sized integers by the retail switch.
// The Sport arm precedes the Super arm so cl 10 pools the class names as retail does;
// it still lays out the arms and the jump table by case value.
// FUNCTION: ROADRASH 0x004162c0
char *GetBikeClassName(void)
{
    char *pszClass = (char *)(DWORD)g_abLocalPlayer[PLAYER_BIKE];
    switch ((DWORD)pszClass) {
    case 0: case 1: case 2: case 3: case 4:
        return "Rat";
    case 10: case 11: case 12: case 13: case 14:
        pszClass = "Sport";
        break;
    case 5: case 6: case 7: case 8: case 9:
        return "Super";
    }
    return pszClass;
}

// LoadDashBackground @ 0x00416310 -- __cdecl; load the horizon, meter and bike dashboard.
// Resolution and metric settings select filenames, independently of the bike class.
// FUNCTION: ROADRASH 0x00416310
void LoadDashBackground(void)
{
    char *pszDash;
    char *pszHorizon;
    char *pszMeter;
    char bMetric;

    if (g_bHiRes) {
        pszHorizon = "Images/Horizons/";
        bMetric = IsMetricUnits();
        pszMeter = "BigMeter";
        pszDash = "/kHiDash.BOB";
        if (!bMetric) pszDash = "/mHiDash.BOB";
    } else {
        pszHorizon = "Images/Horizons/L";
        bMetric = IsMetricUnits();
        pszMeter = "LilMeter";
        pszDash = "/kLoDash.BOB";
        if (!bMetric) pszDash = "/mLoDash.BOB";
    }
    LoadHorizonBitmap(BuildAssetPath(pszHorizon, g_apszHorizonNames[(signed char)g_bCurrentCourseIndex], ".BOB"));
    LoadMeterBitmap(BuildAssetPath("Images/", pszMeter, ".BOB"));
    LoadHudBitmap(BuildAssetPath("Images/Bikes/", GetBikeClassName(), pszDash));
}

// StartPerformanceTimer @ 0x004163b0 -- __cdecl; epoch and one-based frame mark.
// FUNCTION: ROADRASH 0x004163b0
void StartPerformanceTimer(void)
{
    QueryPerformanceCounter(&g_liRaceClockOrigin);
    g_nRaceTickCount = 1;
}

// RunGameLoop @ 0x004163d0 -- __cdecl; one race from the first two frames to the closing fade.
// Waits for the start-of-race WM_QUIT (wParam 8), then runs fixed 60 Hz ticks paced by
// the performance counter, catching up at most twenty ticks unless a pause discards them.
// FUNCTION: ROADRASH 0x004163d0
void RunGameLoop(void)
{
    MSG message;
    LARGE_INTEGER now;
    __int64 nFrameTime;
    int nTicks;

    nTicks = 1;
    g_dwRaceLoopActive = 1;
    LoadDashBackground();
    InitializeGameTimer();
    g_szHudRaceMessage[0] = 0;
    ProcessGameFrame(nTicks);
    RenderGameScreen();
    ProcessGameFrame(nTicks);
    RenderGameScreen();
    if (g_bSkipRaceFades)
        IDirectDrawPalette_SetEntries(g_pScreenPalette, 0, 0, RACE_PALETTE_ENTRIES, RACE_DIM_PALETTE);
    else RunPaletteFade(AnimatePaletteFade);
    InitializeRaceAudio();
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) ClearRiderSlot(g_abLocalPlayer[PLAYER_CLIENT]);
    else PostQuitMessage(8);
    while (GetMessage(&message, 0, 0, 0) || message.wParam != 8) {
        TranslateMessage(&message);
        DispatchMessage(&message);
    }
    RegFlushKey(HKEY_CLASSES_ROOT);
    RegFlushKey(HKEY_CURRENT_USER);
    RegFlushKey(HKEY_LOCAL_MACHINE);
    RegFlushKey(HKEY_USERS);
    RegFlushKey(HKEY_CURRENT_CONFIG);
    RegFlushKey(HKEY_DYN_DATA);
    if (g_bIsNetworkHost) {
        do {
            QueryPerformanceCounter(&now);
        } while ((int)((DWORD)((now.LowPart - message.lParam) * 1000) / g_liPerfFrequency.QuadPart) <
                 SERIAL_START_SETTLE_MS);
    }
    SetNetworkTimeout(g_dwSavedNetworkTimeout);
    nFrameTime = g_liPerfFrequency.QuadPart / RACE_TICK_RATE;
    StartPerformanceTimer(); if (rr95_native120_loop()) goto native120_done;
    while (!StepRaceFrame(g_bSuppressFramesCatchUp ? 1 : nTicks)) { rr95_wide_race_frame();
        RenderGameScreen();
        g_nRaceTickCount += nTicks;
        if (g_bHasJoinedNetwork) {
            int nDrift = g_bLinkLatencyFrames - g_dwFrameCounter + g_dwNetRemoteFrame;
            if (nDrift > 0) nFrameTime--;
            else if (nDrift < 0) nFrameTime++;
        }
        do {
            QueryPerformanceCounter(&now);
            nTicks = (int)((now.QuadPart - g_liRaceClockOrigin.QuadPart) / nFrameTime) - g_nRaceTickCount + 1;
        } while (nTicks <= 0);
        if (!g_bSuppressFramesCatchUp && nTicks > RACE_MAX_CATCH_UP) nTicks = RACE_MAX_CATCH_UP;
    }
    native120_done: if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        AnnounceRaceExit();
        if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) g_bSkipRaceFades = 1;
    }
    rr95_race_music_fade(); if (g_bSkipRaceFades)
        IDirectDrawPalette_SetEntries(g_pScreenPalette, 0, 0, RACE_PALETTE_ENTRIES, g_aBlackPalette);
    else RunPaletteFade(AnimatePaletteFadeOut);
    g_dwRaceLoopActive = 0; rr95_vibration_stop(); rr95_wide_race_end(); rr95_course_map_race_end();
}
