// CHATKEY.C/CHATTEXT.C/NETTICK.C/RACETERM.C/RACEWIRE.C/ROSTERDATA.CPP/SESSION.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include "../NETSESSION.H"
#include <string.h>
#include "../SESSIONMSG.H"
#include "../RACEWIRE.H"
#include "../RACERFLOW.H"
#include <stdarg.h>
#include <stdio.h>
#include "../MENU.H"
#include "../CHATSTATE.H"
#include "../MENUINPUT.H"
#include "../LOBBY.H"
#include "../PHONEBOOK.H"

// GLOBAL: ROADRASH 0x004972d0
BYTE g_bDialogTimerActive;
// GLOBAL: ROADRASH 0x004972d8
BYTE g_abClientRaceFinished[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004972e0
BYTE g_bPeerConnected;
// GLOBAL: ROADRASH 0x004972e8
WORD g_awClientAddressPorts[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004972f8
int g_nChatLogLines;
// GLOBAL: ROADRASH 0x00497300
BYTE g_abSessionRoster[0x108];
// GLOBAL: ROADRASH 0x00497408
ChatRegistryState g_QuickChatRegistryState;
// GLOBAL: ROADRASH 0x004975f0
char g_szChatInput[60];
// GLOBAL: ROADRASH 0x0049762c
void (__fastcall *g_pfnLobbyPopupApplySelection)(int);
// GLOBAL: ROADRASH 0x00497630
BYTE g_bNetworkRaceEntered;
}
