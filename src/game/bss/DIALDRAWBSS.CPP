// DIALBLIT.C/DIALDRAW.C/DRAWITEM.C/ROOTWINDOW.C's uninitialized globals, in retail's order.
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

// GLOBAL: ROADRASH 0x00496138
DialogRegionData g_DialogRedrawRegion;
// GLOBAL: ROADRASH 0x004961d8
HWND g_hJoyPressedWindow;
// GLOBAL: ROADRASH 0x004961dc
HFONT g_pFontShadow;
// GLOBAL: ROADRASH 0x004961e0
HFONT g_pFontHeader;
// GLOBAL: ROADRASH 0x004961e4
HFONT g_hFontSchmoozeText;
}
