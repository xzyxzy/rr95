// DIALDRAW.C/DIALFOCUS.C/DIALARRANGE.C/DIALPAINT.C/DIALPROC.C/DRAWITEM.C/ROOTWINDOW.C/SCREENFLOW.C's uninitialized globals, in retail's order.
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
#include "../MENUINPUT.H"

#define CHARACTER_BIO_COUNT 8

// GLOBAL: ROADRASH 0x004961f0
int g_nDialogLastControl;
// GLOBAL: ROADRASH 0x004961f4
BYTE g_bScreenShiftHeld;
// GLOBAL: ROADRASH 0x004961f8
MenuControl *g_pFocusedDialogItem;
// GLOBAL: ROADRASH 0x004961fc
HFONT g_hFontControlText;
// GLOBAL: ROADRASH 0x00496200
BYTE g_bTrackPanelRepaintPending;
// GLOBAL: ROADRASH 0x00496204
HFONT g_pFontSmallArial;
// GLOBAL: ROADRASH 0x00496208
char g_aszRiderBios[CHARACTER_BIO_COUNT][256];
// GLOBAL: ROADRASH 0x00496a08
BYTE g_bRaceShiftHeld;
// GLOBAL: ROADRASH 0x00496a0c
BYTE g_bLoadingFinishedFlags;
// GLOBAL: ROADRASH 0x00496a10
HWND g_hMousePressedWindow;
}
