// DIALDRAW.C/DIALFOCUS.C/DIALARRANGE.C/DIALPAINT.C/DRAWITEM.C/ROOTWINDOW.C's uninitialized globals, in retail's order.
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

// GLOBAL: ROADRASH 0x004960a0
char g_szTrackDisplayBuf[128];
// GLOBAL: ROADRASH 0x00496120
POINT g_LastCursorScreenPos;
// GLOBAL: ROADRASH 0x00496128
BYTE g_bRefreshingDialogFocus;
// GLOBAL: ROADRASH 0x0049612c
HHOOK g_hAltTabKeyboardHook;
// GLOBAL: ROADRASH 0x00496130
BYTE g_bDirtyScreenFlags;
}
