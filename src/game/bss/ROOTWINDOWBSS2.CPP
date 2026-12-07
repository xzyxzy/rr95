// MENUPOP.C/ROOTWINDOW.C's uninitialized globals, in retail's order.
extern "C" {
#include "../SCREENFLOW.H"
#include "../UIRENDER.H"
#include "../RACEFADE.H"
#include "../KEYCOMMAND.H"
#include <stdlib.h>
#include <string.h>
#include "../SPLASH.H"
#include "../MENU.H"
#include "../MENUINPUT.H"

// GLOBAL: ROADRASH 0x00496094
HRGN g_hPaintUpdateRegion;
// GLOBAL: ROADRASH 0x00496098
BYTE g_bAltHeld;
// GLOBAL: ROADRASH 0x0049609c
HWND g_hPopupPreviousFocus;
}
