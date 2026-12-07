// Shared network/save storage, in retail's order.
#include <windows.h>
#include "../MENUINPUT.H"
#include "../RENDERDD.H"
#include "../NETSESSION.H"
#include <string.h>
#include "../SESSIONMSG.H"
#include <ddraw.h>
#include "../MENU.H"
#include "../SAVEGAME.H"

// GLOBAL: ROADRASH 0x004b88e0
CRITICAL_SECTION g_NetSendLock;
// GLOBAL: ROADRASH 0x004b88f8
int g_nNetworkBikerMode;
// GLOBAL: ROADRASH 0x004b8900
char g_szSaveFilePath[MAX_PATH];
