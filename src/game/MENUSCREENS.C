#if defined(_WIN64)
#include "../compat/racer_data_native.h"
#endif
#include "../compat/menu_navigation_bridge.h"
#include "../compat/display_menu_bridge.h"
#include "../compat/race_pause_bridge.h"
#include "../compat/build_info_bridge.h"
#include "../compat/cd_player_bridge.h"
#include "../compat/widescreen_bridge.h"
#include "../compat/gamepad_glyphs_bridge.h"
#include "../compat/taunt_bridge.h"
#include "../compat/skip_intro_bridge.h"
#include "../compat/ps1_controls_bridge.h"
#include "../compat/opponents_bridge.h"
#include "../compat/klub_grudge_bridge.h"
#include "../compat/rider_aggression_bridge.h"
#include "../compat/save_footer_bridge.h"
#include "../compat/menu_help_shadow_bridge.h"
#include "../compat/options_shadow_bridge.h"
#include "../compat/achievements_bridge.h"
#include "../compat/upstream_declarations.h"
// Menu joystick/cursor callbacks and the 0x00468f50..0x0046b023 initialized image.
// Joystick helpers precede the cursor callbacks in retail. The intervening
// scroll/track data must precede the prices and general-menu tables below.
#include <windows.h>

#include "INPUT.H"

// CaptureJoystick @ 0x0041f430 -- __fastcall(ECX = window, EDX = joystick ID).
// FUNCTION: ROADRASH 0x0041f430
void __fastcall CaptureJoystick(HWND hWindow, UINT nJoystick)
{
    if (g_abJoystickPresent[nJoystick]) {
        MMRESULT nResult = joySetCapture(hWindow, nJoystick, 10, 0);
        if (nResult == 6 || (nResult >= 0xa5 && nResult <= 0xa7)) {
            g_abJoystickPresent[nJoystick] = 0;
        }
    }
}

// INPUT.C owns both presence bytes at 0x00465fe0 and the space label.
extern char g_szSpace[];

// ReleaseJoystick @ 0x0041f470 -- __fastcall(ECX = joystick ID).
// FUNCTION: ROADRASH 0x0041f470
void __fastcall ReleaseJoystick(UINT nJoystick)
{
    if (g_abJoystickPresent[nJoystick]) {
        joyReleaseCapture(nJoystick);
    }
}


// MainDialogProc @ 0x004227d0 updates this scroll step; AnimateSplashScreen @
// 0x00424230 reads it. The track lengths follow at their native eight-byte boundary.
// GLOBAL: ROADRASH 0x00468f50
int g_nSplashScrollStep = 1;
// GLOBAL: ROADRASH 0x00468f58
DWORD g_adwTrackLengths[COURSE_COUNT * LEVEL_COUNT] = {
    53, 84, 115, 135, 163, 53, 79, 98, 129, 171,
    53, 80, 110, 150, 168, 50, 76, 106, 128, 185,
    55, 81, 110, 126, 161
};

// The general-menu image follows, without changing declaration boundaries.

// Shared bike-price and starting-cash tables precede the screen controls.
// GLOBAL: ROADRASH 0x00468fc0
DWORD g_adwBikePrices[15] = {
    4495, 3249, 3497, 5489, 2999, 29998, 18999, 40000,
    21789, 34888, 13796, 16875, 11988, 9199, 6994
};
// GLOBAL: ROADRASH 0x00469000
WORD g_awStartingCash[9] = {500, 200, 500, 1000, 400, 750, 800, 600, 500};

#include "FRONTEND.H"
#include "LOBBY.H"

int __fastcall OnThrashModeSelected(MenuControl *pControl);
int __fastcall OnBigGameModeSelected(MenuControl *pControl);
int __fastcall OnCourseSelected(MenuControl *pControl);

// Main-menu and track-picker image records, including callback relocations.
// The track picker's sixth record starts empty and is assigned by SwitchScreen.
// The remaining front-end and result records follow in the same allocation.
// GLOBAL: ROADRASH 0x00469018
MenuControl g_mainMenuControls[4] = {
    {0, MENU_SCREEN_TRACKS, 2,   0, 420, 160, 60, {3,1,0,0,1,3,0,0}, 4, 1, {0}, (void *)OnThrashModeSelected, 3, 0x4850},
    {0, MENU_SCREEN_CHARACTERS, 4, 160, 420, 160, 60, {0,2,1,1,2,0,0,0}, 4, 1, {0}, (void *)OnBigGameModeSelected, 5, 0x4850},
    {0, MENU_SCREEN_MANO,13, 320, 420, 160, 60, {1,3,2,2,3,1,0,0}, 4, 1, {0}, (void *)InitializeDialogState, 14, 0x4850},
    {0, MENU_SCREEN_RESTROOM, 6, 480, 420, 160, 60, {2,0,3,3,0,2,0,0}, 0x8004, 1, {0}, 0, 7, 0x4850}
};
// Corner templates for the track picker's sixth record. RashRootWndProc's
// one-based bulletin index folds the picker's base onto the last of them.
// GLOBAL: ROADRASH 0x004690f8
MenuControl g_TrackPickerKlubControl = {
    0, MENU_SCREEN_KLUB, 48, 426, 450, 214, 30,
    {3, 1, 4, 4, 0, 4, 0, 0}, 0x8805, 1, {0}, 0, 49, 0x4850
};
// GLOBAL: ROADRASH 0x00469130
MenuControl g_TrackPickerRestroomControl = {
    0, MENU_SCREEN_RESTROOM, 6, 426, 450, 214, 30,
    {3, 1, 4, 4, 0, 4, 0, 0}, 0x8805, 1, {0}, 0, 7, 0x4850
};
// GLOBAL: ROADRASH 0x00469168
MenuControl g_TrackPickerDisconnectControl = {
    0, MENU_SCREEN_MANO, 290, 426, 450, 214, 30,
    {3, 1, 4, 4, 0, 4, 0, 0}, 0x805, 1, {0}, (void *)CloseDialogSession, 296, 0x4850
};
// GLOBAL: ROADRASH 0x004691a0
MenuControl g_trackPickerControls[6] = {
    {0, 1,16,   0, 420, 213, 30, {4,2,1,1,1,5,0,0}, 0x4815, 1, {0}, (void *)OnCourseSelected, 1, 0x4850},
    {0, 2,17,   0, 450, 213, 30, {5,3,0,0,2,0,0,0}, 0x4815, 1, {0}, (void *)OnCourseSelected, 1, 0x4850},
    {0, 3,18, 213, 420, 213, 30, {0,4,3,3,3,1,0,0}, 0x4815, 1, {0}, (void *)OnCourseSelected, 1, 0x4850},
    {0, 4,19, 213, 450, 213, 30, {1,5,2,2,4,2,0,0}, 0x4815, 1, {0}, (void *)OnCourseSelected, 1, 0x4850},
    {0, 5,20, 426, 420, 214, 30, {2,0,5,5,5,3,0,0}, 0x4815, 1, {0}, (void *)OnCourseSelected, 1, 0x4850},
    {0}
};
// The character, street, showroom, Schmooze, single-control and result-screen
// images follow below, then the shared screen descriptor table.

// The lobby and quick-chat controls remain in SESSION.C.
// The graphics table at 0x004744a8 is in RESTROOM.C, including its popup callbacks.

#include "SAVEGAME.H"

// Original front-end control records, including every callback and disabled spacer.
// GLOBAL: ROADRASH 0x004692f0
MenuControl g_characterPickerControls[9] = {
    {0, 1, 32, 0, 402, 213, 24, {6,3,2,1,1,7,0,0}, 0x5, 1, {0}, (void *)OnSelectRosterRacer, 160, 0x4852},
    {0, 2, 33, 0, 426, 213, 24, {7,4,0,2,2,0,0,0}, 0x5, 1, {0}, (void *)OnSelectRosterRacer, 161, 0x4852},
    {0, 3, 34, 0, 450, 213, 30, {5,5,1,0,3,1,0,0}, 0x5, 1, {0}, (void *)OnSelectRosterRacer, 162, 0x4852},
    {0, 4, 35, 213, 402, 213, 24, {0,6,5,4,4,2,0,0}, 0x5, 1, {0}, (void *)OnSelectRosterRacer, 163, 0x4852},
    {0, 5, 36, 213, 426, 213, 24, {1,7,3,5,5,3,0,0}, 0x5, 1, {0}, (void *)OnSelectRosterRacer, 164, 0x4850},
    {0, 6, 37, 213, 450, 213, 30, {2,2,4,3,6,4,0,0}, 0x5, 1, {0}, (void *)OnSelectRosterRacer, 165, 0x4850},
    {0, 7, 38, 426, 402, 214, 24, {3,0,7,7,7,5,0,0}, 0x5, 1, {0}, (void *)OnSelectRosterRacer, 166, 0x4850},
    {0, 8, 39, 426, 426, 214, 24, {4,1,6,6,0,6,0,0}, 0x5, 1, {0}, (void *)OnSelectRosterRacer, 167, 0x4850},
    {0, 0, 0, 426, 450, 214, 30, {0,0,0,0,0,0,0,0}, 0x8010, 0, {0}, (void *)OnRosterSpacerControl, 0, 0x0},
};

// GLOBAL: ROADRASH 0x004694e8
MenuControl g_streetControls[3] = {
    {0, MENU_SCREEN_KLUB, 48, 0, 420, 213, 60, {2,1,0,0,1,2,0,0}, 0x805, 1, {0}, 0, 49, 0x4850},
    {0, MENU_SCREEN_OLLEYS, 50, 213, 420, 213, 60, {0,2,1,1,2,0,0,0}, 0x805, 1, {0}, 0, 51, 0x4850},
    {0, 6, 8, 426, 420, 214, 60, {1,0,2,2,0,1,0,0}, 0x805, 1, {0}, (void *)RestroomGoHome, 9, 0x4850},
};

// GLOBAL: ROADRASH 0x00469590
MenuControl g_klubControls[7] = {
    {0, MENU_SCREEN_SCHMOOZE, 52, 80, 420, 200, 30, {1,1,2,2,1,3,0,0}, 0x805, 1, {0}, (void *)OnKlubSchmooze, 53, 0x4850},
    {0, MENU_SCREEN_RESTROOM, 6, 360, 420, 200, 30, {0,0,3,3,2,0,0,0}, 0x805, 1, {0}, 0, 7, 0x4850},
    {0, MENU_SCREEN_BULLETIN, 54, 80, 450, 200, 30, {3,3,0,0,3,1,0,0}, 0x805, 1, {0}, 0, 55, 0x4850},
    {0, MENU_SCREEN_STREET, 56, 360, 450, 200, 30, {2,2,1,1,0,2,0,0}, 0x8805, 1, {0}, 0, 57, 0x4850},
    {0, 0, 0, 0, 420, 80, 60, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, 0, 0, 0x0},
    {0, 0, 0, 280, 420, 80, 60, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, 0, 0, 0x0},
    {0, 0, 0, 560, 420, 80, 60, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, 0, 0, 0x0},
};

// GLOBAL: ROADRASH 0x00469718
MenuControl g_olleysControls[7] = {
    {0, MENU_SCREEN_RAT, 58, 80, 420, 200, 30, {1,1,2,2,1,3,0,0}, 0x5, 1, {0}, 0, 59, 0x4850},
    {0, MENU_SCREEN_SUPER, 62, 360, 420, 200, 30, {0,0,3,3,2,0,0,0}, 0x5, 1, {0}, 0, 63, 0x4850},
    {0, MENU_SCREEN_SPORT, 60, 80, 450, 200, 30, {3,3,0,0,3,1,0,0}, 0x5, 1, {0}, 0, 61, 0x4850},
    {0, MENU_SCREEN_STREET, 56, 360, 450, 200, 30, {2,2,1,1,0,2,0,0}, 0x8005, 1, {0}, 0, 57, 0x4850},
    {0, 0, 0, 0, 420, 80, 60, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, 0, 0, 0x0},
    {0, 0, 0, 280, 420, 80, 60, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, 0, 0, 0x0},
    {0, 0, 0, 560, 420, 80, 60, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, 0, 0, 0x0},
};

// GLOBAL: ROADRASH 0x004698a0
MenuControl g_ratShowroomControls[6] = {
    {0, MENU_SCREEN_BIKE, 96, 0, 420, 213, 30, {2,1,3,3,1,5,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 128, 0x4852},
    {0, MENU_SCREEN_BIKE, 98, 213, 420, 213, 30, {0,2,4,4,2,0,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 130, 0x4852},
    {0, MENU_SCREEN_BIKE, 100, 426, 420, 214, 30, {1,0,5,5,3,1,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 132, 0x4852},
    {0, MENU_SCREEN_BIKE, 97, 0, 450, 213, 30, {5,4,0,0,4,2,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 129, 0x4850},
    {0, MENU_SCREEN_BIKE, 99, 213, 450, 213, 30, {3,5,1,1,5,3,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 131, 0x4850},
    {0, MENU_SCREEN_OLLEYS, 90, 426, 450, 214, 30, {4,3,2,2,0,4,0,0}, 0x8102, 1, {0}, 0, 0, 0x4850},
};

// GLOBAL: ROADRASH 0x004699f0
MenuControl g_sportShowroomControls[6] = {
    {0, MENU_SCREEN_BIKE, 101, 0, 420, 213, 30, {2,1,3,3,1,5,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 133, 0x4850},
    {0, MENU_SCREEN_BIKE, 102, 213, 420, 213, 30, {0,2,4,4,2,0,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 134, 0x4852},
    {0, MENU_SCREEN_BIKE, 103, 426, 420, 214, 30, {1,0,5,5,3,1,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 135, 0x4852},
    {0, MENU_SCREEN_BIKE, 104, 0, 450, 213, 30, {5,4,0,0,4,2,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 136, 0x4852},
    {0, MENU_SCREEN_BIKE, 105, 213, 450, 213, 30, {3,5,1,1,5,3,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 137, 0x4850},
    {0, MENU_SCREEN_OLLEYS, 90, 426, 450, 214, 30, {4,3,2,2,0,4,0,0}, 0x8102, 1, {0}, 0, 0, 0x4850},
};

// GLOBAL: ROADRASH 0x00469b40
MenuControl g_superShowroomControls[6] = {
    {0, MENU_SCREEN_BIKE, 106, 0, 420, 213, 30, {2,1,3,3,1,5,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 138, 0x4852},
    {0, MENU_SCREEN_BIKE, 107, 213, 420, 213, 30, {0,2,4,4,2,0,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 139, 0x4852},
    {0, MENU_SCREEN_BIKE, 108, 426, 420, 214, 30, {1,0,5,5,3,1,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 140, 0x4850},
    {0, MENU_SCREEN_BIKE, 109, 0, 450, 213, 30, {5,4,0,0,4,2,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 141, 0x4850},
    {0, MENU_SCREEN_BIKE, 110, 213, 450, 213, 30, {3,5,1,1,5,3,0,0}, 0x2112, 1, {0}, (void *)OnShowroomBikeSelected, 142, 0x4852},
    {0, MENU_SCREEN_OLLEYS, 90, 426, 450, 214, 30, {4,3,2,2,0,4,0,0}, 0x8102, 1, {0}, 0, 0, 0x4850},
};

// GLOBAL: ROADRASH 0x00469c90
MenuControl g_bikeShowcaseControls[7] = {
    {0, MENU_SCREEN_OLLEYS, 217, 80, 450, 200, 30, {1,1,0,0,1,1,0,0}, 0x184, 1, {0}, (void *)OnBuyBike, 1, 0x4852},
    {0, MENU_SCREEN_OLLEYS, 218, 360, 450, 200, 30, {0,0,1,1,0,0,0,0}, 0x8184, 1, {0}, (void *)OnLeaveBikeShowcase, 1, 0x4852},
    {0, 0, 0, 80, 420, 200, 30, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, 0, 0, 0x0},
    {0, 0, 0, 360, 420, 200, 30, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, 0, 0, 0x0},
    {0, 0, 0, 0, 420, 80, 60, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, 0, 0, 0x0},
    {0, 0, 0, 280, 420, 80, 60, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, 0, 0, 0x0},
    {0, 0, 0, 560, 420, 80, 60, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, 0, 0, 0x0},
};

// GLOBAL: ROADRASH 0x00469e18
MenuControl g_schmoozeControls[2] = {
    {0, MENU_SCREEN_KLUB, 0, 0, 410, 640, 70, {0,0,0,0,0,0,0,0}, 0x24, 1, {0}, (void *)OnKlubSchmooze, 0, 0x4850},
    {0, MENU_SCREEN_KLUB, 0, 0, 0, 0, 0, {0,0,0,0,0,0,0,0}, 0x8020, 1, {0}, (void *)OnChatLeave, 0, 0x0},
};



DWORD __fastcall CloseSplashScreen(MenuControl *pControl);
DWORD __fastcall PrepareResultsScreen(MenuControl *pControl);
DWORD __fastcall AcknowledgeRaceResult(MenuControl *pControl);
DWORD __fastcall AdvanceLevelOrGetModeScreen(MenuControl *pControl);

// Single-control screens: splash, loading, the four race outcomes and the result message.
// Retail keeps them after the Schmooze controls and before the results controls.
// GLOBAL: ROADRASH 0x00469e88
MenuControl g_SplashControl = {
    0, 0, 0, 0, 0, 0, 0, {0}, 0x8020, 1, {0}, (void *)CloseSplashScreen, 0, 0
};
// GLOBAL: ROADRASH 0x00469ec0
MenuControl g_LoadingControl = {
    0, 0, 207, 0, 410, 640, 70, {0}, 0, 1, {0}, 0, 0, 0x4850
};
// GLOBAL: ROADRASH 0x00469ef8
MenuControl g_WreckResultControl = {
    0, MENU_SCREEN_RESULT_MESSAGE, 192, 0, 410, 640, 70, {0}, 0x8000, 1, {0}, (void *)AcknowledgeRaceResult, 0, 0x4850
};
// GLOBAL: ROADRASH 0x00469f30
MenuControl g_BustResultControl = {
    0, MENU_SCREEN_RESULT_MESSAGE, 195, 0, 410, 640, 70, {0}, 0x8000, 1, {0}, (void *)AcknowledgeRaceResult, 0, 0x4850
};
// GLOBAL: ROADRASH 0x00469f68
MenuControl g_WinResultControl = {
    0, MENU_SCREEN_RESULTS, 1, 0, 410, 640, 70, {0}, 0x8000, 1, {0}, (void *)PrepareResultsScreen, 0, 0x4850
};
// GLOBAL: ROADRASH 0x00469fa0
MenuControl g_LoseResultControl = {
    0, MENU_SCREEN_RESULTS, 199, 0, 410, 640, 70, {0}, 0x8000, 1, {0}, (void *)PrepareResultsScreen, 0, 0x4850
};
// GLOBAL: ROADRASH 0x00469fd8
MenuControl g_ResultMessageControl = {
    0, 0, 1, 0, 410, 640, 70, {0}, 0x8000, 1, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0x4850
};

#include "RESULT.H"


// Results controls @ 0x0046a010..0x0046a38f: fifteen standings rows followed
// by the level-progression control. AddRaceResult @ 0x00420e30 indexes the
// 0x38-byte rows, and every callback is AdvanceLevelOrGetModeScreen @ 0x0041f6d0.
// The screen descriptors follow this table in the same initialized allocation.
// GLOBAL: ROADRASH 0x0046a010
MenuControl g_resultsControls[16] = {
    {0, 0, 160, 0, 112, 640, 24, {0,0,0,0,1,0,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 161, 0, 135, 640, 24, {1,1,1,1,2,1,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 162, 0, 158, 640, 24, {2,2,2,2,3,2,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 163, 0, 181, 640, 24, {3,3,3,3,4,3,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 164, 0, 204, 640, 24, {4,4,4,4,5,4,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 165, 0, 227, 640, 24, {5,5,5,5,6,5,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 166, 0, 250, 640, 24, {6,6,6,6,7,6,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 167, 0, 273, 640, 24, {7,7,7,7,8,7,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 168, 0, 296, 640, 24, {8,8,8,8,9,8,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 169, 0, 319, 640, 24, {9,9,9,9,10,9,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 170, 0, 342, 640, 24, {10,10,10,10,11,10,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 171, 0, 365, 640, 24, {11,11,11,11,12,11,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 172, 0, 388, 640, 24, {12,12,12,12,13,12,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 173, 0, 411, 640, 24, {13,13,13,13,14,13,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 174, 0, 434, 640, 24, {14,14,14,14,0,14,0,0}, 0, 0, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0},
    {0, 0, 200, 0, 410, 640, 70, {0}, 0x8000, 1, {0}, (void *)AdvanceLevelOrGetModeScreen, 0, 0x4850}
};


extern MenuControl g_inputControls[22], g_restroomControls[RESTROOM_CONTROL_COUNT], g_jukeboxControls[9];
extern MenuControl g_resultsControls[16], g_graphicsControls[8];

// Retail keeps the screen table after the results controls, directly before the current-screen id.
// Row zero holds the live message id/flags. Rows 1..6 have no controls and exit
// the front-end loop. Six dynamic counts are filled by RashRootWndProc at creation.
// GLOBAL: ROADRASH 0x0046a390
MenuScreenState g_aMenuScreens[MENU_SCREEN_COUNT] = {
    {0}, {0}, {0}, {0}, {0}, {0}, {0},
    {1, &g_SplashControl, 0, 0, 0},
    {1, &g_LoadingControl, 206, 0x4851, 0},
    {4, g_mainMenuControls, 70, 0x4850, 0},
    {6, g_trackPickerControls, 0, 0, 0},
    {0, g_manoControls, 13, 0x4850, 0},
    {6, g_trackPickerControls, 0, 0, 0},
    {0, g_quickChatControls, 220, 0x4850, 0},
    {9, g_characterPickerControls, 0, 0, 0},
    {3, g_streetControls, 0, 0, 0},
    {0, g_restroomControls, 6, 0x4850, 0},
    {0, g_jukeboxControls, 80, 0x4850, 0},
    {0, g_inputControls, 84, 0x4850, 0},
    {0, g_graphicsControls, 394, 0x4850, 0},
    {7, g_olleysControls, 0, 0, 0},
    {6, g_ratShowroomControls, 0, 0, 0},
    {6, g_sportShowroomControls, 0, 0, 0},
    {6, g_superShowroomControls, 0, 0, 0},
    {7, g_bikeShowcaseControls, 0, 0, 0},
    {7, g_klubControls, 0, 0, 0},
    {2, g_schmoozeControls, 0, 0, 0},
    {6, g_trackPickerControls, 0, 0, 0},
    {1, &g_WreckResultControl, 176, 0x4851, 0},
    {1, &g_BustResultControl, 177, 0x4851, 0},
    {1, &g_WinResultControl, 178, 0x4851, 0},
    {1, &g_LoseResultControl, 179, 0x4851, 0},
    {1, g_resultsControls + 15, 180, 0x4851, 0},
    {1, &g_ResultMessageControl, 0, 0, 0},
    {15, g_resultsControls, 183, 0x4850, 0},
    {1, &g_SplashControl, 0, 0, 0}
};


// Current-screen storage is defined below; the cursor-depth byte remains
// in GAMEFREE.C.


// PushDialogCursor @ 0x0041f490 -- __cdecl; only the outermost push shows it.
// FUNCTION: ROADRASH 0x0041f490
void PushDialogCursor(void)
{
    if (!g_nDialogCursorDepth) {
        if (g_dwMainWindow) {
            ReleaseJoystick(0);
        }
        ShowCursor(1);
    }
    ++g_nDialogCursorDepth;
}

// PopDialogCursor @ 0x0041f4c0 -- __cdecl; depth is a byte, not a dword counter.
// FUNCTION: ROADRASH 0x0041f4c0
void PopDialogCursor(void)
{
    if (g_nDialogCursorDepth && !--g_nDialogCursorDepth) {
        ShowCursor(0);
        if (g_dwMainWindow) {
            CaptureJoystick(g_dwMainWindow, 0);
        }
    }
}


enum { SAVE_RETURN_HOME = 6 };

// RestroomGoHome @ 0x0041f4f0 -- __fastcall(ECX = unused menu control), screen in EAX.
// Network confirmation closes the session only for IDOK; unexpected dialog results
// still return home. Outside network play, cancellation stays on the current screen.
// This earlier callback follows the cursor helpers; RESTROOM's file UI starts at 0x004450e0.
// FUNCTION: ROADRASH 0x0041f4f0
DWORD __fastcall RestroomGoHome(MenuControl *pControl)
{
    DWORD dwScreen = SAVE_RETURN_HOME;
    int nChoice;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        PushDialogCursor();
        nChoice = MessageBox(g_dwMainWindow, g_pLocaleStrings[255], g_pLocaleStrings[8], MB_OKCANCEL | MB_ICONQUESTION);
        switch (nChoice) {
        case IDOK: CloseDialogSession(0); break;
        case IDCANCEL: dwScreen = 0; break;
        }
        PopDialogCursor();
    } else if (!ConfirmSaveBeforeLeaving()) dwScreen = 0;
    return dwScreen;
}

// The current-screen word and text parameters follow the screen descriptors in
// the initialized image; in source they follow the cursor and exit callbacks.
// Native alignment supplies the four-byte gap before DRAWTEXTPARAMS.
// GLOBAL: ROADRASH 0x0046a660
int g_dwCurrentScreen = 0;
// GLOBAL: ROADRASH 0x0046a668
DRAWTEXTPARAMS g_DialogTextParams = { 20, 4, 0, 0, 0 };


// Retail keeps these front-end tables and flags after the screen/text-parameter image.
// Original data order: the row before the first standings row folds into the
// lines table, and the empty-time string follows the rows at their 8-byte boundary.
// GLOBAL: ROADRASH 0x0046a680
DWORD g_aSchmoozeDrawFlags[24] = {
    18514, 18514, 18514,
    18512, 18514, 18514,
    18514, 18514, 18512,
    18514, 18514, 18514,
    18514, 18512, 18514,
    18512, 18512, 18514,
    18512, 18512, 18514,
    18514, 18512, 18514,
};
// GLOBAL: ROADRASH 0x0046a6e0
WORD g_aSchmoozeLines[560] = {
    506, 508, 510, 507, 509, 511, 512, 513, 514, 515, 516, 517, 5, 4,
    518, 520, 522, 519, 521, 523, 524, 525, 526, 527, 528, 529, 4, 1,
    530, 532, 534, 531, 533, 535, 536, 537, 538, 539, 540, 541, 7, 2,
    542, 544, 546, 543, 545, 547, 548, 549, 550, 551, 552, 553, 2, 3,
    554, 556, 558, 555, 557, 559, 560, 561, 562, 563, 564, 565, 1, 6,
    566, 568, 570, 567, 569, 571, 572, 573, 574, 577, 576, 575, 8, 7,
    578, 580, 582, 579, 581, 583, 584, 585, 586, 587, 588, 589, 6, 8,
    590, 592, 594, 591, 593, 595, 596, 597, 598, 599, 600, 601, 3, 5,
    602, 604, 606, 603, 605, 607, 608, 609, 610, 611, 612, 613, 5, 4,
    614, 616, 618, 615, 617, 619, 620, 621, 622, 623, 624, 625, 4, 1,
    626, 628, 630, 627, 629, 631, 632, 633, 634, 635, 636, 637, 7, 2,
    642, 640, 638, 643, 641, 639, 644, 645, 646, 647, 648, 649, 2, 3,
    650, 652, 654, 651, 653, 655, 656, 657, 658, 659, 660, 661, 1, 6,
    662, 664, 666, 663, 665, 667, 668, 669, 670, 671, 672, 673, 8, 7,
    674, 676, 678, 675, 677, 679, 680, 681, 682, 683, 684, 685, 6, 8,
    686, 688, 690, 687, 689, 691, 692, 693, 694, 695, 696, 697, 3, 5,
    698, 700, 702, 699, 701, 703, 704, 705, 706, 707, 708, 709, 5, 4,
    710, 712, 714, 711, 713, 715, 716, 717, 718, 719, 720, 721, 4, 1,
    722, 724, 726, 723, 725, 727, 728, 729, 730, 731, 732, 733, 7, 2,
    734, 736, 738, 735, 737, 739, 740, 741, 742, 743, 744, 745, 2, 3,
    746, 748, 750, 747, 749, 751, 752, 753, 754, 755, 756, 757, 1, 6,
    758, 760, 762, 759, 761, 763, 764, 765, 766, 767, 768, 769, 8, 7,
    770, 772, 774, 771, 773, 775, 776, 777, 778, 779, 780, 781, 6, 8,
    782, 784, 786, 783, 785, 787, 788, 789, 790, 791, 792, 793, 3, 5,
    794, 796, 798, 795, 797, 799, 800, 801, 802, 803, 804, 805, 5, 4,
    806, 808, 810, 807, 809, 811, 812, 813, 814, 815, 816, 817, 4, 1,
    818, 820, 822, 819, 821, 823, 824, 825, 826, 827, 828, 829, 7, 2,
    830, 832, 834, 831, 833, 835, 836, 837, 838, 839, 840, 841, 2, 3,
    842, 844, 846, 843, 845, 847, 848, 849, 850, 851, 852, 853, 1, 6,
    854, 856, 858, 855, 857, 859, 860, 861, 862, 863, 864, 865, 8, 7,
    866, 868, 870, 867, 869, 871, 872, 873, 874, 875, 876, 877, 6, 8,
    878, 880, 882, 879, 881, 883, 884, 885, 886, 887, 888, 889, 3, 5,
    890, 892, 894, 891, 893, 895, 896, 897, 898, 899, 900, 901, 5, 4,
    902, 904, 906, 903, 905, 907, 908, 909, 910, 911, 912, 913, 4, 1,
    914, 916, 918, 915, 917, 919, 920, 921, 922, 923, 924, 925, 7, 2,
    926, 928, 930, 927, 929, 931, 932, 933, 934, 935, 936, 937, 2, 3,
    938, 940, 942, 939, 941, 943, 944, 945, 946, 947, 948, 949, 1, 6,
    950, 952, 954, 951, 953, 955, 956, 957, 958, 959, 960, 961, 8, 7,
    962, 964, 966, 963, 965, 967, 968, 969, 970, 971, 972, 973, 6, 8,
    974, 976, 978, 975, 977, 979, 980, 981, 982, 983, 984, 985, 3, 5,
};
// GLOBAL: ROADRASH 0x0046ab40
DWORD g_dwChatCount = 0;
// GLOBAL: ROADRASH 0x0046ab44
BYTE g_abSchmoozeAttitudeIndex[4] = {
    0x01, 0x00, 0x01, 0x02,
};
// GLOBAL: ROADRASH 0x0046ab48
RaceResult g_aRaceResults[RESULT_ROWS] = {
    {1000}, {750}, {500}, {400}, {300}, {250}, {200}, {160},
    {130}, {100}, {70}, {50}, {30}, {20}, {10}
};
// GLOBAL: ROADRASH 0x0046afc0
char g_szEmptyTimeText[] = "------------";
// GLOBAL: ROADRASH 0x0046afd0
HWND g_hSpaceDownButton = 0;
// GLOBAL: ROADRASH 0x0046afd4
HWND g_hReturnDownButton = 0;
// GLOBAL: ROADRASH 0x0046afd8
HWND g_hEscapeDownButton = 0;
// GLOBAL: ROADRASH 0x0046afdc
signed char g_bOpponentListScroll = 0;
// GLOBAL: ROADRASH 0x0046afe0
BYTE g_bReshowDialogOnPaint = 0;
// GLOBAL: ROADRASH 0x0046afe4
int g_nMenuJoyRepeatX = 0;
// GLOBAL: ROADRASH 0x0046afe8
int g_nMenuJoyRepeatY = 0;
// GLOBAL: ROADRASH 0x0046afec
BYTE g_bAttractRaceTurn = 0;
// GLOBAL: ROADRASH 0x0046aff0
int g_nAttractCourse = 0;
// GLOBAL: ROADRASH 0x0046aff4
char *g_pChatCursor = 0;
// GLOBAL: ROADRASH 0x0046aff8
BYTE g_bChatEntryActive = 0;
// GLOBAL: ROADRASH 0x0046affc
BYTE g_bChatEscapeConsumed = 0;
// GLOBAL: ROADRASH 0x0046b000
RECT g_SplashClipRect = {0, 0, 640, 480};
// GLOBAL: ROADRASH 0x0046b010
DRAWTEXTPARAMS g_SplashTextParams = {20, 35, 40, 0, 0};

#include <stdio.h>
#include "RACEINIT.H"

extern BYTE g_bUnsavedChanges;
#include "RACESELECT.H"
extern char g_szDebugMsgBuffer[80];
extern int g_dwPendingNextScreen;
char __fastcall CharacterToRacerIndex(char nCharacter);
void ResetCharacterCareer(void);

// OnRosterSpacerControl @ 0x0041f570 -- __fastcall(ECX = character-screen exit control).
// The destination is reloaded after changing mode or closing the network session.
// FUNCTION: ROADRASH 0x0041f570
DWORD __fastcall OnRosterSpacerControl(MenuControl *pControl)
{
    if (pControl->nNextScreen == MENU_SCREEN_MAIN) {
        SetGameMode(0);
        return pControl->nNextScreen;
    }
    if (pControl->nNextScreen == MENU_SCREEN_MANO) CloseDialogSession(0);
    return pControl->nNextScreen;
}

// OnSelectRosterRacer @ 0x0041f5a0 -- __fastcall(ECX = character row).
// ResetCharacterCareer resets a Big Game career; the network path republishes
// the selected character only after the complete local selection has committed.
// FUNCTION: ROADRASH 0x0041f5a0
DWORD __fastcall OnSelectRosterRacer(MenuControl *pControl)
{
    g_abLocalPlayer[PLAYER_CHARACTER] = (BYTE)pControl->nNextScreen;
    g_bSelectedRacerIndex = CharacterToRacerIndex(g_abLocalPlayer[PLAYER_CHARACTER]);
    sprintf(g_szDebugMsgBuffer, "ego %d/%d\n", g_abLocalPlayer[PLAYER_CHARACTER], (int)g_bSelectedRacerIndex);
    OutputDebugString(g_szDebugMsgBuffer);
    ResetCharacterCareer();
    if (g_dwGameMode == GAME_MODE_BIG_GAME) {
        SetGameMode(GAME_MODE_BIG_GAME);
        g_bUnsavedChanges = 1;
        return g_dwPendingNextScreen;
    }
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) CreateRiderDataPacket(0, g_abLocalPlayer[PLAYER_CLIENT]);
    return g_dwPendingNextScreen;
}

extern BYTE g_abBikeTypeTable[RACER_SLOT_COUNT * LEVEL_COUNT];
void InitializeRacerSpecs(void);

// ResetCharacterCareer @ 0x0041f630 -- __cdecl; Big Game restarts the career, then the bike is re-derived and opponent specs rebuilt.
// FUNCTION: ROADRASH 0x0041f630
void ResetCharacterCareer(void)
{
    if (g_dwGameMode == GAME_MODE_BIG_GAME) {
        g_abLocalPlayer[PLAYER_LEVEL] = 0;
        g_abLocalPlayer[PLAYER_COURSES_WON] = 0;
        *(DWORD *)&g_abLocalPlayer[PLAYER_CASH] = g_awStartingCash[g_abLocalPlayer[PLAYER_CHARACTER]];
    }
    g_abLocalPlayer[PLAYER_BIKE] = g_abBikeTypeTable[g_bSelectedRacerIndex * LEVEL_COUNT + g_abLocalPlayer[PLAYER_LEVEL]];
    sprintf(g_szDebugMsgBuffer, "level %d bike %d\n", g_abLocalPlayer[PLAYER_LEVEL], g_abLocalPlayer[PLAYER_BIKE]);
    OutputDebugStringA(g_szDebugMsgBuffer);
    InitializeRacerSpecs();
}

// StagePendingScreen @ 0x0041f6b0 -- __fastcall(ECX = selector, EDX = next screen).
// Only selectors 14 and 26 write state. In particular SwitchScreen's selector
// 16 is a no-op; the second destination is the first Schmooze control's field.
// FUNCTION: ROADRASH 0x0041f6b0
void __fastcall StagePendingScreen(int nSelector, int nScreen)
{
    switch (nSelector) {
    case MENU_SCREEN_CHARACTERS:
        g_dwPendingNextScreen = nScreen;
        break;
    case MENU_SCREEN_SCHMOOZE:
        g_schmoozeControls[0].nNextScreen = nScreen;
        break;
    }
}


// AdvanceLevelOrGetModeScreen @ 0x0041f6d0 -- __fastcall(ECX = optional control).
// A completed five-track mask is consumed before mode dispatch, including at
// the final level. Unrecognized modes pass through as the next screen value.
// FUNCTION: ROADRASH 0x0041f6d0
DWORD __fastcall AdvanceLevelOrGetModeScreen(MenuControl *pControl)
{
    if (!pControl) return 0;
    if (g_abLocalPlayer[PLAYER_COURSES_WON] == ALL_COURSES_WON) {
        g_bUnsavedChanges = 1;
        g_abLocalPlayer[PLAYER_COURSES_WON] = 0;
        if (g_abLocalPlayer[PLAYER_LEVEL] == LAST_LEVEL) return rr95_achievements_game_beaten(MENU_SCREEN_END_CREDITS);
        ++g_abLocalPlayer[PLAYER_LEVEL];
        return MENU_SCREEN_LEVEL;
    }
    switch (g_dwGameMode) {
    case 0: return MENU_SCREEN_MAIN;
    case GAME_MODE_THRASH: return MENU_SCREEN_TRACKS;
    case GAME_MODE_BIG_GAME: return g_abLocalPlayer[PLAYER_CHARACTER] ? MENU_SCREEN_STREET : MENU_SCREEN_CHARACTERS;
    case GAME_MODE_NETWORK:
        InitializeDialogState(pControl);
        return MENU_SCREEN_MANO;
    }
    return g_dwGameMode;
}

#include "UIRENDER.H"

// The live id/flags are row zero of the descriptor table at 0x0046a390.
// SCREENSTATE.H aliases the fields instead of allocating shadow globals.

void __fastcall DrawDialogMessage(int nId, DWORD dwFlags);

// RefreshDialogMessage @ 0x0041f750 -- __cdecl; the binary tail-calls the message renderer.
// FUNCTION: ROADRASH 0x0041f750
void RefreshDialogMessage(void)
{
    DrawDialogMessage(g_dwActiveDialogId, g_dwDialogFlags);
}

extern HFONT g_hFontPopupMessageLarge;
extern HWND g_hPopupMessageWindow;
extern int g_nPopupMessageEraseSkips;

extern MenuControl g_abNetworkChatControls[2];

void __fastcall RecordDialogWidthForMode(int nScreen, int nWidth);
void __fastcall InvalidateWindowArea(HWND hWnd, LPDIRECTDRAWSURFACE pSource, const RECT *pRect);
void __fastcall SetScreenDirty(BYTE bFlags);

enum { MESSAGE_CENTER = 0x1, MESSAGE_RIGHT = 0x2, MESSAGE_FIXED = 0x4 };

// DrawDialogMessage @ 0x0041f770 -- __fastcall(ECX = string id, EDX = layout flags).
// Measurements use width/height in the RECT until MoveWindow, then switch to right/bottom coordinates.
// FUNCTION: ROADRASH 0x0041f770
void __fastcall DrawDialogMessage(int nId, DWORD dwFlags)
{
    int nWidth;
    int nLimit;
    char *pszText = rr95_display_menu_heading(nId);
    int nTextWidth = 0;
    HDC hDc;
    RECT rect;
    HGDIOBJ hOldFont;
    DWORD dwFixed;
    UINT nFormat;

    rr95_wide_menu_clear(); InvalidateWindowArea(g_hPopupMessageWindow, g_pBackBuffer, 0);
    if (pszText) {
        rect.left = 0;
        rect.top = 0;
        rect.right = 0;
        rect.bottom = 0;
        dwFixed = dwFlags & MESSAGE_FIXED;
        if (dwFixed) {
            MoveWindow(g_hPopupMessageWindow, 0, 0, 640, 300, 0);
            rect.right = 640;
            rect.bottom = 300;
            g_nPopupMessageEraseSkips = 2;
        } else {
            SIZE size;

            if (!IDirectDrawSurface_GetDC(g_pPrimarySurface, &hDc)) {
                hOldFont = SelectObject(hDc, g_hFontPopupMessageLarge);
                if (pszText == g_pLocaleStrings[376]) {
                    rect.right = 640;
                    rect.bottom = 480;
                    DrawTextEx(hDc, pszText, -1, &rect, 0x4c51, 0);
                    size.cx = rect.right;
                    rect.top = (480 - rect.bottom) / 2;
                } else {
                    GetTextExtentPoint32(hDc, pszText, strlen(pszText), &size);
                }
                if (dwFlags & MESSAGE_CENTER) {
                    rect.right = size.cx + 16;
                    rect.left = 320 - rect.right / 2;
                    if (!rect.bottom) {
                        rect.bottom = size.cy + 16;
                        rect.top = (480 - rect.bottom) * 3 / 4;
                    }
                } else if (dwFlags & MESSAGE_RIGHT) {
                    rect.right = size.cx > 267 ? size.cx + 49 : 316;
                    rect.top = 0;
                    rect.left = 640 - rect.right;
                    rect.bottom = size.cy + 42;
                } else {
                    rect.top = 0;
                    rect.left = 0;
                    rect.right = size.cx + 49;
                    rect.bottom = size.cy + 42;
                    if (g_abNetworkChatControls[0].hWnd) {
                        nWidth = rect.right;
                        nLimit = g_abNetworkChatControls[0].nX - 2;
                        if (nLimit < nWidth) rect.right = nLimit;
                    }
                }
                nTextWidth = rect.right; rect.right = rr95_options_shadow_width(g_dwCurrentScreen, nId, rect.right);
                if (nId == 6 && nTextWidth < 230) rect.right = 230;
                MoveWindow(g_hPopupMessageWindow, rect.left, rect.top, rect.right, rect.bottom, 0);
                RecordDialogWidthForMode(g_dwCurrentScreen, rect.right);
                SelectObject(hDc, hOldFont);
                IDirectDrawSurface_ReleaseDC(g_pPrimarySurface, hDc);
            }
            rect.right += rect.left;
            rect.bottom += rect.top;
        }
        rr95_wide_menu_message(g_hPopupMessageWindow, &rect, dwFlags); InvalidateWindowArea(0, g_pOverlaySurface, &rect);
        g_dwActiveDialogId = nId;
        g_dwDialogFlags = dwFlags;
        if (!IDirectDrawSurface_GetDC(g_pPrimarySurface, &hDc)) {
            HGDIOBJ hDrawFont = SelectObject(hDc, g_hFontPopupMessageLarge);
            SetBkMode(hDc, TRANSPARENT);
            if (dwFixed) nFormat = 0x29;
            else if (dwFlags & MESSAGE_CENTER) nFormat = nId == 376 ? 0x15 : 0x25;
            else if (dwFlags & MESSAGE_RIGHT) {
                rect.left += 16;
                rect.bottom -= 6;
                nFormat = 0x28;
            } else {
                rect.right = nTextWidth - 16;
                rect.bottom -= 6;
                nFormat = 0x802a;
            }
            SetTextColor(hDc, 0);
            DrawTextEx(hDc, pszText, -1, &rect, nFormat, 0);
            OffsetRect(&rect, -2, -2);
            SetTextColor(hDc, 0x3264ff);
            DrawTextEx(hDc, pszText, -1, &rect, nFormat, 0);
            SelectObject(hDc, hDrawFont);
            IDirectDrawSurface_ReleaseDC(g_pPrimarySurface, hDc);
        }
        rr95_wide_menu_clear(); SetScreenDirty(1);
    } else {
        MoveWindow(g_hPopupMessageWindow, 0, 0, 0, 0, 0);
    }
}


extern BYTE g_bDirtyScreenFlags;

enum { SCREEN_DIRTY_TRACKING = 8, SCREEN_OVERLAY_ONLY = 34 };

// SetScreenDirty @ 0x0041fb70 -- __fastcall(CL = dirty bits); only screen 8 records them.
// FUNCTION: ROADRASH 0x0041fb70
void __fastcall SetScreenDirty(BYTE bFlags)
{
    if (g_dwCurrentScreen == SCREEN_DIRTY_TRACKING) g_bDirtyScreenFlags |= bFlags;
}

// InvalidateWindowArea @ 0x0041fb90 -- __fastcall(ECX = window, EDX = source), optional explicit rectangle.
// FUNCTION: ROADRASH 0x0041fb90
void __fastcall InvalidateWindowArea(HWND hWnd, LPDIRECTDRAWSURFACE pSource, const RECT *pRect)
{
    if (pRect) g_DialogRedrawRegion.rects[0] = *pRect;
    else if (hWnd) GetWindowRect(hWnd, &g_DialogRedrawRegion.rects[0]);

    g_DialogRedrawRegion.header.nCount = 1;
    RenderDialogAreas(g_pPrimarySurface,
                      g_dwCurrentScreen == SCREEN_OVERLAY_ONLY ? g_pOverlaySurface : pSource);
    InvalidateRect(g_dwMainWindow, &g_DialogRedrawRegion.rects[0], 1);
}

// RenderDialogAreas @ 0x0041fc10 -- __fastcall(ECX = destination, EDX = source).
// FUNCTION: ROADRASH 0x0041fc10
void __fastcall RenderDialogAreas(LPDIRECTDRAWSURFACE pDestination, LPDIRECTDRAWSURFACE pSource)
{
    if (pDestination && pSource) {
        DWORD nIndex;
        RECT *pRect = g_DialogRedrawRegion.rects;

        ShowCursor(0);
        nIndex = 0;
        if (g_DialogRedrawRegion.header.nCount) do {
            RestoreLostSurface(pDestination);
            RestoreLostSurface(pSource);
            if (pRect->bottom > 480) pRect->bottom = 480;
            IDirectDrawSurface_BltFast(pDestination,
                pRect->left, pRect->top, pSource, pRect, DDBLTFAST_WAIT);
            ++nIndex;
            ++pRect;
        } while (nIndex < g_DialogRedrawRegion.header.nCount);
        ShowCursor(1);
    }
}

extern BYTE g_bHudPanelRestoreDue;
extern HWND g_dwHudWindow;
extern BYTE g_bTrackPanelRepaintPending;

extern HWND g_dwTrackNameWindow;
extern DWORD g_dwMainThreadId;

void __fastcall DrawControlHelpText(MenuControl *);

enum {
    CONTROL_MESSAGE_ID = 0x1, CONTROL_MESSAGE_HELP = 0x2, CONTROL_HELP_TEXT = 0x4,
    CONTROL_KEEP_HUD = 0x10, CONTROL_BACK = 0x20, CONTROL_DISABLED_LIGHT = 0x40,
    CONTROL_PRICE = 0x2000, CONTROL_REBIND = 0x10000, CONTROL_NETWORK = 0x20000,
    CONTROL_GRAY = 0x80000, CONTROL_TRACK_MASK = 0x20f00,
    CONTROL_WHITE_ID = 184, CONTROL_CHAT_ID = 239, CONTROL_INPUT_ID = 375
};

// RenderDialogItem @ 0x0041fc90 -- __fastcall(ECX = control, EDX = focused control).
// Worker calls are marshaled to the main thread before touching DirectDraw or windows.
// FUNCTION: ROADRASH 0x0041fc90
void __fastcall RenderDialogItem(MenuControl *pControl, MenuControl *pFocused)
{
    HDC hDc;
    char szPrice[32];
    COLORREF color;
    DWORD dwTrackFlags;

    if (GetCurrentThreadId() != g_dwMainThreadId) {
        PostMessage(g_dwMainWindow, WM_USER, (WPARAM)pControl, (LPARAM)pFocused);
        return;
    }
    if (!pControl) return; rr95_ps1_controls_divider(pControl); rr95_wide_menu_control(pControl);
    if (!(pControl->dwFlags & CONTROL_BACK)) {
        InvalidateWindowArea(pControl->hWnd, g_pOverlaySurface, 0);
    } else if (pControl->dwCtrlId) {
        InvalidateWindowArea(pControl->hWnd, g_pBackBuffer, 0);
    }
    if (!pControl->bEnabled) {
        color = pControl->dwFlags & CONTROL_DISABLED_LIGHT ? 0xf0ffde : 0xa0a0a0;
    } else if (pFocused != pControl && !(pControl->dwFlags & CONTROL_REBIND)) {
        if (pControl->dwFlags & CONTROL_NO_FOCUS) color = 0x3264ff;
        else color = pControl->dwFlags & CONTROL_GRAY ? 0xa0a0a0 : 0xf0ffde;
    } else {
        if (pControl->dwFlags & CONTROL_MESSAGE_ID) {
            DrawDialogMessage(pControl->dwCtrlId, pControl->dwDrawFlags);
        } else if (pControl->dwFlags & CONTROL_MESSAGE_HELP) {
            DrawDialogMessage(pControl->dwHelpId, pControl->dwDrawFlags);
        }
        if (pControl->dwFlags & CONTROL_PRICE) {
            sprintf(szPrice, g_pLocaleStrings[159], g_adwBikePrices[TranslateControlId(pControl->dwHelpId)]);
            DrawDialogText(g_dwHudWindow, szPrice, 0x4850, 0x2004);
            g_bHudPanelRestoreDue = 1;
        }
        if (pControl->dwFlags & CONTROL_HELP_TEXT) {
            DrawControlHelpText(pControl);
            g_bHudPanelRestoreDue = 1;
        } else if (g_bHudPanelRestoreDue && !(pControl->dwFlags & CONTROL_KEEP_HUD)) {
            InvalidateWindowArea(g_dwHudWindow, g_pBackBuffer, 0);
            g_bHudPanelRestoreDue = 0;
        }
        dwTrackFlags = pControl->dwFlags & CONTROL_TRACK_MASK;
        if (dwTrackFlags && (!(pControl->dwFlags & CONTROL_NETWORK) ||
                            (g_bIsNetworkHost | g_bHasJoinedNetwork))) {
            BuildStatusLineText(dwTrackFlags);
            g_bTrackPanelRepaintPending = 1;
        } else if (g_bTrackPanelRepaintPending) {
            InvalidateWindowArea(g_dwTrackNameWindow, g_pBackBuffer, 0);
            g_bTrackPanelRepaintPending = 0;
        }
        color = pControl->dwCtrlId == CONTROL_WHITE_ID ? 0xffffff : 0x80e1e1;
    }
    if (!IDirectDrawSurface_GetDC(g_pPrimarySurface, &hDc)) {
        DrawTextWithEffects(pControl->hWnd, hDc, color, rr95_display_menu_text(pControl->dwCtrlId));
        IDirectDrawSurface_ReleaseDC(g_pPrimarySurface, hDc);
    }
    rr95_wide_menu_clear(); switch (pControl->dwCtrlId) {
    case CONTROL_CHAT_ID: SetScreenDirty(8); break;
    case CONTROL_INPUT_ID: SetScreenDirty(4); break;
    default: SetScreenDirty(2); break;
    }
    if (pControl->bEnabled && (pControl->dwFlags & CONTROL_REBIND)) {
        PaintDialogWindow(g_dwMainWindow);
        RebindControls(pControl);
    }
}

// TranslateControlId @ 0x0041ff00 -- __fastcall(ECX = bike-name locale id), AL = bike type.
// FUNCTION: ROADRASH 0x0041ff00
BYTE __fastcall TranslateControlId(DWORD dwId)
{
    switch (dwId) {
    case 129: return 1;
    case 130: return 2;
    case 131: return 4;
    case 132: return 3;
    case 133: return 10;
    case 134: return 12;
    case 135: return 14;
    case 136: return 11;
    case 137: return 13;
    case 138: return 5;
    case 139: return 7;
    case 140: return 9;
    case 141: return 6;
    case 142: return 8;
    default: return 0;
    }
}

extern char g_szHotkeyPrefix[2];
extern HFONT g_pFontPrimary;
extern HFONT g_pFontItemBold;
extern HFONT g_pFontShadow;
extern HFONT g_pFontHeader;
extern HFONT g_pFontSmallArial;

void __fastcall DrawHotkeyText(HDC hDc, COLORREF color, char *pszText, RECT *pRect);

enum { SCREEN_TEXT_HEADER = 34 };

// DrawTextWithEffects @ 0x0041ff80 -- __fastcall(ECX = window, EDX = DC), stack color and text.
// Message and chat-log selection is pointer identity; embedded control bytes select symbol-font glyphs.
// nShadow is set after SelectObject in the message and chat-log branches: set
// first, its store is scheduled ahead of the font load. The named parameters
// on the DrawHotkeyText prototype above are load-bearing: without them the
// height comparison after DrawText compiles with its operands swapped.
// FUNCTION: ROADRASH 0x0041ff80
void __fastcall DrawTextWithEffects(HWND hWnd, HDC hDc, COLORREF color, char *pszText)
{
    int nHeight;
    char bHotkey;
    UINT nFormat;
    RECT rect;
    RECT measure;
    int nShadow;
    HGDIOBJ hOldFont;

    if (!pszText) return; rr95_wide_menu_control(rr95_display_menu_control(hWnd)); if (rr95_display_menu_draw_text(hWnd, hDc, color, pszText)) { rr95_wide_menu_clear(); return; }
    nShadow = 2;
    bHotkey = 0;
    GetWindowRect(hWnd, &rect); rr95_wide_menu_effects(hWnd, &rect);
    SetBkMode(hDc, TRANSPARENT);
    if (pszText == g_szDlgMessage) {
        color = 0xffc480;
        nFormat = 0x4852;
        SelectObject(hDc, g_pFontSmallArial);
        nShadow = 1;
        rect.left -= 24;
    } else if (pszText == g_szChatLog) {
        measure = rect;
        color = 0xffff;
        nFormat = 0x4850;
        SelectObject(hDc, g_pFontSmallArial);
        nShadow = 1;
        rect.left -= 18;
        nHeight = DrawText(hDc, pszText, strlen(pszText) - 1, &measure, 0x4c50);
        if (rect.bottom < nHeight) rect.top += rect.bottom - nHeight - 2;
    } else if (g_dwCurrentScreen == SCREEN_TEXT_HEADER) {
        nFormat = 0x4850;
        SelectObject(hDc, g_pFontHeader);
    } else if (!rect.left && rect.right == 640) {
        color = 0xf0ffde;
        nFormat = 0x4851;
        SelectObject(hDc, g_pFontPrimary);
    } else {
        nFormat = 0x4850;
        SelectObject(hDc, g_pFontItemBold);
        if (*pszText == g_szHotkeyPrefix[0]) {
            ++pszText;
            // STRING: ROADRASH 0x0046b048
            if (strpbrk(pszText, "\x01\x02\x03\x04")) bHotkey = 1;
        }
    }
    if (!*pszText) { rr95_wide_menu_clear(); return; }
    if (g_nDialogCursorDepth) nFormat &= ~DT_EXPANDTABS;
    else nFormat |= DT_TABSTOP;
    nFormat &= ~DT_PATH_ELLIPSIS;
    rect.left += 25;
    rect.top += 2;
    if (g_dwCurrentScreen != SCREEN_TEXT_HEADER && (color == 0x80e1e1 || color == 0xffffff)) {
        hOldFont = SelectObject(hDc, g_pFontShadow);
        SetTextColor(hDc, 0);
        // STRING: ROADRASH 0x0046b044
        TextOut(hDc, rect.left + nShadow - 22, rect.top + nShadow + 2, "\xe8", 1);
        SetTextColor(hDc, 0xffff);
        TextOut(hDc, rect.left - 22, rect.top + 2, "\xe8", 1);
        SelectObject(hDc, hOldFont);
    }
    if (bHotkey) {
        DrawHotkeyText(hDc, color, pszText, &rect); rr95_wide_menu_clear();
        return;
    }
    if (nShadow) {
        SetTextColor(hDc, 0);
        DrawTextEx(hDc, pszText, -1, &rect, nFormat, &g_DialogTextParams);
        OffsetRect(&rect, -nShadow, -nShadow);
    }
    SetTextColor(hDc, color);
    DrawTextEx(hDc, pszText, -1, &rect, nFormat, &g_DialogTextParams); rr95_wide_menu_clear();
}

// DrawHotkeyText @ 0x00420280 -- __fastcall(ECX = DC, EDX = color), stack text and mutable rectangle.
// Inline bytes 1..4 become Wingdings glyphs after subtracting 26, not keyboard-name strings.
// The DrawTextWithEffects prototype above is load-bearing: without a
// declaration ahead of this function the DC and the rectangle swap ESI/EDI.
// FUNCTION: ROADRASH 0x00420280
void __fastcall DrawHotkeyText(HDC hDc, COLORREF color, char *pszText, RECT *pRect)
{
    char cGlyph;
    char *pMarker;
    RECT measure;
    int nChars;

    while ((pMarker = strpbrk(pszText, "\x01\x02\x03\x04")) != 0) {
        measure = *pRect;
        cGlyph = *pMarker - 26;
        SelectObject(hDc, g_pFontItemBold);
        SetTextColor(hDc, 0);
        nChars = pMarker - pszText;
        DrawTextEx(hDc, pszText, nChars, pRect, 0x4850, &g_DialogTextParams);
        OffsetRect(pRect, -2, -2);
        SetTextColor(hDc, color);
        DrawTextEx(hDc, pszText, nChars, pRect, 0x4850, &g_DialogTextParams);
        OffsetRect(pRect, 2, 2);
        DrawTextEx(hDc, pszText, nChars, &measure, 0x4c50, &g_DialogTextParams);
        pRect->left += measure.right - measure.left;
        SelectObject(hDc, g_pFontShadow);
        measure = *pRect;
        measure.top += 4;
        SetTextColor(hDc, 0);
        DrawTextEx(hDc, &cGlyph, 1, &measure, 0x4850, &g_DialogTextParams);
        OffsetRect(&measure, -2, -2);
        SetTextColor(hDc, color);
        DrawTextEx(hDc, &cGlyph, 1, &measure, 0x4850, &g_DialogTextParams);
        pRect->left += 16;
        pszText = pMarker + 1;
    }
    if (*pszText) {
        SelectObject(hDc, g_pFontItemBold);
        SetTextColor(hDc, 0);
        DrawTextEx(hDc, pszText, -1, pRect, 0x4850, &g_DialogTextParams);
        OffsetRect(pRect, -2, -2);
        SetTextColor(hDc, color);
        DrawTextEx(hDc, pszText, -1, pRect, 0x4850, &g_DialogTextParams);
    }
}

extern HFONT g_hFontSchmoozeText;
extern HFONT g_hFontAltText;
extern int g_nDialogExtent;

// Macros rather than an enum: enum constants move DrawDialogText off retail's registers.
#define TEXT_ALT_FONT 0x80
#define TEXT_CENTER_MASK 0x900
#define TEXT_FIXED 0x1000
#define TEXT_PRICE 0x2000
#define TEXT_OVERLAY 0x8
// SCREENFLOW.H's screens; including that header moves DrawDialogText. Both names are
// undefined after it, so SCREENFLOW.H's enum can still follow.
#define MENU_SCREEN_MANO 11
#define MENU_SCREEN_SCHMOOZE 26

// DrawDialogText @ 0x00420470 -- __fastcall(ECX = window, EDX = text), stack format and flags.
// The fixed-layout test after GetDC reads the saved flag dwFixed, not rect.right.
// Centered text is placed after measuring, so that branch leaves nX and nY unset, as retail does.
// FUNCTION: ROADRASH 0x00420470
void __fastcall DrawDialogText(HWND hWnd, char *pszText, UINT nFormat, DWORD dwFlags)
{
    HDC hDc;
    RECT rect;
    DWORD dwFixed;
    UINT nMeasureFormat;
    int nX, nY;
    int nInset;

    if (g_nPopupMessageEraseSkips) --g_nPopupMessageEraseSkips;
    else if (hWnd == g_dwHudWindow ? g_bHudPanelRestoreDue : g_bTrackPanelRepaintPending) {
        InvalidateWindowArea(hWnd, g_pBackBuffer, 0);
    }
    if (hWnd == g_dwHudWindow && rr95_display_menu_draw_help(hWnd, nFormat)) return; nFormat &= ~RR95_CD_HELP_FORMAT; if (!pszText) return;
    rect.left = 0;
    rect.top = 0;
    rect.right = 0;
    rect.bottom = 0;
    dwFixed = dwFlags & TEXT_FIXED;
    if (dwFixed) {
        rect.top = 300;
        rect.right = 640;
        rect.bottom = 420;
    } else if (pszText) {
        if (dwFlags & TEXT_PRICE) {
            nX = 16;
            nY = 340;
            rect.right = 240;
            rect.bottom = 30;
            nMeasureFormat = 0x4c50;
        } else if (dwFlags & TEXT_CENTER_MASK) {
            rect.right = 640;
            rect.bottom = 30;
            nMeasureFormat = 0x4c70;
        } else {
            rect.bottom = 390;
            rect.right = 300;
            nY = hWnd == g_dwTrackNameWindow ? 380 : 122;
            nX = nFormat & 2 ? 316 : 8;
            nMeasureFormat = 0x4c50;
        }
        if (!IDirectDrawSurface_GetDC(g_pPrimarySurface, &hDc)) {
            if (g_dwCurrentScreen == MENU_SCREEN_SCHMOOZE) SelectObject(hDc, g_hFontSchmoozeText);
            else SelectObject(hDc, dwFlags & TEXT_ALT_FONT ? g_hFontAltText : g_pFontPrimary);
            DrawTextEx(hDc, pszText, -1, &rect, nMeasureFormat, 0);
            IDirectDrawSurface_ReleaseDC(g_pPrimarySurface, hDc); rr95_wide_menu_clear();
        }
        if (dwFlags & TEXT_CENTER_MASK) {
            rect.bottom -= 14;
            nX = (624 - rect.right) / 2;
            nY = g_dwCurrentScreen == MENU_SCREEN_MANO ? 364 : 380;
        }
        g_nDialogExtent = rect.right + 16;
        MoveWindow(hWnd, nX, nY, g_nDialogExtent, rr95_menu_help_shadow_height(hWnd, nY, rect.bottom + 16), 0);
        rect.left = nX;
        rect.top = nY;
        rect.right = g_nDialogExtent + nX;
        rect.bottom += nY + 16;
    }
    rr95_wide_menu_text(hWnd, &rect, nFormat, dwFlags); if (dwFlags & TEXT_OVERLAY) rr95_menu_help_shadow_draw(hWnd, &rect);
    if (!IDirectDrawSurface_GetDC(g_pPrimarySurface, &hDc)) {
        SetBkMode(hDc, TRANSPARENT);
        if (g_dwCurrentScreen == MENU_SCREEN_SCHMOOZE) SelectObject(hDc, g_hFontSchmoozeText);
        else SelectObject(hDc, dwFlags & TEXT_ALT_FONT ? g_hFontAltText : g_pFontPrimary);
        if (dwFixed) nFormat = 0x4851;
        else {
            nInset = dwFlags & TEXT_CENTER_MASK ? 0 : 8;
            rect.left += 10;
            rect.top += nInset + 2;
            rect.right -= 6;
            rect.bottom += 2 - nInset;
            if (nFormat == 0x4852 && !(dwFlags & TEXT_ALT_FONT)) nFormat = 0x4850;
            if (!nInset) nFormat |= DT_SINGLELINE;
        }
        SetTextColor(hDc, 0);
        DrawTextEx(hDc, pszText, -1, &rect, nFormat, 0);
        OffsetRect(&rect, -2, -2);
        SetTextColor(hDc, 0xf0ffde);
        DrawTextEx(hDc, pszText, -1, &rect, nFormat, 0);
        IDirectDrawSurface_ReleaseDC(g_pPrimarySurface, hDc); rr95_wide_menu_clear();
    }
}
#undef MENU_SCREEN_MANO
#undef MENU_SCREEN_SCHMOOZE

// The screen word and the text parameters are defined earlier in this file;
// INPUT.C supplies the hotkey WORD.
extern char g_szTrackDisplayBuf[128];
extern char g_szDynamicText[512]; // DIALFOCUS.C

extern int g_nSelectedMusicGroup, g_dwCurrentSongIndex;
extern char g_szSaveFilePath[MAX_PATH];
char IsMetricUnits(void);

enum {
    TRACK_DESCRIPTION = 0x4000, PLAYER_SUMMARY = 0x800, BIKE_SUMMARY = 0x100,
    MUSIC_SUMMARY = 0x400, SAVE_SUMMARY = 0x200
};

// DrawControlHelpText @ 0x00420810 -- __fastcall(ECX = control); draws its localized help text.
// Course descriptions format tenths of miles, or truncate length * 1.609 to tenths of kilometers.
// FUNCTION: ROADRASH 0x00420810
void __fastcall DrawControlHelpText(MenuControl *pControl)
{
    int nCourse;
    DWORD nLength;
    WORD wUnit;

    if (pControl->dwFlags & TRACK_DESCRIPTION) {
        nCourse = pControl->dwCtrlId - 16;
        nLength = g_adwTrackLengths[nCourse * LEVEL_COUNT + g_abLocalPlayer[PLAYER_LEVEL]];
        if (IsMetricUnits()) {
            nLength = (DWORD)(nLength * 1.609);
            wUnit = 28;
        } else {
            wUnit = 27;
        }
        sprintf(g_szDynamicText, g_pLocaleStrings[nCourse + 21],
                FormatFraction("%d%c%d", nLength, 10), g_pLocaleStrings[wUnit]);
    }
    DrawDialogText(g_dwHudWindow, rr95_display_menu_text(pControl->dwHelpId),
                   rr95_display_menu_help_format(pControl), pControl->dwFlags & ~0x900);
}

// BuildStatusLineText @ 0x004208d0 -- __fastcall(ECX = control flags); precedence is summary/bike/music/save.
// FUNCTION: ROADRASH 0x004208d0
void __fastcall BuildStatusLineText(DWORD dwFlags)
{
    char szSave[256];
    char *pszName;
    char *pszCurrency;
    char *pExtension;

    if (dwFlags & PLAYER_SUMMARY) {
        pszName = GetPlayerDisplayName();
        if (g_dwGameMode == GAME_MODE_BIG_GAME) {
            sprintf(g_szTrackDisplayBuf, "     %s     %s     %s%s  $%u     ", pszName,
                    g_pLocaleStrings[g_abLocalPlayer[PLAYER_LEVEL] + 91], g_pLocaleStrings[29],
                    g_pLocaleStrings[504], *(DWORD *)&g_abLocalPlayer[PLAYER_CASH]);
        } else {
            sprintf(g_szTrackDisplayBuf, "     %s              %s      ", pszName,
                    g_pLocaleStrings[g_abLocalPlayer[PLAYER_LEVEL] + 91]);
        }
    } else if (dwFlags & BIKE_SUMMARY) {
        pszCurrency = g_pLocaleStrings[504];
        sprintf(g_szTrackDisplayBuf, "  %s     %s%s%s%s $%u   %s%s %s  ", GetPlayerDisplayName(),
                g_pLocaleStrings[29], g_pLocaleStrings[505], g_pLocaleStrings[30],
                pszCurrency, (g_adwBikePrices[g_abLocalPlayer[PLAYER_BIKE]] >> 1) + *(DWORD *)&g_abLocalPlayer[PLAYER_CASH],
                g_pLocaleStrings[31], pszCurrency,
                g_pLocaleStrings[BikeTypeToModelNameId(g_abLocalPlayer[PLAYER_BIKE])]);
    } else if (dwFlags & MUSIC_SUMMARY) {
        sprintf(g_szTrackDisplayBuf, g_pLocaleStrings[11],
                g_pLocaleStrings[g_nSelectedMusicGroup + 225], g_pLocaleStrings[g_dwCurrentSongIndex + 241]);
    } else if (dwFlags & SAVE_SUMMARY) {
        strcpy(szSave, g_szSaveFilePath);
        pExtension = strrchr(szSave, '.');
        if (pExtension) *pExtension = 0;
        sprintf(g_szTrackDisplayBuf, g_pLocaleStrings[15], rr95_save_footer_name(g_szSaveFilePath));
    }
    DrawDialogText(g_dwTrackNameWindow, g_szTrackDisplayBuf, 0x4852, dwFlags | 0xc);
}

// BikeTypeToModelNameId @ 0x00420aa0 -- __fastcall(CL = bike type), EAX = model name locale id.
// FUNCTION: ROADRASH 0x00420aa0
int __fastcall BikeTypeToModelNameId(BYTE bType)
{
    switch (bType) {
    case 1: return 113;
    case 2: return 114;
    case 3: return 116;
    case 4: return 115;
    case 5: return 122;
    case 6: return 125;
    case 7: return 123;
    case 8: return 126;
    case 9: return 124;
    case 10: return 117;
    case 11: return 120;
    case 12: return 118;
    case 13: return 121;
    case 14: return 119;
    default: return 112;
    }
}




// OnKlubSchmooze @ 0x00420b50 -- __cdecl, no arguments.
// The destination in the first chat row distinguishes entry from continuation.
// FUNCTION: ROADRASH 0x00420b50
DWORD OnKlubSchmooze(void)
{
    if (g_schmoozeControls[0].nNextScreen == MENU_SCREEN_KLUB) {
        StagePendingScreen(MENU_SCREEN_SCHMOOZE, MENU_SCREEN_SCHMOOZE);
        g_dwChatCount = 0;
    } else {
        ++g_dwChatCount;
        if (g_dwChatCount == 4) return OnChatLeave();
    }
    return g_schmoozeControls[0].nNextScreen;
}

// OnChatLeave @ 0x00420b90 -- __cdecl, no arguments.
// FUNCTION: ROADRASH 0x00420b90
DWORD OnChatLeave(void)
{
    StagePendingScreen(MENU_SCREEN_SCHMOOZE, MENU_SCREEN_KLUB);
    return g_schmoozeControls[0].nNextScreen;
}

#include "RECORDS.H"
// Schmooze image tables.
// Forty 0x1c-byte line records: level * 8 + opponent, fourteen words each.


extern BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES];
extern struct Racer *g_pPlayerRacer;

// Opponent o's three-dword attitude score chosen by spec byte b, the player's rider nPlace and the two
// score thresholds.
#if defined(_WIN64)
#define SCHMOOZE_ROW(o, b) (rr95_racer_specs[(o)].aanAttitude[(b)])
#else
#define SCHMOOZE_ROW(o, b) ((int *)(g_abBikeSpecDataTable + (o) * RACER_SPEC_BYTES + (b) * 12))
#endif
#define SCHMOOZE_SCORE(o, b) ((b) < 10 ? SCHMOOZE_ROW(o, b)[1] - SCHMOOZE_ROW(o, b)[0] + SCHMOOZE_ROW(o, b)[2] : 0)
#define SCHMOOZE_PLACE (g_pPlayerRacer ? g_pPlayerRacer->pRider->nPlace : 15)
#define SCHMOOZE_ADJUSTMENT (SCHMOOZE_PLACE < 4 ? 4 - SCHMOOZE_PLACE : 0)
#define SCHMOOZE_THRESHOLD(step, level) ((int)((16 - SCHMOOZE_ADJUSTMENT) * (step) - (level)))

// GetRacerResponse @ 0x00420bb0 -- __fastcall(CL = opponent index), AL = F/N/H.
// The signed spec byte bBikerId chooses a three-dword attitude score. The
// player's rider nPlace adjusts the two thresholds. Repeated score/rider loads
// follow the two retail comparisons; do not fold them into a new helper.
// The chosen line and flags belong to the first Schmooze control, not globals
// separate from that control. DrawControlHelpText is called after both writes.
// FUNCTION: ROADRASH 0x00420bb0
char __fastcall GetRacerResponse(BYTE bOpponent)
{
    unsigned int nOpponent = bOpponent;
    unsigned int nLevel = g_abLocalPlayer[PLAYER_LEVEL];
    WORD *pLines = g_aSchmoozeLines + (nOpponent + nLevel * 8) * 14;
    WORD wBiker = g_abLocalPlayer[PLAYER_CHARACTER];
#if defined(_WIN64)
    signed char nBiker = rr95_racer_specs[rr95_klub_grudge_enabled() ? CharacterToRacerIndex((char)wBiker) : wBiker].bBikerId;
#else
    signed char nBiker = ((struct RacerSpec *)g_abBikeSpecDataTable)[rr95_klub_grudge_enabled() ? CharacterToRacerIndex((char)wBiker) : wBiker].bBikerId;
#endif
    int nScore;
    unsigned int nAttitude;
    BYTE nCandidates;
    WORD awCandidates[4];

    nScore = SCHMOOZE_SCORE(rr95_klub_grudge_row(nOpponent), nBiker) < rr95_rider_aggression_response(SCHMOOZE_THRESHOLD(1000, nLevel * 1500)) ? 1 :
             SCHMOOZE_SCORE(rr95_klub_grudge_row(nOpponent), nBiker) < rr95_rider_aggression_response(SCHMOOZE_THRESHOLD(2000, nLevel * 3000)) ? 2 : 3;
    nAttitude = g_abSchmoozeAttitudeIndex[nScore];
    awCandidates[0] = pLines[nAttitude];
    awCandidates[1] = pLines[3 + nAttitude];
    nCandidates = 2;
    if (pLines[12] == wBiker) {
        nCandidates = 3;
        awCandidates[2] = pLines[6 + nAttitude];
    }
    if (pLines[13] == wBiker) {
        awCandidates[nCandidates++] = pLines[9 + nAttitude];
    }
    g_schmoozeControls[0].dwHelpId = awCandidates[rand() % nCandidates];
    g_schmoozeControls[0].dwDrawFlags = g_aSchmoozeDrawFlags[nOpponent * 3 + nAttitude];
    DrawControlHelpText(g_schmoozeControls);
    // STRING: ROADRASH 0x0046b0c0
    return "FNH"[nAttitude];
}



// AddRaceResult @ 0x00420e30 -- __fastcall(ECX = racer, EDX = name); four stack arguments, RET 0x10.
// A null name selects the local player; unfinished rows update storage but neither redraw nor broadcast.
// FUNCTION: ROADRASH 0x00420e30
void __fastcall AddRaceResult(int nRacer, const char *pszName, int nResult, int nPosition, DWORD dwTime, char bLocal)
{
    RaceResult *pResult = g_aRaceResults + nPosition;
    char szTime[12];
    char *pszStoredName;
    MenuControl *pControl;
    int nIndex;
#if !defined(_WIN64)
    BYTE *pEnabled;
#endif
    int nCount;
#if !defined(_WIN64)
    DWORD dwControlOffset;
#endif

    pResult->dwTime = dwTime;
    pResult->bLocal = bLocal;
    pResult->nResult = nResult;
    pResult->nRacer = (short)nRacer;
    pszStoredName = strcpy(pResult->szName, pszName ? pszName : GetPlayerDisplayName());
#if defined(_WIN64)
    pControl = &g_resultsControls[nPosition];
    pControl->dwFlags = bLocal ? RESULT_LOCAL_TEXT : RESULT_TEXT;
#else
    dwControlOffset = nPosition * sizeof(MenuControl);
    *(DWORD *)((BYTE *)g_resultsControls + dwControlOffset + 0x24) = bLocal ? RESULT_LOCAL_TEXT : RESULT_TEXT;
#endif
    if (dwTime != RESULT_UNFINISHED) {
        if (!nResult) {
            // STRING: ROADRASH 0x0046b0c4
#if defined(_WIN64)
            sprintf(szTime, "%d:%s", (int)(dwTime / 600), FormatFraction("%02d%c%d", dwTime % 600, 10));
#else
            sprintf(szTime, "%d:%s", dwTime / 600, FormatFraction("%02d%c%d", dwTime % 600, 10));
#endif
        } else {
            strcpy(szTime, g_pLocaleStrings[143]);
        }
        if (g_dwGameMode == GAME_MODE_BIG_GAME) {
            FormatRaceResultEntry(g_aszResultRowLines[nPosition], nPosition, szTime, pszStoredName);
        } else {
            FormatRaceResultLine(g_aszResultRowLines[nPosition], nPosition, szTime, pszStoredName);
        }
#if !defined(_WIN64)
        pControl = (MenuControl *)((BYTE *)g_resultsControls + dwControlOffset);
#endif
        if (pControl->hWnd) {
            if (pszName) {
                RenderDialogItem(pControl, 0);
            } else {
                nIndex = 0;
                nCount = g_nMaxRacerCount - 1;
                if (nCount > 0) {
#if defined(_WIN64)
                    for (; nIndex < nCount; ++nIndex)
                        g_resultsControls[nIndex].bEnabled = nPosition == nIndex;
#else
                    pEnabled = &g_resultsControls[0].bEnabled;
                    do {
                        *pEnabled = nPosition == nIndex;
                        pEnabled += sizeof(MenuControl);
                        ++nIndex;
                    } while (nIndex < nCount);
#endif
                }
                RefreshDialogFocus(0);
            }
        }
        if (g_bIsNetworkHost) SendRiderStatusMessage(nRacer, pszName, (BYTE)nResult, (BYTE)nPosition, dwTime);
    }
}



// FormatRaceResultEntry @ 0x00421000 -- __fastcall(ECX = destination, EDX = position); time and name on stack.
// FUNCTION: ROADRASH 0x00421000
void __fastcall FormatRaceResultEntry(char *pszDest, int nPosition, const char *pszTime, const char *pszName)
{
    if (!pszTime) pszTime = g_szEmptyTimeText;
    sprintf(pszDest, "%2d)  $%4d  %*s  %s", nPosition + 1,
            g_aRaceResults[nPosition].nPrize * (g_abLocalPlayer[PLAYER_LEVEL] + 1),
#if defined(_WIN64)
            (int)strlen(g_szEmptyTimeText), pszTime, pszName);
#else
            strlen(g_szEmptyTimeText), pszTime, pszName);
#endif
}

// FormatRaceResultLine @ 0x00421060 -- __fastcall(ECX = destination, EDX = position); no prize column.
// FUNCTION: ROADRASH 0x00421060
void __fastcall FormatRaceResultLine(char *pszDest, int nPosition, const char *pszTime, const char *pszName)
{
    if (!pszTime) pszTime = g_szEmptyTimeText;
#if defined(_WIN64)
    sprintf(pszDest, "%2d)  %*s  %s", nPosition + 1, (int)strlen(g_szEmptyTimeText), pszTime, pszName);
#else
    sprintf(pszDest, "%2d)  %*s  %s", nPosition + 1, strlen(g_szEmptyTimeText), pszTime, pszName);
#endif
}

// RecordRaceResult @ 0x004210a0 -- __fastcall(ECX = racer, EDX = name); result, ticks and local flag on stack.
// Equal times retain arrival order; shifting goes through AddRaceResult, preserving redraw and broadcast effects.
// FUNCTION: ROADRASH 0x004210a0
void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal)
{
    char bLocalResult;
    DWORD dwTenths;
    int nLast;
    int nSlot;
    RaceResult *pRow;
    rr95_opponents_result(pszName, nResult, dwTime); if (!g_bHasJoinedNetwork) {
        bLocalResult = (g_bIsNetworkHost && !bLocal) ? 0 : 1;
        dwTenths = dwTime / 10;
        if (!nResult) {
            for (nSlot = 0; nSlot < g_nMaxRacerCount - 1; ++nSlot) {
                if (g_aRaceResults[nSlot].dwTime > dwTenths) {
                    if (g_aRaceResults[nSlot].dwTime != RESULT_UNFINISHED) {
                        nLast = g_nMaxRacerCount - 2;
                        pRow = &g_aRaceResults[nLast - 1];
                        for (; g_aRaceResults[nLast].szName[0]; --nLast) --pRow;
                        for (; nSlot < nLast; --nLast) {
                            AddRaceResult(pRow->nRacer, pRow->szName, pRow->nResult, nLast, pRow->dwTime, pRow->bLocal);
                            --pRow;
                        }
                    }
                    AddRaceResult(nRacer, pszName, nResult, nSlot, dwTenths, bLocalResult);
                    break;
                }
            }
        } else if (g_bIsNetworkHost) {
            for (nSlot = g_nMaxRacerCount - 2; nSlot >= 0; --nSlot) {
                if (g_aRaceResults[nSlot].dwTime == RESULT_UNFINISHED) {
                    AddRaceResult(nRacer, pszName, nResult, nSlot, dwTenths, bLocalResult);
                    break;
                }
            }
        } else {
            nSlot = nRacer;
        }
        if (g_bIsNetworkHost && !pszName) {
            g_abLocalPlayer[PLAYER_FINISH_PLACE] = (BYTE)nSlot;
            if (nSlot && g_resultsControls[nSlot].hWnd) {
                for (nResult = 0; nResult < g_nMaxRacerCount - 1; ++nResult) g_resultsControls[nResult].bEnabled = nSlot == nResult;
                RefreshDialogFocus(0);
            }
        }
    } else if (!pszName) {
        SendRiderStatusMessage(g_abLocalPlayer[PLAYER_CLIENT], 0, (BYTE)nResult, 0, dwTime);
    }
}


#include "TAPIDIAL.H"

extern BYTE g_bDemoMode;

// Written as a bare 10, RESULT_REPAIR_DIVISOR moves PrepareResultsScreen and AcknowledgeRaceResult.
enum {
    RESULT_REPAIR_DIVISOR = 10, // Big Game repairs cost a tenth of the bike's price
    SCREEN_GAME_LOADING = 8, // the screen MENUINPUT.H calls MENU_SCREEN_LOADING
    RESULT_ROW_TEXT = 160, RESULT_OWN_ROW_TEXT = 163, RESULT_REPAIR_FORMAT = 194, RESULT_FINE_FORMAT = 197,
    MESSAGE_PRINT_LINE = 1, MESSAGE_REPAIRS = 193, MESSAGE_BUSTED = 195, MESSAGE_JAIL = 196, MESSAGE_BROKE = 198
};


// PrepareResultsScreen @ 0x00421290 -- __fastcall(ECX = control); shows the standings and pays Big Game prize money.
// FUNCTION: ROADRASH 0x00421290
DWORD __fastcall PrepareResultsScreen(MenuControl *pControl)
{
    int nFocus, nRows, nRow;

    if (g_dwGameMode == GAME_MODE_NETWORK) nRows = g_nMaxRacerCount - 1;
    else nRows = g_abLocalPlayer[PLAYER_FINISH_PLACE] < 3 ? 3 : 4;
    g_aMenuScreens[MENU_SCREEN_RESULTS].nCount = nRows;
    for (nRow = 0; nRow < nRows; ++nRow) {
        g_pLocaleStrings[RESULT_ROW_TEXT + nRow] = g_aszResultRowLines[nRow];
        g_resultsControls[nRow].bEnabled = 0;
        g_resultsControls[nRow].dwFlags = g_aRaceResults[nRow].bLocal ? RESULT_LOCAL_TEXT : RESULT_TEXT;
    }
    if (nRows <= g_abLocalPlayer[PLAYER_FINISH_PLACE]) nFocus = 3;
    else nFocus = g_abLocalPlayer[PLAYER_FINISH_PLACE];
    if (nRows > nFocus) {
        if (nRows == 4 && g_abLocalPlayer[PLAYER_FINISH_PLACE] > 3)
            g_pLocaleStrings[RESULT_OWN_ROW_TEXT] = (g_abLocalPlayer[PLAYER_FINISH_PLACE] < RESULT_ROWS ? g_aszResultRowLines[g_abLocalPlayer[PLAYER_FINISH_PLACE]] : rr95_opponents_own_row());
        if (g_dwGameMode == GAME_MODE_BIG_GAME)
            *(DWORD *)&g_abLocalPlayer[PLAYER_CASH] += (g_abLocalPlayer[PLAYER_FINISH_PLACE] < RESULT_ROWS ? g_aRaceResults[g_abLocalPlayer[PLAYER_FINISH_PLACE]].nPrize : 0) * (g_abLocalPlayer[PLAYER_LEVEL] + 1);
    } else nFocus = 0;
    g_aMenuScreens[MENU_SCREEN_RESULTS].nFocus = nFocus;
    g_resultsControls[nFocus].bEnabled = 1;
    InvalidateRect(g_dwMainWindow, NULL, TRUE);
    return MENU_SCREEN_RESULTS;
}


void __fastcall ResetRaceResults(int nCourse);
DWORD __fastcall PlayVideoClip(const char *pszVideo, int nVariants, DWORD dwFlags);

// OnCourseSelected @ 0x004213c0 -- __fastcall(ECX = selected track control).
// In network mode +4 is a vote, not a screen. Single-player selection clears the
// results, plays Start, optionally restores the postcard, and enters loading.
// FUNCTION: ROADRASH 0x004213c0
int __fastcall OnCourseSelected(MenuControl *pControl)
{
    LPDIRECTDRAWSURFACE pSurface;

    if (g_dwGameMode == GAME_MODE_NETWORK) {
        g_abLocalPlayer[PLAYER_COURSE] = (BYTE)pControl->nNextScreen;
        CreateRiderDataPacket(0, g_abLocalPlayer[PLAYER_CLIENT]);
        return 0;
    }
    ResetRaceResults(pControl->nNextScreen);
    PlayVideoClip("Start", 6, 2);
    if (g_dwGameMode == GAME_MODE_THRASH) {
        pSurface = g_pBackBuffer;
        RestoreBackBuffer(GetSceneName(MENU_SCREEN_BULLETIN, pControl), pSurface);
    }
    return MENU_SCREEN_LOADING;
}

// ResetRaceResults @ 0x00421430 -- __fastcall(ECX = selected course); retains prizes and unused result fields.
// FUNCTION: ROADRASH 0x00421430
void __fastcall ResetRaceResults(int nCourse)
{
    RaceResult *pResult = g_aRaceResults;
    int nPosition;

    for (nPosition = 0; nPosition < g_nMaxRacerCount - 1; ++nPosition) {
        pResult->dwTime = (DWORD)RESULT_UNFINISHED;
        pResult->szName[0] = 0;
        pResult->bLocal = 0;
        if (g_dwGameMode == GAME_MODE_BIG_GAME) {
            FormatRaceResultEntry(g_aszResultRowLines[nPosition], nPosition, 0, g_szEmpty);
        } else {
            FormatRaceResultLine(g_aszResultRowLines[nPosition], nPosition, 0, g_szEmpty);
        }
        ++pResult;
    }
    g_bDemoMode = 0;
    g_nLoadingCourse = nCourse;
}

// BeginRaceLoading @ 0x004214b0 -- __fastcall(ECX = selected course); restores modal focus before screen 8.
// FUNCTION: ROADRASH 0x004214b0
void __fastcall BeginRaceLoading(int nCourse)
{
    if (g_nDialogControlBase) ResetDialogFocus();
    PopDialogCursor();
    ResetRaceResults(nCourse);
    SwitchScreen(SCREEN_GAME_LOADING);
}

// AcknowledgeRaceResult @ 0x004214e0 -- __fastcall(ECX = control); charges Big Game repairs or the fine, picks the next message.
// FUNCTION: ROADRASH 0x004214e0
DWORD __fastcall AcknowledgeRaceResult(MenuControl *pControl)
{
    DWORD dwCost;

    if (g_dwGameMode == GAME_MODE_BIG_GAME) {
        if (pControl->dwCtrlId != MESSAGE_BUSTED) {
            dwCost = g_adwBikePrices[g_abLocalPlayer[PLAYER_BIKE]] / RESULT_REPAIR_DIVISOR;
            sprintf(g_szDynamicText, g_pLocaleStrings[RESULT_REPAIR_FORMAT], GetPlayerDisplayName(), dwCost);
        } else {
            dwCost = (g_abLocalPlayer[PLAYER_LEVEL] * 5 + 5) * 0x50;
            sprintf(g_szDynamicText, g_pLocaleStrings[RESULT_FINE_FORMAT], GetPlayerDisplayName(), dwCost);
        }
        if (*(DWORD *)&g_abLocalPlayer[PLAYER_CASH] < dwCost) {
            g_ResultMessageControl.dwCtrlId = MESSAGE_BROKE;
            ResetCharacterCareer();
        } else {
            g_ResultMessageControl.dwCtrlId = MESSAGE_PRINT_LINE;
            *(DWORD *)&g_abLocalPlayer[PLAYER_CASH] -= dwCost;
            return MENU_SCREEN_RESULT_MESSAGE;
        }
    } else if (g_dwGameMode == GAME_MODE_THRASH) {
        g_ResultMessageControl.dwCtrlId = pControl->dwCtrlId == MESSAGE_BUSTED ? MESSAGE_JAIL : MESSAGE_REPAIRS;
        g_abLocalPlayer[PLAYER_COURSES_WON] = 0;
        return MENU_SCREEN_RESULT_MESSAGE;
    } else if (g_dwGameMode == GAME_MODE_NETWORK) return PrepareResultsScreen(pControl);
    return MENU_SCREEN_RESULT_MESSAGE;
}


// The selected-bike fields at 0x0046a578..0x0046a580 alias screen 24 in FRONTEND.H.

enum {
    BIKE_OWNED_MESSAGE = 187, BIKE_OWNED_HELP = 188,
    BIKE_UNAFFORDABLE_MESSAGE = 185, BIKE_UNAFFORDABLE_HELP = 186,
    BIKE_SOLD_MESSAGE = 189, BIKE_SOLD_HELP = 190,
    BIKE_EXIT_FLAGS = 0x8184, BIKE_RESULT_FLAGS = 0x900c,
    BIKE_TEXT_LEFT = 0x4850, BIKE_TEXT_RIGHT = 0x4852, BIKE_MESSAGE_FLAGS = 0x4854,
    FIRST_BIKE_CONTROL = 96
};

// OnBuyBike @ 0x004215e0 -- __fastcall(ECX = Buy control, followed by Exit).
// Trade-in uses the OLD bike's half-price in both the unsigned affordability
// test and settlement. The result stays on this screen and rewrites Exit's help.
// FUNCTION: ROADRASH 0x004215e0
DWORD __fastcall OnBuyBike(MenuControl *pControl)
{
    BYTE bBike = TranslateControlId(g_dwSelectedBikeLocaleId);
    int nMessage;
    DWORD dwOld;

    pControl->bEnabled = 0;
    EnableWindow(pControl->hWnd, FALSE);
    ++pControl;
    if (g_abLocalPlayer[PLAYER_BIKE] == bBike) {
        pControl->dwHelpId = BIKE_OWNED_HELP;
        nMessage = BIKE_OWNED_MESSAGE;
    } else if ((g_adwBikePrices[g_abLocalPlayer[PLAYER_BIKE]] >> 1) + *(DWORD *)(g_abLocalPlayer + PLAYER_CASH) < g_adwBikePrices[bBike]) {
        pControl->dwHelpId = BIKE_UNAFFORDABLE_HELP;
        nMessage = BIKE_UNAFFORDABLE_MESSAGE;
    } else {
        pControl->dwHelpId = BIKE_SOLD_HELP;
        pControl->nNextScreen = MENU_SCREEN_OLLEYS;
        nMessage = BIKE_SOLD_MESSAGE;
        dwOld = g_adwBikePrices[g_abLocalPlayer[PLAYER_BIKE]];
        g_abLocalPlayer[PLAYER_BIKE] = bBike;
        g_bUnsavedChanges = 1;
        *(DWORD *)(g_abLocalPlayer + PLAYER_CASH) += (dwOld >> 1) - g_adwBikePrices[bBike];
    }
    DrawDialogMessage(nMessage, BIKE_MESSAGE_FLAGS);
    pControl->dwFlags = BIKE_RESULT_FLAGS;
    DrawControlHelpText(pControl);
    SetFocus(pControl->hWnd);
    return 0;
}

// OnLeaveBikeShowcase @ 0x004216d0 -- __fastcall(ECX = Exit control).
// FUNCTION: ROADRASH 0x004216d0
DWORD __fastcall OnLeaveBikeShowcase(MenuControl *pControl)
{
    g_bikeShowcaseControls[0].bEnabled = 1;
    return pControl->nNextScreen;
}

// OnShowroomBikeSelected @ 0x004216e0 -- __fastcall(ECX = showroom bike row).
// The fifteen image jump-table arms have distinct text alignment, price locale
// ids and clip names. Locale slot 1 points at the shared description scratch.
// The Rat arms are ordered so cl 10 pools their clip names as retail does; it still
// lays out all fifteen arms and the jump table by case value.
// FUNCTION: ROADRASH 0x004216e0
DWORD __fastcall OnShowroomBikeSelected(MenuControl *pControl)
{
    char *pszVideo;

    g_bikeShowcaseControls[1].dwFlags = BIKE_EXIT_FLAGS;
    g_bikeShowcaseControls[1].dwHelpId = 1;
    g_dwSelectedBikeLocaleId = pControl->dwHelpId;
    g_nBikeShowcaseFocus = 0;
    switch (pControl->dwCtrlId) {
    case FIRST_BIKE_CONTROL:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_RAT;
        pszVideo = "Rat/Banzai";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_RIGHT;
        sprintf(g_szDynamicText, g_pLocaleStrings[144], g_adwBikePrices[TranslateControlId(128)]);
        break;
    case FIRST_BIKE_CONTROL + 2:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_RAT;
        pszVideo = "Rat/Kamikaze";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_RIGHT;
        sprintf(g_szDynamicText, g_pLocaleStrings[146], g_adwBikePrices[TranslateControlId(130)]);
        break;
    case FIRST_BIKE_CONTROL + 4:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_RAT;
        pszVideo = "Rat/Killer";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_LEFT;
        sprintf(g_szDynamicText, g_pLocaleStrings[148], g_adwBikePrices[TranslateControlId(132)]);
        break;
    case FIRST_BIKE_CONTROL + 3:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_RAT;
        pszVideo = "Rat/Perro";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_RIGHT;
        sprintf(g_szDynamicText, g_pLocaleStrings[147], g_adwBikePrices[TranslateControlId(131)]);
        break;
    case FIRST_BIKE_CONTROL + 1:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_RAT;
        pszVideo = "Rat/Corsair";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_RIGHT;
        sprintf(g_szDynamicText, g_pLocaleStrings[145], g_adwBikePrices[TranslateControlId(129)]);
        break;
    case FIRST_BIKE_CONTROL + 5:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_SPORT;
        pszVideo = "Sport/Diablo";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_LEFT;
        sprintf(g_szDynamicText, g_pLocaleStrings[149], g_adwBikePrices[TranslateControlId(133)]);
        break;
    case FIRST_BIKE_CONTROL + 6:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_SPORT;
        pszVideo = "Sport/Kamikaze";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_LEFT;
        sprintf(g_szDynamicText, g_pLocaleStrings[150], g_adwBikePrices[TranslateControlId(134)]);
        break;
    case FIRST_BIKE_CONTROL + 7:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_SPORT;
        pszVideo = "Sport/Stiletto";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_RIGHT;
        sprintf(g_szDynamicText, g_pLocaleStrings[151], g_adwBikePrices[TranslateControlId(135)]);
        break;
    case FIRST_BIKE_CONTROL + 8:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_SPORT;
        pszVideo = "Sport/DMG";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_RIGHT;
        sprintf(g_szDynamicText, g_pLocaleStrings[152], g_adwBikePrices[TranslateControlId(136)]);
        break;
    case FIRST_BIKE_CONTROL + 9:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_SPORT;
        pszVideo = "Sport/Perro";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_LEFT;
        sprintf(g_szDynamicText, g_pLocaleStrings[153], g_adwBikePrices[TranslateControlId(137)]);
        break;
    case FIRST_BIKE_CONTROL + 10:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_SUPER;
        pszVideo = "Super/Banzai";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_LEFT;
        sprintf(g_szDynamicText, g_pLocaleStrings[154], g_adwBikePrices[TranslateControlId(138)]);
        break;
    case FIRST_BIKE_CONTROL + 11:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_SUPER;
        pszVideo = "Super/Diablo";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_RIGHT;
        sprintf(g_szDynamicText, g_pLocaleStrings[155], g_adwBikePrices[TranslateControlId(139)]);
        break;
    case FIRST_BIKE_CONTROL + 12:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_SUPER;
        pszVideo = "Super/Stiletto";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_RIGHT;
        sprintf(g_szDynamicText, g_pLocaleStrings[156], g_adwBikePrices[TranslateControlId(140)]);
        break;
    case FIRST_BIKE_CONTROL + 13:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_SUPER;
        pszVideo = "Super/Corsair";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_RIGHT;
        sprintf(g_szDynamicText, g_pLocaleStrings[157], g_adwBikePrices[TranslateControlId(141)]);
        break;
    case FIRST_BIKE_CONTROL + 14:
        g_bikeShowcaseControls[0].nNextScreen = g_bikeShowcaseControls[1].nNextScreen = MENU_SCREEN_SUPER;
        pszVideo = "Super/Kamikaze";
        g_bikeShowcaseControls[0].dwDrawFlags = g_bikeShowcaseControls[1].dwDrawFlags = g_dwBikeShowcaseMessageFlags = BIKE_TEXT_RIGHT;
        sprintf(g_szDynamicText, g_pLocaleStrings[158], g_adwBikePrices[TranslateControlId(142)]);
    }
    PlayVideoClip(pszVideo, 0, 1);
    return MENU_SCREEN_BIKE;
}


extern BYTE g_bRefreshingDialogFocus;

// RefreshDialogFocus @ 0x00421cf0 -- __fastcall(ECX = optional HWND); worker threads post to the UI thread.
// FUNCTION: ROADRASH 0x00421cf0
void __fastcall RefreshDialogFocus(HWND hWnd)
{
    int nControl;
    MenuControl *pControl;

    if (GetCurrentThreadId() == g_dwMainThreadId) {
        g_bRefreshingDialogFocus = 1;
        for (nControl = 0; nControl < g_dwDialogControlCount; ++nControl) {
            if (g_apDialogControls[nControl]) {
                EnableWindow(g_ahDlgWindows[nControl], g_apDialogControls[nControl]->bEnabled);
                RenderDialogItem(g_apDialogControls[nControl], g_pFocusedDialogItem);
            }
        }
        if (hWnd) {
            SetFocus(hWnd);
        } else if (g_pFocusedDialogItem) {
            if (!g_pFocusedDialogItem->bEnabled) {
                nControl = g_pFocusedDialogItem->abNav[4] + g_nDialogControlBase;
                for (;;) {
                    pControl = g_apDialogControls[nControl];
                    if (pControl->bEnabled && !(pControl->dwFlags & CONTROL_NO_FOCUS)) break;
                    nControl = pControl->abNav[4] + g_nDialogControlBase;
                }
                SetFocus(g_ahDlgWindows[nControl]);
            } else if (g_pFocusedDialogItem) {
                SetFocus(g_pFocusedDialogItem->hWnd);
            }
        }
        g_bRefreshingDialogFocus = 0;
    } else {
        PostMessage(g_dwMainWindow, WM_USER, 1, 0);
    }
}

// The dialog text/count/clip/control chain and base/window pair live in the
// DIAL*STATE.CPP data-only units. Their native .bss alignment preserves the
// original folded bases without putting these zero buffers in the file image.

// RACERS.C owns the shared image after the racer templates at 0x00463c78.
// Its position here sets SwitchScreen's declaration count.
extern BYTE g_abRiderStatsTable[1024];

void HandleRosterFinalize(void);
int __fastcall BikeTypeToLocaleId(BYTE bType);
// Moving the defining header removes one compiler declaration ID. This named
// argument restores SwitchScreen's measured local numbering and compiled bytes.
char *__fastcall FormatHeight(int nHeight);
char *GetFinishBannerName(void);
char *__fastcall GetScreenArtName(int nOldScreen, int nScreen, int nTextId);
void __fastcall ShowSplashScreen(UINT);

extern int g_nNetworkChatControlCount;
#define CHARACTER_BIO_COUNT 8
extern char g_aszRiderBios[CHARACTER_BIO_COUNT][256];
extern BYTE g_bLoadingFinishedFlags;

// SwitchScreen @ 0x00421df0 -- __fastcall(ECX = next screen; zero reloads current).
// Only the main thread mutates controls; other threads post WM_USER/2. Teardown
// remembers focus in the OLD descriptor, then the new descriptor assigns HWNDs.
// The chat append set includes Restroom and result screens, but excludes credits.
// Zero-control descriptors PostQuitMessage(screen), including race/exit codes.
// FUNCTION: ROADRASH 0x00421df0
void __fastcall SwitchScreen(int nScreen)
{
    int nControl;
    char *pName;
    int nFocus;
    MenuControl *pControl;
    int nCharacter;
    int nRacer;
    DWORD dwRaced;
    int nOldScreen;
    LPDIRECTDRAWSURFACE pSurface;
    int nTextId;

    if (g_nDialogCursorDepth) return;
    if (GetCurrentThreadId() == g_dwMainThreadId) {
        nOldScreen = g_dwCurrentScreen;
        if (g_dwCurrentScreen == MENU_SCREEN_MAIN) KillTimer(g_dwMainWindow, MENU_SCREEN_MAIN);
        if (!nScreen) nScreen = g_dwCurrentScreen; nScreen = rr95_skip_credits_screen(nScreen); rr95_display_menu_prepare(nScreen);

        switch (nScreen) {
        case MENU_SCREEN_LOADING:
            g_aMenuScreens[MENU_SCREEN_LOADING].nTextId = 206;
            g_bDirtyScreenFlags = 0;
            g_bLoadingFinishedFlags = g_dwGameMode == GAME_MODE_NETWORK ? 15 : 3;
            break;
        case MENU_SCREEN_MAIN:
            SetTimer(g_dwMainWindow, MENU_SCREEN_MAIN, 60000, 0);
            break;
        case MENU_SCREEN_TRACKS:
            memcpy(g_trackPickerControls + 5, &g_TrackPickerRestroomControl, sizeof(MenuControl));
            break;
        case MENU_SCREEN_NETWORK_TRACKS:
            memcpy(g_trackPickerControls + 5, &g_TrackPickerDisconnectControl, sizeof(MenuControl));
            if (g_bIsNetworkHost) HandleRosterFinalize();
            break;
        case MENU_SCREEN_CHARACTERS:
            for (nCharacter = 0; nCharacter < CHARACTER_BIO_COUNT; ++nCharacter) {
                nRacer = CharacterToRacerIndex((char)(nCharacter + 1));
                g_pLocaleStrings[nCharacter + 160] = g_aszRiderBios[nCharacter];
                sprintf(g_aszRiderBios[nCharacter], g_pLocaleStrings[nCharacter + 40],
                        FormatHeight(*(int *)(g_abRiderStatsTable + nRacer * 0x40 + 8)),
                        FormatWeight(*(int *)(g_abRiderStatsTable + nRacer * 0x40 + 12)),
                        g_pLocaleStrings[BikeTypeToLocaleId(g_abBikeTypeTable[nRacer * LEVEL_COUNT + g_abLocalPlayer[PLAYER_LEVEL]])],
                        g_awStartingCash[nCharacter + 1]);
            }
            g_characterPickerControls[8].nNextScreen = nOldScreen;
            break;
        case MENU_SCREEN_RESTROOM:
            StagePendingScreen(MENU_SCREEN_RESTROOM, 0);
            break;
        case MENU_SCREEN_BULLETIN:
            memcpy(g_trackPickerControls + 5, &g_TrackPickerKlubControl, sizeof(MenuControl));
            break;
        case MENU_SCREEN_WIN:
            g_WinResultControl.dwCtrlId = 1;
            pName = GetFinishBannerName();
            sprintf(g_szDynamicText, g_pLocaleStrings[g_abLocalPlayer[PLAYER_FINISH_PLACE] + 201], pName);
            g_aMenuScreens[MENU_SCREEN_WIN].nTextId =
                g_abLocalPlayer[PLAYER_LEVEL] == LAST_LEVEL && g_abLocalPlayer[PLAYER_COURSES_WON] == ALL_COURSES_WON ? 376 : 178;
            break;
        }
        for (nControl = 0; nControl < g_dwDialogControlCount; ++nControl) {
            InvalidateWindowArea(g_ahDlgWindows[nControl], g_pBackBuffer, 0);
            g_apDialogControls[nControl]->hWnd = 0;
            if (g_apDialogControls[nControl] == g_pFocusedDialogItem) {
                g_aMenuScreens[g_dwCurrentScreen].nFocus = nControl;
            }
        }
        if (nScreen != 18) rr95_menu_nav_screen(nScreen, g_aMenuScreens[nScreen].pControls, (int)g_aMenuScreens[nScreen].nCount); g_dwDialogControlCount = g_aMenuScreens[nScreen].nCount;
        SetFocus(0);
        for (nControl = 0; nControl < g_dwDialogControlCount; ++nControl) {
            g_apDialogControls[nControl] = g_aMenuScreens[nScreen].pControls + nControl;
            g_apDialogControls[nControl]->hWnd = g_ahDlgWindows[nControl];
            pControl = g_apDialogControls[nControl];
            EnableWindow(g_ahDlgWindows[nControl], pControl->bEnabled);
        }
        g_dwCurrentScreen = nScreen;
        if ((g_bHasJoinedNetwork | g_bIsNetworkHost) || nScreen == MENU_SCREEN_MANO) {
            switch (nScreen) {
            case MENU_SCREEN_LOADING:
            case MENU_SCREEN_MANO:
            case MENU_SCREEN_NETWORK_TRACKS:
            case MENU_SCREEN_CHAT_MESSAGES:
            case MENU_SCREEN_RESTROOM:
            case MENU_SCREEN_JUKEBOX:
            case MENU_SCREEN_INPUT:
            case MENU_SCREEN_GRAPHICS:
            case MENU_SCREEN_WRECK:
            case MENU_SCREEN_BUST:
            case MENU_SCREEN_WIN:
            case MENU_SCREEN_LOSE:
            case MENU_SCREEN_LEVEL:
            case MENU_SCREEN_RESULT_MESSAGE:
            case MENU_SCREEN_RESULTS:
                pControl = g_abNetworkChatControls;
                g_dwDialogControlCount += g_nNetworkChatControlCount;
                for (; nControl < g_dwDialogControlCount; ++nControl) {
                    g_apDialogControls[nControl] = pControl;
                    pControl->hWnd = g_ahDlgWindows[nControl];
                    EnableWindow(g_ahDlgWindows[nControl], 0);
                    ++pControl;
                }
            }
        }
        for (; nControl <= g_nDialogLastControl; ++nControl) {
            EnableWindow(g_ahDlgWindows[nControl], 0);
            InvalidateWindowArea(g_ahDlgWindows[nControl], g_pBackBuffer, 0);
            g_apDialogControls[nControl] = 0;
        }
        InvalidateWindowArea(g_dwHudWindow, g_pBackBuffer, 0);
        InvalidateWindowArea(g_dwTrackNameWindow, g_pBackBuffer, 0);
        g_bHudPanelRestoreDue = 0;
        g_bTrackPanelRepaintPending = 0;
        if (g_dwDialogControlCount) {
            nFocus = g_aMenuScreens[nScreen].nFocus;
            // Each arm ends with the same two stores, which retail emits as one shared tail.
            if (g_dwCurrentScreen == MENU_SCREEN_RESULTS) {
                pSurface = g_pOverlaySurface;
                IDirectDrawSurface_BltFast(g_pPrimarySurface, 0, 0, pSurface, 0, DDBLTFAST_WAIT);
                InvalidateRect(g_dwMainWindow, 0, 1);
                g_nDialogControlBase = 0;
                g_nDialogLastControl = g_dwDialogControlCount - 1;
            } else {
                pSurface = g_pBackBuffer;
                nTextId = g_aMenuScreens[nScreen].nTextId;
                pName = GetScreenArtName(nOldScreen, nScreen, nTextId);
                RestoreBackBuffer(pName, pSurface);
                g_nDialogControlBase = 0;
                g_nDialogLastControl = g_dwDialogControlCount - 1;
            }
            if ((nScreen == MENU_SCREEN_TRACKS || nScreen == MENU_SCREEN_NETWORK_TRACKS ||
                 nScreen == MENU_SCREEN_BULLETIN) && g_abLocalPlayer[PLAYER_COURSES_WON] != ALL_COURSES_WON) {
                dwRaced = g_abLocalPlayer[PLAYER_COURSES_WON];
                while (dwRaced & (1 << nFocus)) nFocus = (nFocus + 1) % COURSE_COUNT;
            }
            g_pFocusedDialogItem = g_apDialogControls[nFocus];
            nTextId = g_aMenuScreens[nScreen].nTextId;
            DrawDialogMessage(nTextId, g_aMenuScreens[nScreen].dwFlags);
            for (nFocus = 0; nFocus < g_dwDialogControlCount; ++nFocus) {
                pControl = g_apDialogControls[nFocus];
                MoveWindow(g_ahDlgWindows[nFocus], pControl->nX, pControl->nY, pControl->nW, pControl->nH, 0);
            }
            RefreshDialogFocus(0);
            if (nScreen == MENU_SCREEN_CREDITS) ShowSplashScreen(1000);
            else if (nScreen == MENU_SCREEN_END_CREDITS) ShowSplashScreen(2000);
        } else {
            g_pFocusedDialogItem = 0;
            PostQuitMessage(nScreen);
        }
    } else {
        PostMessage(g_dwMainWindow, WM_USER, 2, nScreen);
    }
}

// BikeTypeToLocaleId @ 0x00422400 -- __fastcall(CL = bike type), EAX = title id.
// This is the title-id ordering; BikeTypeToModelNameId uses a different id range.
// FUNCTION: ROADRASH 0x00422400
int __fastcall BikeTypeToLocaleId(BYTE bType)
{
    switch (bType) {
    case 1: return 129;
    case 2: return 130;
    case 3: return 132;
    case 4: return 131;
    case 5: return 138;
    case 6: return 141;
    case 7: return 139;
    case 8: return 142;
    case 9: return 140;
    case 10: return 133;
    case 11: return 136;
    case 12: return 134;
    case 13: return 137;
    case 14: return 135;
    default: return 128;
    }
}



// ArrangeDialogControls @ 0x004224b0 -- __fastcall(ECX = count, EDX = controls), stack = focus offset, RET 4.
// Popup controls follow the base controls without changing g_dwDialogControlCount.
// A zero focus offset selects the second popup slot, not the first.
// FUNCTION: ROADRASH 0x004224b0
void __fastcall ArrangeDialogControls(int nCount, MenuControl *pControls, int nFocus)
{
    int nControl = 0;

    g_hPopupPreviousFocus = GetFocus();
    for (; nControl < g_dwDialogControlCount; ++nControl) {
        EnableWindow(g_ahDlgWindows[nControl], 0);
        g_apDialogControls[nControl]->dwFlags |= CONTROL_POPUP_BACKGROUND;
        RenderDialogItem(g_apDialogControls[nControl], g_pFocusedDialogItem);
    }
    for (; nControl < g_dwDialogControlCount + nCount; ++nControl, ++pControls) {
        pControls->hWnd = g_ahDlgWindows[nControl];
        g_apDialogControls[nControl] = pControls;
        MoveWindow(g_ahDlgWindows[nControl], pControls->nX, pControls->nY,
                   pControls->nW, pControls->nH, 0);
        EnableWindow(g_ahDlgWindows[nControl], pControls->bEnabled);
        RenderDialogItem(g_apDialogControls[nControl], g_pFocusedDialogItem);
    }
    g_nDialogControlBase = g_dwDialogControlCount;
    g_nDialogLastControl = nControl - 1;
    if (!nFocus) nFocus = 1;
    SetFocus(g_ahDlgWindows[g_nDialogControlBase + nFocus]);
    g_bPopupBoxVisible = 1;
}


enum { CONTROL_MODAL = 0x80000 };



// ResetDialogFocus @ 0x004225e0 -- __cdecl; releases surplus controls, then redraws retained controls in reverse.
// FUNCTION: ROADRASH 0x004225e0
void ResetDialogFocus(void)
{
    int nControl = g_nDialogLastControl;

    while (nControl >= g_dwDialogControlCount) {
        EnableWindow(g_ahDlgWindows[nControl], 0);
        InvalidateWindowArea(g_ahDlgWindows[nControl], g_pBackBuffer, 0);
        g_apDialogControls[nControl] = 0;
        --nControl;
    }
    while (nControl >= 0) {
        EnableWindow(g_ahDlgWindows[nControl], g_apDialogControls[nControl]->bEnabled);
        g_apDialogControls[nControl]->dwFlags &= ~CONTROL_MODAL;
        RenderDialogItem(g_apDialogControls[nControl], g_pFocusedDialogItem);
        --nControl;
    }
    g_nDialogControlBase = 0;
    g_nDialogLastControl = g_dwDialogControlCount - 1;
    g_pFocusedDialogItem = 0;
    SetFocus(g_hPopupPreviousFocus);
    g_bPopupBoxVisible = 0;
}

extern HRGN g_hPaintUpdateRegion;

// PaintDialogWindow @ 0x004226b0 -- __fastcall(ECX = window); retain the eight-rectangle region buffer.
// FUNCTION: ROADRASH 0x004226b0
void __fastcall PaintDialogWindow(HWND hWnd)
{
    PAINTSTRUCT paint;

    if (GetUpdateRgn(hWnd, g_hPaintUpdateRegion, 0) == COMPLEXREGION) {
        GetRegionData(g_hPaintUpdateRegion, sizeof(g_DialogRedrawRegion), (RGNDATA *)&g_DialogRedrawRegion);
    } else {
        g_DialogRedrawRegion.header.nCount = 1;
    }
    BeginPaint(hWnd, &paint);
    if (g_DialogRedrawRegion.header.nCount == 1) g_DialogRedrawRegion.rects[0] = paint.rcPaint;
    RenderDialogAreas(g_pMenuFrontSurface, g_pPrimarySurface);
    EndPaint(hWnd, &paint);
}


// RashInfoWndProc @ 0x00422760 -- __stdcall(HWND, UINT, WPARAM, LPARAM), RET 16.
// Info controls update cursor position and record mouse-down ownership.
// FUNCTION: ROADRASH 0x00422760
LRESULT CALLBACK RashInfoWndProc(HWND hWnd, UINT nMsg, WPARAM wParam, LPARAM lParam)
{
    LRESULT nResult = 0;
    switch (nMsg) {
    case WM_CREATE: break;
    case WM_MOUSEMOVE:
        GetCursorPos(&g_LastCursorScreenPos);
        break;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
        g_hMousePressedWindow = hWnd;
        break;
    default:
        nResult = DefWindowProc(hWnd, nMsg, wParam, lParam);
    }
    return nResult;
}


// The NAV_* macros end with MainDialogProc. MENUINPUT.H, included above, already
// defines the ids this enum guards.
#define NAV_LEFT 0
#define NAV_RIGHT 1
#define NAV_UP 2
#define NAV_DOWN 3
#define NAV_NEXT 4
#define NAV_PREVIOUS 5

#ifndef RR_MENU_INPUT_IDS_DEFINED
enum {
    MENU_SCREEN_CREDITS = 7,
    MENU_SCREEN_TRACKS = 10,
    MENU_SCREEN_NETWORK_TRACKS = 12,
    MENU_SCREEN_CHAT_MESSAGES = 13,
    MENU_SCREEN_BULLETIN = 27,
    MENU_SCREEN_END_CREDITS = 35,
    CONTROL_CANCEL = 0x8000,
    CONTROL_CITY = 16,
    CONTROL_SIERRA = 17,
    CONTROL_PENINSULA = 18,
    CONTROL_NAPA = 19,
    CONTROL_PCH = 20
};
#endif


void __stdcall CaptureScreen(void);


extern char *g_pVersionString;
extern HFONT g_hFontQualifiedStamp;
extern BYTE g_bScreenShiftHeld;

// MainDialogProc @ 0x004227d0 -- __stdcall(HWND, UINT, WPARAM, LPARAM), RET 16.
// RashButton's window word indexes the active control array. Navigation follows each
// directional link until an enabled, focusable control or a complete cycle is reached.
// Mouse focus changes require a changed screen-space cursor position, not merely WM_MOUSEMOVE.
// FUNCTION: ROADRASH 0x004227d0
LRESULT CALLBACK MainDialogProc(HWND hWnd, UINT nMessage, WPARAM nKey, LPARAM lParam)
{
    union {
        POINT point;
        HDC hDc;
        HKEY hKey;
    } scratch;
    LRESULT nResult;
    MenuControl *pControl = rr95_display_menu_control(hWnd);
    MenuControl *pNext;
    int nControl, nStart, nLength;
    BYTE bRaced, bExecute;
    char *pszScene;
    HWND hPressed;

    nResult = 0; if (!pControl) return DefWindowProc(hWnd, nMessage, nKey, lParam); if (rr95_taunt_message(pControl, nMessage, nKey, lParam)) return 0; if (rr95_cd_player_message(pControl, nMessage, nKey, lParam)) return 0; if (rr95_gamepad_glyphs_message(pControl, nMessage, nKey, lParam)) return 0; if (rr95_display_menu_mouse(pControl, nMessage, nKey, lParam)) return 0; if (rr95_menu_nav_drop(nMessage, nKey, lParam, g_nDialogCursorDepth)) return 0; if (rr95_display_menu_key(pControl, nMessage, nKey)) return 0;
    switch (nMessage) {
    case WM_CREATE:
        break;
    case WM_SETFOCUS:
        bRaced = 0;
        pszScene = GetSceneName(g_dwCurrentScreen, pControl);
        if (pszScene) RestoreBackBuffer(pszScene, g_pBackBuffer);
        if (!(g_bIsNetworkHost | g_bHasJoinedNetwork)) {
            switch (pControl->dwCtrlId) {
            case CONTROL_CITY: bRaced = g_abLocalPlayer[PLAYER_COURSES_WON] & 1; break;
            case CONTROL_SIERRA: bRaced = g_abLocalPlayer[PLAYER_COURSES_WON] & 2; break;
            case CONTROL_PENINSULA: bRaced = g_abLocalPlayer[PLAYER_COURSES_WON] & 4; break;
            case CONTROL_NAPA: bRaced = g_abLocalPlayer[PLAYER_COURSES_WON] & 8; break;
            case CONTROL_PCH: bRaced = g_abLocalPlayer[PLAYER_COURSES_WON] & 0x10; break;
            }
            if (bRaced && !IDirectDrawSurface_GetDC(g_pPrimarySurface, &scratch.hDc)) {
                nLength = strlen(g_pLocaleStrings[181]);
                SetBkMode(scratch.hDc, TRANSPARENT);
                rr95_wide_menu_stamp(); SelectObject(scratch.hDc, g_hFontQualifiedStamp);
                SetTextColor(scratch.hDc, 0);
                TextOut(scratch.hDc, 452, 272, g_pLocaleStrings[181], nLength);
                SetTextColor(scratch.hDc, 0xffff);
                TextOut(scratch.hDc, 450, 270, g_pLocaleStrings[181], nLength); rr95_wide_menu_clear();
                IDirectDrawSurface_ReleaseDC(g_pPrimarySurface, scratch.hDc);
            }
        }
        if (pszScene) {
            g_pFocusedDialogItem = pControl;
            RefreshDialogFocus(0);
        } else {
            RenderDialogItem(g_pFocusedDialogItem, 0);
            g_pFocusedDialogItem = pControl;
            RenderDialogItem(pControl, pControl);
        }
        InvalidateRect(g_dwMainWindow, 0, 1);
        break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (g_nDialogCursorDepth) {
            HandleDialogKeyboard(hWnd, nMessage, nKey);
            break;
        }
        switch (nKey) {
        case VK_TAB:
            if (g_bScreenShiftHeld) {
                nStart = pControl->abNav[NAV_PREVIOUS] + g_nDialogControlBase;
                nControl = nStart;
                do {
                    pNext = g_apDialogControls[nControl];
                    if (pNext->bEnabled && !(pNext->dwFlags & CONTROL_NO_FOCUS)) break;
                    nControl = pNext->abNav[NAV_PREVIOUS] + g_nDialogControlBase;
                } while (nControl != nStart);
                SetFocus(g_ahDlgWindows[nControl]);
            } else {
                nStart = pControl->abNav[NAV_NEXT] + g_nDialogControlBase;
                nControl = nStart;
                do {
                    pNext = g_apDialogControls[nControl];
                    if (pNext->bEnabled && !(pNext->dwFlags & CONTROL_NO_FOCUS)) break;
                    nControl = pNext->abNav[NAV_NEXT] + g_nDialogControlBase;
                } while (nControl != nStart);
                SetFocus(g_ahDlgWindows[nControl]);
            }
            break;
        case VK_RETURN:
            if (!g_hReturnDownButton) g_hReturnDownButton = hWnd;
            break;
        case VK_SHIFT:
            g_bScreenShiftHeld = 1;
            break;
        case VK_ESCAPE:
            if (!g_hEscapeDownButton) g_hEscapeDownButton = hWnd;
            break;
        case VK_SPACE:
            if (!g_hSpaceDownButton) g_hSpaceDownButton = hWnd;
            break;
        case VK_END:
        case VK_NUMPAD1:
            nControl = g_nDialogLastControl;
            while (!g_apDialogControls[nControl]->bEnabled) --nControl;
            SetFocus(g_ahDlgWindows[nControl]);
            break;
        case VK_HOME:
        case VK_NUMPAD7:
            nControl = g_nDialogControlBase;
            while (!g_apDialogControls[nControl]->bEnabled) ++nControl;
            SetFocus(g_ahDlgWindows[nControl]);
            break;
        case VK_LEFT:
        case VK_NUMPAD4:
            nStart = pControl->abNav[NAV_LEFT] + g_nDialogControlBase;
            nControl = nStart;
            do {
                pNext = g_apDialogControls[nControl];
                if (pNext->bEnabled && !(pNext->dwFlags & CONTROL_NO_FOCUS)) break;
                nControl = pNext->abNav[NAV_LEFT] + g_nDialogControlBase;
            } while (nControl != nStart);
            SetFocus(g_ahDlgWindows[nControl]);
            break;
        case VK_UP:
        case VK_NUMPAD8:
            nStart = pControl->abNav[NAV_UP] + g_nDialogControlBase;
            nControl = nStart;
            do {
                pNext = g_apDialogControls[nControl];
                if (pNext->bEnabled && !(pNext->dwFlags & CONTROL_NO_FOCUS)) break;
                nControl = pNext->abNav[NAV_UP] + g_nDialogControlBase;
            } while (nControl != nStart);
            SetFocus(g_ahDlgWindows[nControl]);
            break;
        case VK_RIGHT:
        case VK_NUMPAD6:
            nStart = pControl->abNav[NAV_RIGHT] + g_nDialogControlBase;
            nControl = nStart;
            do {
                pNext = g_apDialogControls[nControl];
                if (pNext->bEnabled && !(pNext->dwFlags & CONTROL_NO_FOCUS)) break;
                nControl = pNext->abNav[NAV_RIGHT] + g_nDialogControlBase;
            } while (nControl != nStart);
            SetFocus(g_ahDlgWindows[nControl]);
            break;
        case VK_DOWN:
        case VK_NUMPAD2:
            nStart = pControl->abNav[NAV_DOWN] + g_nDialogControlBase;
            nControl = nStart;
            do {
                pNext = g_apDialogControls[nControl];
                if (pNext->bEnabled && !(pNext->dwFlags & CONTROL_NO_FOCUS)) break;
                nControl = pNext->abNav[NAV_DOWN] + g_nDialogControlBase;
            } while (nControl != nStart);
            SetFocus(g_ahDlgWindows[nControl]);
            break;
        }
        break;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        bExecute = 0;
        if (g_bBindingAnyButtonPressed) {
            g_hEscapeDownButton = 0;
            g_hReturnDownButton = 0;
            g_hSpaceDownButton = 0;
            g_bBindingAnyButtonPressed = 0;
        }
        if (g_nDialogCursorDepth) {
            HandleDialogKeyboard(hWnd, nMessage, nKey);
        } else {
            switch (nKey) {
            case VK_RETURN:
                hPressed = g_hReturnDownButton;
                g_hReturnDownButton = 0;
                bExecute = hWnd == hPressed;
                break;
            case VK_SHIFT:
                g_bScreenShiftHeld = 0;
                break;
            case VK_ESCAPE:
                if (hWnd == g_hEscapeDownButton) {
                    for (nControl = g_nDialogControlBase; nControl <= g_nDialogLastControl; ++nControl) {
                        if (g_apDialogControls[nControl]->dwFlags & CONTROL_CANCEL) {
                            pControl = g_apDialogControls[nControl];
                            bExecute = 1;
                            break;
                        }
                    }
                }
                g_hEscapeDownButton = 0;
                break;
            case VK_SPACE:
                hPressed = g_hSpaceDownButton;
                g_hSpaceDownButton = 0;
                bExecute = hWnd == hPressed;
                break;
            case VK_SNAPSHOT:
                CaptureScreen();
                break;
            case VK_F1: case VK_F2: case VK_F3: case VK_F4:
            case VK_F5: case VK_F6: case VK_F7: case VK_F8:
                if (g_bIsNetworkHost | g_bHasJoinedNetwork) {
                    SelectRiderSlot(nKey - VK_F1);
                } else if (g_dwCurrentScreen == MENU_SCREEN_CHAT_MESSAGES) {
                    HandleDialogCommand(g_apDialogControls[nKey - VK_F1]);
                }
                break;
            case VK_F9:
                if ((g_bIsNetworkHost | g_bHasJoinedNetwork) && !g_bPopupBoxVisible) {
                    SelectRiderSlot(nKey - VK_F1);
                }
                break;
            }
        }
        if (bExecute) HandleDialogCommand(pControl);
        break;
    case WM_CHAR:
    case WM_SYSCHAR:
        if (g_nDialogCursorDepth) {
            HandleDialogKeyboard(hWnd, nMessage, nKey);
            break;
        }
        switch (nKey) {
        case '+':
            if (!g_nSplashScrollStep) g_nSplashScrollStep = 1;
            else if (g_nSplashScrollStep < 32) g_nSplashScrollStep *= 2;
            // Retail falls through with artwork index '+' - '0', a signed byte -5.
        case '0': case '1': case '2': case '3': case '4': case '5': case '6':
            RestoreBackBuffer(GetResultScreenArtName(0, g_dwCurrentScreen, nKey - '0'), g_pBackBuffer);
            RefreshDialogFocus(0);
            RefreshDialogMessage();
            break;
        case '-':
            if (g_nSplashScrollStep) g_nSplashScrollStep >>= 1;
            break;
        case 'A': case 'a':
            g_bAlternateArtwork = !g_bAlternateArtwork;
            if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &scratch.hKey)) {
                RegSetValueEx(scratch.hKey, "AlternateArtwork", 0, REG_BINARY, &g_bAlternateArtwork, 1);
                RegCloseKey(scratch.hKey);
            }
            if (g_dwCurrentScreen == MENU_SCREEN_TRACKS || g_dwCurrentScreen == MENU_SCREEN_NETWORK_TRACKS ||
                g_dwCurrentScreen == MENU_SCREEN_BULLETIN) {
                RestoreBackBuffer(GetSceneName(g_dwCurrentScreen, g_pFocusedDialogItem), g_pBackBuffer);
                RefreshDialogFocus(0);
                RefreshDialogMessage();
            }
            break;
        case 'V': case 'v':
            if (g_dwCurrentScreen != MENU_SCREEN_CREDITS && g_dwCurrentScreen != MENU_SCREEN_END_CREDITS) {
                ShowErrorMessage(g_szEmpty, "%s", rr95_build_version_text());
            }
            break;
        }
        break;
    case WM_MOUSEMOVE:
        GetCursorPos(&scratch.point);
        if (scratch.point.x != g_LastCursorScreenPos.x || scratch.point.y != g_LastCursorScreenPos.y) {
            g_LastCursorScreenPos = scratch.point;
            if (g_pFocusedDialogItem && g_pFocusedDialogItem->hWnd != hWnd) SetFocus(hWnd);
        }
        break;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN:
        if (!g_nDialogCursorDepth) {
            g_hMousePressedWindow = hWnd;
            SetFocus(hWnd);
        }
        break;
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP:
        if (!g_nDialogCursorDepth && hWnd == g_hMousePressedWindow) HandleDialogCommand(pControl);
        break;
    default:
        nResult = DefWindowProc(hWnd, nMessage, nKey, lParam);
        break;
    }
    return nResult;
}
#undef NAV_LEFT
#undef NAV_RIGHT
#undef NAV_UP
#undef NAV_DOWN
#undef NAV_NEXT
#undef NAV_PREVIOUS



// HandleDialogCommand @ 0x00423200 -- __fastcall(ECX = control).
// Callbacks receive the control in ECX and return the next screen, overriding nNextScreen.
// FUNCTION: ROADRASH 0x00423200
void __fastcall HandleDialogCommand(MenuControl *pControl)
{
    int nScreen;

    if (pControl->pCallback) {
        nScreen = ((MenuCallback)pControl->pCallback)(pControl);
    } else {
        nScreen = pControl->nNextScreen;
    }
    if (nScreen) SwitchScreen(nScreen);
}

extern HFONT g_hFontControlText;
// SetControlFont @ 0x00423220 -- __fastcall(ECX = window); no redraw requested.
// FUNCTION: ROADRASH 0x00423220
void __fastcall SetControlFont(HWND hWnd)
{
    SendMessage(hWnd, WM_SETFONT, (WPARAM)g_hFontControlText, 0);
}

// IsRaceActive @ 0x00423240 -- __cdecl; only AL is the return value.
// Follows SetControlFont @ 0x00423220, not the earlier dialog-cursor helpers.
// FUNCTION: ROADRASH 0x00423240
char IsRaceActive(void)
{
    if (g_dwCurrentScreen > 0 && g_dwCurrentScreen < 6) {
        return 1;
    }
    return 0;
}

#include "RACEFADE.H"
#include "KEYCOMMAND.H"
#include "SPLASH.H"

extern int g_nRestroomControlCount, g_nJukeboxControlCount;
extern int g_nCountdownRemaining, g_nCountdownStart, g_nGameRaceState, g_dwPendingNextScreen;
extern DWORD g_dwGameMode, g_dwFlatPolygonMask;
extern BYTE g_bOpponentList, g_bDemoMode, g_bRefreshingDialogFocus, g_bLoadingFinishedFlags, g_bDirtyScreenFlags;
extern BYTE g_bRaceMessageIsPinned, g_bSkipJoystickButtonsUp;
extern signed char g_bMiniDash, g_bChatState;
extern char g_szChatDraftText[60], g_szHudRaceMessage[256], g_szDlgMessage[128], g_szChatLog[512];
extern char g_szDynamicText[512], g_szEmptyTimeText[], *g_pVersionString, g_szTextInputBuffer[82];
void AnimateSplashScreen(void);
int __stdcall HandleMusicChangeMessage(int nMessage, WPARAM wGroup, LPARAM lTrack);
int __cdecl PauseGameLoop(int bChoice, const char *pszFormat, ...);

extern int g_nInputControlCount;
extern int g_nManoControlCount;
extern int g_nQuickChatControlCount;
extern int g_nGraphicsControlCount;
extern BYTE g_bCtrlHeld;
extern BYTE g_bAltHeld;
extern HHOOK g_hAltTabKeyboardHook;
extern HWND g_hJoyPressedWindow;
extern BYTE g_bRaceShiftHeld;
extern BYTE g_bSnapshotRequest;

enum {
    ROOT_SCREEN_EXIT = 6, ROOT_RACE_ACTIVE = 1, ROOT_RACE_ABANDONED = 5,
    ROOT_DEMO_TIMER = 9,
    ROOT_INFO_MESSAGE = 100, ROOT_INFO_HUD = 101, ROOT_INFO_TRACK = 102,
    ROOT_REFRESH_FOCUS = 1, ROOT_SWITCH_SCREEN = 2,
    ROOT_ALTDOWN = 0x20000000,
    ROOT_TEXT_QUIT = 316, ROOT_TEXT_PAUSED = 317, ROOT_TEXT_VERSION = 380, ROOT_TEXT_STILL_RACING = 430,
    ROOT_CHAT_CURSOR = '|', ROOT_DASH_LAST = 2, ROOT_JOY_REPEAT = 8
};

// KeyboardHookProc @ 0x00423260 -- __stdcall(code, key, flags), RET 12.
// Only nonnegative Alt-Tab notifications are consumed; every other code chains.
// FUNCTION: ROADRASH 0x00423260
LRESULT CALLBACK KeyboardHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode >= 0 && wParam == VK_TAB && (lParam & ROOT_ALTDOWN)) return 1;
    return CallNextHookEx(g_hAltTabKeyboardHook, nCode, wParam, lParam);
}

// RashRootWndProc @ 0x004232a0 -- __stdcall(HWND, message, key, data), RET 16.
// The race screen range has its own message switch, with screen 6 swallowing all
// messages. Outside that range, unhandled messages pass through HandleMusicChangeMessage
// and DefWindowProc, including the WM_NCCREATE that admits the root window.
// FUNCTION: ROADRASH 0x004232a0
LRESULT CALLBACK RashRootWndProc(HWND hWnd, UINT nMsg, WPARAM wParam, LPARAM lParam)
{
    LRESULT lResult = 0;
    int nIndex;
    WPARAM nHorizontal, nVertical;
    LPDIRECTDRAWSURFACE pSurface;

    if (g_dwCurrentScreen && g_dwCurrentScreen <= ROOT_SCREEN_EXIT) {
        if (g_dwCurrentScreen != ROOT_SCREEN_EXIT) {
            switch (nMsg) {
            case WM_KEYDOWN:
            case WM_SYSKEYDOWN:
                rr95_race_pause_keydown(wParam, lParam); switch (wParam) {
                case VK_SHIFT: g_bRaceShiftHeld = 1; break;
                case VK_CONTROL: g_bCtrlHeld = 1; break;
                case VK_MENU: g_bAltHeld = 1; break;
                }
                break;
            case WM_KEYUP:
            case WM_SYSKEYUP:
                if (g_bChatEntryActive) break;
                if (rr95_cd_player_key_up(wParam)) break; if (rr95_race_pause_root(wParam)) break; if (wParam == VK_ESCAPE) {
                    if (g_bChatEscapeConsumed) { g_bChatEscapeConsumed = 0; break; }
                    if (g_nCountdownStart == g_nCountdownRemaining) break;
                    if (!g_dwGameMode || g_bRaceMessageIsPinned || g_nGameRaceState != ROOT_RACE_ACTIVE) {
                        g_bRaceMessageIsPinned = 0;
                        PostQuitMessage(0);
                        if (g_nGameRaceState == ROOT_RACE_ACTIVE) g_nGameRaceState = ROOT_RACE_ABANDONED;
                    } else if (g_dwGameMode == GAME_MODE_NETWORK) {
                        g_bRaceMessageIsPinned = 1;
                        strcpy(g_szHudRaceMessage,
                               g_pLocaleStrings[g_bIsNetworkHost ? ROOT_TEXT_STILL_RACING : ROOT_TEXT_QUIT]);
                    } else if (PauseGameLoop(1, g_pLocaleStrings[ROOT_TEXT_QUIT]) == 1) {
                        PostQuitMessage(0);
                        if (g_nGameRaceState == ROOT_RACE_ACTIVE) g_nGameRaceState = ROOT_RACE_ABANDONED;
                    }
                    break;
                }
                // Retail tests the chat flag a second time here.
                if (g_bChatEntryActive) break;
                if (wParam == VK_SNAPSHOT) g_bSnapshotRequest = 1;
                else if (g_nGameRaceState == ROOT_RACE_ACTIVE && !rr95_race_pause_holds_message()) g_bRaceMessageIsPinned = 0;
                switch (wParam) {
                case VK_SHIFT: g_bRaceShiftHeld = 0; break;
                case VK_CONTROL: g_bCtrlHeld = 0; break;
                case VK_MENU: g_bAltHeld = 0; break;
                case VK_PAUSE:
                    if (g_nCountdownStart != g_nCountdownRemaining &&
                        (g_dwGameMode == GAME_MODE_THRASH || g_dwGameMode == GAME_MODE_BIG_GAME))
                        PauseGameLoop(0, g_pLocaleStrings[ROOT_TEXT_PAUSED]);
                    break;
                case VK_PRIOR:
                case VK_NUMPAD9: g_bOpponentListScroll = -1; break;
                case VK_NEXT:
                case VK_NUMPAD3: g_bOpponentListScroll = 1; break;
                case VK_HOME:
                case VK_NUMPAD7: g_bOpponentListScroll = 0; break;
                case 'V':
                    if ((int)g_dwGameMode < GAME_MODE_NETWORK)
                        PauseGameLoop(0, "%s", rr95_build_version_text());
                    break;
                case VK_F1: case VK_F2: case VK_F3: case VK_F4:
                case VK_F5: case VK_F6: case VK_F7: case VK_F8:
                    if (g_bHasJoinedNetwork | g_bIsNetworkHost) SelectRiderSlot(wParam - VK_F1);
                    break;
                case VK_F9:
                    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
                        g_bChatEntryActive = 1;
                        g_pChatCursor = g_szChatDraftText;
                        g_szChatDraftText[0] = ROOT_CHAT_CURSOR;
                    }
                    break;
                case VK_F10:
                    if (g_bCtrlHeld) {
                        if (++g_bChatState > ROOT_DASH_LAST) g_bChatState = 0;
                    } else if (++g_bMiniDash > ROOT_DASH_LAST) g_bMiniDash = 0;
                    break;
                }
                break;
            case WM_CHAR:
            case WM_SYSCHAR:
                if (g_bChatEntryActive) {
                    switch (wParam) {
                    case VK_BACK:
                        if (g_pChatCursor > g_szChatDraftText) {
                            *g_pChatCursor = 0;
                            *--g_pChatCursor = ROOT_CHAT_CURSOR;
                        }
                        break;
                    case VK_RETURN:
                        *g_pChatCursor = 0;
                        SendRiderPacket(g_szChatDraftText);
                        g_bChatEntryActive = 0;
                        memset(g_szChatDraftText, 0, sizeof(g_szChatDraftText));
                        break;
                    case VK_ESCAPE:
                        g_bChatEscapeConsumed = 1;
                        g_bChatEntryActive = 0;
                        memset(g_szChatDraftText, 0, sizeof(g_szChatDraftText));
                        break;
                    default:
                        if (g_pChatCursor < g_szChatDraftText + sizeof(g_szChatDraftText) - 1) {
                            *g_pChatCursor++ = (char)wParam;
                            *g_pChatCursor = ROOT_CHAT_CURSOR;
                        }
                        break;
                    }
                } else {
                    DispatchKeyCommand((char)wParam);
                    switch (wParam) {
                    case '+':
                        if (g_dwFlatPolygonMask > 0x10) g_dwFlatPolygonMask = (g_dwFlatPolygonMask & ~0x10U) >> 1;
                        break;
                    case '-':
                        if (g_dwFlatPolygonMask < 0x40) g_dwFlatPolygonMask = (g_dwFlatPolygonMask | 8) * 2;
                        break;
                    case '/': g_bOpponentListScroll = 0; g_bOpponentList = !g_bOpponentList; break;
                    }
                }
                break;
            default:
                lResult = DefWindowProc(hWnd, nMsg, wParam, lParam);
            }
        }
    } else {
        switch (nMsg) {
        case WM_CREATE:
            g_aMenuScreens[MENU_SCREEN_RESTROOM].nCount = g_nRestroomControlCount;
            g_aMenuScreens[MENU_SCREEN_JUKEBOX].nCount = g_nJukeboxControlCount;
            g_aMenuScreens[MENU_SCREEN_INPUT].nCount = g_nInputControlCount;
            g_aMenuScreens[MENU_SCREEN_GRAPHICS].nCount = g_nGraphicsControlCount;
            g_aMenuScreens[MENU_SCREEN_MANO].nCount = g_nManoControlCount;
            g_aMenuScreens[MENU_SCREEN_CHAT_MESSAGES].nCount = g_nQuickChatControlCount;
            for (nIndex = 0; nIndex < DIALOG_WINDOW_COUNT; ++nIndex) {
                g_ahDlgWindows[nIndex] = CreateWindowEx(WS_EX_TRANSPARENT, "RashButton", 0,
#if defined(_WIN64)
                    WS_CHILD | WS_VISIBLE | WS_DISABLED, 0, 0, 0, 0, hWnd, (HMENU)(INT_PTR)nIndex, 0, 0);
#else
                    WS_CHILD | WS_VISIBLE | WS_DISABLED, 0, 0, 0, 0, hWnd, (HMENU)nIndex, 0, 0);
#endif
                SetWindowWord(g_ahDlgWindows[nIndex], 0, (WORD)nIndex);
            }
            g_hPopupMessageWindow = CreateWindowEx(WS_EX_TRANSPARENT, "RashInfo", 0,
                WS_CHILD | WS_VISIBLE | WS_DISABLED, 0, 0, 0, 0, hWnd, (HMENU)ROOT_INFO_MESSAGE, 0, 0);
            g_dwHudWindow = CreateWindowEx(WS_EX_TRANSPARENT, "RashInfo", 0,
                WS_CHILD | WS_VISIBLE | WS_DISABLED, 0, 0, 0, 0, hWnd, (HMENU)ROOT_INFO_HUD, 0, 0);
            g_dwTrackNameWindow = CreateWindowEx(WS_EX_TRANSPARENT, "RashInfo", 0,
                WS_CHILD | WS_VISIBLE | WS_DISABLED, 0, 0, 0, 0, hWnd, (HMENU)ROOT_INFO_TRACK, 0, 0);
            g_hPaintUpdateRegion = CreateRectRgn(0, 0, 1, 1);
            g_dwPendingNextScreen = MENU_SCREEN_STREET;
            g_pLocaleStrings[184] = g_szTextInputBuffer;
            g_pLocaleStrings[1] = g_szDynamicText;
            g_pLocaleStrings[239] = g_szDlgMessage;
            g_pLocaleStrings[375] = g_szChatLog;
            g_hFontPopupMessageLarge = CreateFont(72, 0, 0, 0, 0, 0, 0, 0, 0, OUT_TT_PRECIS, 0, 0, 4, "Badloc");
            g_pFontPrimary = CreateFont(32, 0, 0, 0, 0, 0, 0, 0, 0, OUT_TT_PRECIS, 0, 0, 4, "Futura Condensed Regular");
            g_pFontItemBold = CreateFont(24, 0, 0, 0, 0, 0, 0, 0, 0, OUT_TT_PRECIS, 0, 0, 4, "Futura Condensed Bold");
            g_hFontQualifiedStamp = CreateFont(42, 0, 0, 0, 0, 0, 0, 0, 0, OUT_TT_PRECIS, 0, 0, 4, "Badloc");
            g_hFontSchmoozeText = CreateFont(36, 0, 0, 0, 0, 0, 0, 0, 0, OUT_TT_PRECIS, 0, 0, 4, "Futura Condensed Regular");
            g_hFontAltText = CreateFont(24, 0, 0, 0, 0, 0, 0, 0, 0, OUT_TT_PRECIS, 0, 0, 4, "Futura Condensed Demi Regular");
            g_hFontControlText = CreateFont(16, 0, 0, 0, FW_NORMAL, 0, 0, 0, 0, OUT_TT_PRECIS, 0, 0, 0x24, "MS Sans Serif");
            g_pFontHeader = CreateFont(18, 0, 0, 0, FW_BOLD, 0, 0, 0, 0, OUT_TT_PRECIS, 0, 0, 5, "New Courier Bold");
            g_pFontSmallArial = CreateFont(15, 0, 0, 0, 0, 0, 0, 0, 0, OUT_TT_PRECIS, 0, 0, 4, "Arial");
            g_pFontShadow = CreateFont(18, 0, 0, 0, FW_NORMAL, 0, 0, 0, SYMBOL_CHARSET, OUT_TT_PRECIS, 0, 0, 4, "Wingdings");
            g_szEmptyTimeText[strlen(g_pLocaleStrings[143])] = 0;
            CaptureJoystick(hWnd, 0);
            g_hAltTabKeyboardHook = SetWindowsHookEx(WH_KEYBOARD, KeyboardHookProc, 0, 0);
            break;
        case WM_DESTROY:
            DeleteObject(g_hPaintUpdateRegion);
            ReleaseJoystick(0);
            PostQuitMessage(ROOT_SCREEN_EXIT);
            UnhookWindowsHookEx(g_hAltTabKeyboardHook);
            break;
        case WM_SETFOCUS:
            if (g_pFocusedDialogItem) SetFocus(g_pFocusedDialogItem->hWnd);
            break;
        case WM_PAINT:
            if (!g_bRefreshingDialogFocus) PaintDialogWindow(hWnd);
            if (g_dwCurrentScreen == MENU_SCREEN_LOADING && g_bDirtyScreenFlags == g_bLoadingFinishedFlags)
                HandleDialogCommand(&g_LoadingControl);
            if (g_bReshowDialogOnPaint) {
                g_bReshowDialogOnPaint = 0;
                ShowWindow(g_hActiveDialog, SW_SHOWNORMAL);
                ShowCursor(1);
            }
            break;
        case WM_SYSCOMMAND:
            if (wParam == SC_RESTORE) {
                ShowWindow(hWnd, SW_RESTORE);
                ShowCursor(0);
                ShowWindow(g_hActiveDialog, SW_HIDE);
                g_bReshowDialogOnPaint = 1;
            }
            break;
        case WM_TIMER:
            switch (wParam) {
            case SPLASH_TIMER:
                AnimateSplashScreen();
                break;
            case ROOT_DEMO_TIMER:
                KillTimer(hWnd, wParam);
                g_bAttractRaceTurn = !g_bAttractRaceTurn;
                if (g_bAttractRaceTurn) {
                    if (++g_nAttractCourse == COURSE_COUNT + 1) g_nAttractCourse = 1;
                    ResetRaceResults(g_nAttractCourse);
                    g_bDemoMode = 1;
                    RestoreBackBuffer("Postcard", 0);
                    pSurface = g_pBackBuffer;
                    RestoreBackBuffer(GetSceneName(MENU_SCREEN_BULLETIN, g_trackPickerControls + g_nAttractCourse - 1), pSurface);
                    SwitchScreen(MENU_SCREEN_LOADING);
                } else {
                    PlayVideoClip(rand() % 2 ? "Jessie" : "Duel", 0, 4);
                    SwitchScreen(MENU_SCREEN_MAIN);
                }
                break;
            }
            break;
        case WM_MOUSEMOVE:
            GetCursorPos(&g_LastCursorScreenPos);
            break;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
            g_hMousePressedWindow = hWnd;
            switch (g_dwCurrentScreen) {
            case MENU_SCREEN_CREDITS: case MENU_SCREEN_SCHMOOZE:
            case MENU_SCREEN_WRECK: case MENU_SCREEN_BUST: case MENU_SCREEN_WIN:
            case MENU_SCREEN_LOSE: case MENU_SCREEN_LEVEL: case MENU_SCREEN_RESULT_MESSAGE:
            case MENU_SCREEN_RESULTS: case MENU_SCREEN_END_CREDITS:
                HandleDialogCommand(g_apDialogControls[0]);
                break;
            }
            break;
        case MM_JOY1MOVE:
            if (!g_pFocusedDialogItem) break;
            nVertical = nHorizontal = 0;
            switch (LOWORD(lParam) >> 14) {
            case 0: nHorizontal = VK_LEFT; break;
            case 3: nHorizontal = VK_RIGHT; break;
            }
            switch (HIWORD(lParam) >> 14) {
            case 0: nVertical = VK_UP; break;
            case 3: nVertical = VK_DOWN; break;
            }
            if (nHorizontal) {
                rr95_menu_nav_joy_tick(&g_nMenuJoyRepeatX, nHorizontal, 0);
                if (g_nMenuJoyRepeatX == 1) SendMessage(g_pFocusedDialogItem->hWnd, WM_KEYDOWN, nHorizontal, 0);
            } else g_nMenuJoyRepeatX = 0;
            if (nVertical) {
                rr95_menu_nav_joy_tick(&g_nMenuJoyRepeatY, nVertical, 1);
                if (g_nMenuJoyRepeatY == 1) SendMessage(g_pFocusedDialogItem->hWnd, WM_KEYDOWN, nVertical, 0);
            } else g_nMenuJoyRepeatY = 0;
            break;
        case MM_JOY1BUTTONDOWN:
            if (g_pFocusedDialogItem) g_hJoyPressedWindow = g_pFocusedDialogItem->hWnd;
            break;
        case MM_JOY1BUTTONUP:
            if (g_bSkipJoystickButtonsUp) g_bSkipJoystickButtonsUp = 0;
            else if (g_pFocusedDialogItem && g_pFocusedDialogItem->hWnd == g_hJoyPressedWindow)
                if (!rr95_display_menu_pad_blocked(g_pFocusedDialogItem)) HandleDialogCommand(g_pFocusedDialogItem);
            g_hJoyPressedWindow = 0;
            break;
        case WM_USER:
            switch (wParam) {
            case ROOT_REFRESH_FOCUS:
                RefreshDialogFocus(0);
                break;
            case ROOT_SWITCH_SCREEN:
                SwitchScreen(lParam);
                break;
            default:
                RenderDialogItem((MenuControl *)wParam, (MenuControl *)lParam);
            }
            break;
        default:
            lResult = HandleMusicChangeMessage(nMsg, wParam, lParam);
            if (lResult) lResult = DefWindowProc(hWnd, nMsg, wParam, lParam);
        }
    }
    return lResult;
}

#include "MUSICMSG.H"

enum { MUSIC_CONTROL_TEXT = 0x400, MUSIC_TEXT_MASK = 0x20f00 };

extern UINT g_auMusicMessageIds[10];

// HandleMusicChangeMessage @ 0x00424080 -- __stdcall(message, group, track), RET 12; no HWND argument.
// Consumes the registered music-change notification,
// persists two REG_BINARY dwords and refreshes the focused control's track text.
// FUNCTION: ROADRASH 0x00424080
int __stdcall HandleMusicChangeMessage(int nMessage, WPARAM wGroup, LPARAM lTrack)
{
    HKEY hKey;

    if ((UINT)nMessage == g_auMusicMessageIds[MUSIC_MSG_NEW_SONG]) {
        g_nSelectedMusicGroup = wGroup;
        g_dwCurrentSongIndex = lTrack;
        if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hKey)) {
            RegSetValueEx(hKey, "Group", 0, REG_BINARY, (BYTE *)&g_nSelectedMusicGroup, sizeof(g_nSelectedMusicGroup));
            RegSetValueEx(hKey, "Track", 0, REG_BINARY, (BYTE *)&g_dwCurrentSongIndex, sizeof(g_dwCurrentSongIndex));
            RegCloseKey(hKey);
        }
        if (g_pFocusedDialogItem && (g_pFocusedDialogItem->dwFlags & MUSIC_CONTROL_TEXT))
            BuildStatusLineText(g_pFocusedDialogItem->dwFlags & MUSIC_TEXT_MASK);
        return 0;
    }
    return 1;
}

extern HINSTANCE g_hInstance;
BYTE GetPoolArenaEnabled(void);
void __fastcall SetPoolArenaEnabled(BYTE);
char **__fastcall LoadLocalizedStrings(HINSTANCE, UINT, char **);

extern HRGN g_hSplashScrollTextClipRegion;
extern char **g_pSplashScrollStringTable;
extern char *g_szSplashScrollStringBuffer;
extern BYTE g_bSplashScrollingInProgress;
extern int g_nSplashScrollY, g_nSplashLineFirst, g_nSplashTextTickCount;
extern DWORD g_dwSplashLineFormat;

enum { END_CREDITS_STRINGS = 2000 };

// ShowSplashScreen @ 0x00424140 -- __fastcall(ECX = localized string base).
// Preserve the raw arena-enable byte around string allocation: credits own heap
// allocations, not race-arena allocations. Timer 7 is consumed by RashRootWndProc.
// This does not reset g_nSplashTextTickCount; its existing value controls the initial delay.
// FUNCTION: ROADRASH 0x00424140
void __fastcall ShowSplashScreen(UINT nBaseId)
{
    BYTE bArena = GetPoolArenaEnabled();

    ShowCursor(0);
    SetPoolArenaEnabled(0);
    g_pSplashScrollStringTable = LoadLocalizedStrings(g_hInstance, nBaseId, &g_szSplashScrollStringBuffer);
    SetPoolArenaEnabled(bArena);
    g_hSplashScrollTextClipRegion = CreateRectRgnIndirect(&g_SplashClipRect);
    g_bSplashScrollingInProgress = 0;
    g_nSplashLineFirst = 1;
    if (nBaseId == END_CREDITS_STRINGS) {
        g_nSplashScrollY = 456;
        g_dwSplashLineFormat = 0x4871;
    } else {
        g_nSplashScrollY = 48;
        g_dwSplashLineFormat = 0x48f0;
    }
    SetTimer(g_dwMainWindow, SPLASH_TIMER, 15, 0);
}


// CloseSplashScreen @ 0x004241e0 -- __fastcall(ECX = credits control).
// The EAX returned by AdvanceLevelOrGetModeScreen reaches HandleDialogCommand as the
// next screen. The freed globals are not cleared.
// FUNCTION: ROADRASH 0x004241e0
DWORD __fastcall CloseSplashScreen(MenuControl *pControl)
{
    KillTimer(g_dwMainWindow, SPLASH_TIMER);
    DeleteObject(g_hSplashScrollTextClipRegion);
    free(g_szSplashScrollStringBuffer);
    free(g_pSplashScrollStringTable);
    ShowCursor(1);
    return AdvanceLevelOrGetModeScreen(pControl);
}

void __fastcall DrawSplashText(int nX, int nY, int nWidth, int nLineHeight);

enum { SPLASH_WIDTH = 640, SPLASH_LINE_HEIGHT = 24,
       SPLASH_LAST_LINE = 20, SPLASH_SHADOW = 2 };



// AnimateSplashScreen @ 0x00424230 -- __cdecl; timer 7 restores and blits all three surfaces.
// The first two ticks rearm the timer before the reentry gate. Text scroll and
// end-command dispatch occur after presentation, including a failed text DC acquisition.
// FUNCTION: ROADRASH 0x00424230
void AnimateSplashScreen(void)
{
    if (g_nSplashTextTickCount < 2) {
        KillTimer(g_dwMainWindow, SPLASH_TIMER);
        SetTimer(g_dwMainWindow, SPLASH_TIMER, g_nSplashTextTickCount == 0 ? 1500 : 15, 0);
        ++g_nSplashTextTickCount;
    }
    if (!g_bSplashScrollingInProgress) {
        g_bSplashScrollingInProgress = 1;
        RestoreLostSurface(g_pOverlaySurface);
        RestoreLostSurface(g_pBackBuffer);
        RestoreLostSurface(g_pMenuFrontSurface);
        IDirectDrawSurface_BltFast(g_pOverlaySurface, 0, 0, g_pBackBuffer, 0, DDBLTFAST_WAIT);
        DrawSplashText(0, g_nSplashScrollY, SPLASH_WIDTH, SPLASH_LINE_HEIGHT);
        IDirectDrawSurface_BltFast(g_pMenuFrontSurface, 0, 0, g_pOverlaySurface, 0, DDBLTFAST_WAIT);
        g_nSplashScrollY -= g_nSplashScrollStep;
        if (g_nSplashScrollY <= -SPLASH_LINE_HEIGHT) {
            g_nSplashScrollY = 0;
            ++g_nSplashLineFirst;
            if (!g_pSplashScrollStringTable[g_nSplashLineFirst]) HandleDialogCommand(&g_SplashControl);
        }
        g_bSplashScrollingInProgress = 0;
    }
}

// DrawSplashText @ 0x00424340 -- __fastcall(ECX = x, EDX = y), width and line height on stack, RET 8.
// The upper string pointer is inclusive.
// FUNCTION: ROADRASH 0x00424340
void __fastcall DrawSplashText(int nX, int nY, int nWidth, int nLineHeight)
{
    HDC hDc;
    RECT rect;
    COLORREF (WINAPI *pfnSetColor)(HDC, COLORREF);
    char **ppText, **ppEnd;
    COLORREF color;
    int (WINAPI *pfnDrawText)(HDC, LPTSTR, int, LPRECT, UINT, LPDRAWTEXTPARAMS);

    if (!IDirectDrawSurface_GetDC(g_pOverlaySurface, &hDc)) {
        rect.left = nX;
        rect.top = nY;
        rect.right = nX + nWidth;
        rect.bottom = nY + nLineHeight;
        ppText = g_pSplashScrollStringTable + g_nSplashLineFirst;
        ppEnd = ppText + SPLASH_LAST_LINE;
        SetBkMode(hDc, TRANSPARENT);
        SelectObject(hDc, g_pFontItemBold);
        SelectObject(hDc, g_hSplashScrollTextClipRegion);
        if (ppText <= ppEnd) {
            pfnSetColor = SetTextColor;
            pfnDrawText = DrawTextEx;
            do {
                if (!*ppText) break;
                pfnSetColor(hDc, RGB(0, 0, 0));
                pfnDrawText(hDc, *ppText + 1, -1, &rect, g_dwSplashLineFormat, &g_SplashTextParams);
                OffsetRect(&rect, -SPLASH_SHADOW, -SPLASH_SHADOW);
                switch (**ppText) {
                case 'G': color = RGB(0xa0, 0xa0, 0xa0); break;
                default: color = RGB(0xde, 0xff, 0xf0); break;
                case 'O': color = RGB(0xff, 0x64, 0x32); break;
                case 'R': color = RGB(0xff, 0, 0); break;
                case 'Y': color = RGB(0xe1, 0xe1, 0x80); break;
                }
                pfnSetColor(hDc, color);
                pfnDrawText(hDc, *ppText + 1, -1, &rect, g_dwSplashLineFormat, &g_SplashTextParams);
                OffsetRect(&rect, SPLASH_SHADOW, nLineHeight + SPLASH_SHADOW);
                ++ppText;
            } while (ppText <= ppEnd);
        }
        IDirectDrawSurface_ReleaseDC(g_pOverlaySurface, hDc);
    }
}
