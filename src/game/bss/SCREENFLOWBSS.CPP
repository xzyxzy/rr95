// Shared front-end dialog buffers, controls and splash state, in retail's order.
extern "C" {
#include <windows.h>
#include "../MENU.H"
#include "../SPLASH.H"
#include "../MENUINPUT.H"
#include <stdlib.h>
#include "../UIRENDER.H"
#include <malloc.h>
#include "../RESULT.H"
#include <stdio.h>
#include <string.h>

// GLOBAL: ROADRASH 0x00496a18
char g_szDynamicText[512];
// GLOBAL: ROADRASH 0x00496c18
int g_dwDialogControlCount;
// GLOBAL: ROADRASH 0x00496c1c
HRGN g_hSplashScrollTextClipRegion;
// GLOBAL: ROADRASH 0x00496c20
MenuControl *g_apDialogControls[DIALOG_WINDOW_COUNT];
// GLOBAL: ROADRASH 0x00496c88
char **g_pSplashScrollStringTable;
// GLOBAL: ROADRASH 0x00496c8c
char *g_szSplashScrollStringBuffer;
// GLOBAL: ROADRASH 0x00496c90
HWND g_hPopupMessageWindow;
// GLOBAL: ROADRASH 0x00496c94
int g_nPopupMessageEraseSkips;
// GLOBAL: ROADRASH 0x00496c98
char g_aszResultRowLines[RESULT_ROWS][64];
}
