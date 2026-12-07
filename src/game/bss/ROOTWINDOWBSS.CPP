// DIALBASESTATE.CPP/DIALDRAW.C/DIALWINDOWSTATE.CPP/DRAWITEM.C/ROOTWINDOW.C's uninitialized globals, in retail's order.
extern "C" {
#include "../SCREENFLOW.H"
#include "../UIRENDER.H"
#include "../RACEFADE.H"
#include "../KEYCOMMAND.H"
#include <stdlib.h>
#include <string.h>
#include "../SPLASH.H"
#include <windows.h>
#include "../MENU.H"
#include "../SCREENSTATE.H"
#include <stdio.h>

// GLOBAL: ROADRASH 0x00496008
BYTE g_bCtrlHeld;
// GLOBAL: ROADRASH 0x0049600c
HFONT g_hFontPopupMessageLarge;
// GLOBAL: ROADRASH 0x00496010
HWND g_dwTrackNameWindow;
// GLOBAL: ROADRASH 0x00496014
BYTE g_bHudPanelRestoreDue;
// The dialog fonts and the message text.
// GLOBAL: ROADRASH 0x00496018
HFONT g_pFontPrimary;
// GLOBAL: ROADRASH 0x0049601c
HFONT g_pFontItemBold;
// GLOBAL: ROADRASH 0x00496020
int g_nDialogControlBase;
// GLOBAL: ROADRASH 0x00496028
HWND g_ahDlgWindows[DIALOG_WINDOW_COUNT];
// GLOBAL: ROADRASH 0x00496090
HWND g_dwHudWindow;
}
