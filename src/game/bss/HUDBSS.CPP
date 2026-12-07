// HUD.C/RACENAME.C/RESTROOM.C's uninitialized globals, in retail's order.
extern "C" {
#include "../RESTROOM.H"
#include <string.h>
#include "../PHONEBOOK.H"
#include "../RESULT.H"
#include "../JUKEBOX.H"
#include "../LOBBY.H"
#include "../UIRENDER.H"
#include <stdio.h>
#include "../MUSICMSG.H"
#include "../GRAPHICSUI.H"
#include "../VIDEO.H"
#include <windows.h>
#include "../HUDDRAW.H"
#include "../HUDSTATE.H"
#include <stdlib.h>
#include "../MENU.H"
#include "../SAVEGAME.H"
#include "../NETSESSION.H"

// GLOBAL: ROADRASH 0x0049e088
char g_szJessieVideoLabel[32];
// GLOBAL: ROADRASH 0x0049e0a8
void (__fastcall *g_pfnPopupApply)(int);
// GLOBAL: ROADRASH 0x0049e0b0
HPEN g_ahNeedlePenByRes[2];
// GLOBAL: ROADRASH 0x0049e0b8
char g_szLocalPlayerName[40];
// GLOBAL: ROADRASH 0x0049e0e0
char g_szRivalName[40];
// GLOBAL: ROADRASH 0x0049e108
int g_nTachoNeedleAngle;
// GLOBAL: ROADRASH 0x0049e10c
int g_nSpeedReading;
// GLOBAL: ROADRASH 0x0049e110
struct HudGauges g_HudGaugeState;
// GLOBAL: ROADRASH 0x0049e120
int g_nShadowOffset;
}
