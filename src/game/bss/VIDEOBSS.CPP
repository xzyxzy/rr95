// CHEATS.C/VIDEO.C's uninitialized globals, in retail's order.
extern "C" {
#include "../VIDEO.H"
#include "../RENDERDD.H"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../UIRENDER.H"
#include "../MUSICMSG.H"
#include "../MIXERUI.H"
#include "../SOUNDLOAD.H"
#include "../INPUT.H"
#include <windows.h>
#include "../SESSIONROSTER.H"
#include "../PHONEBOOK.H"

// GLOBAL: ROADRASH 0x0047e9b8
HWND g_hVideoWindow;
// GLOBAL: ROADRASH 0x0047e9bc
int g_nVideoDestTopOffset;
// GLOBAL: ROADRASH 0x0047e9c0
int g_nVideoPlayStarted;
// GLOBAL: ROADRASH 0x0047e9c8
MCI_DGV_RECT_PARMS g_VideoNaturalRect;
// GLOBAL: ROADRASH 0x0047e9dc
BYTE g_bVeldaarGangRiderNamesPending;
// GLOBAL: ROADRASH 0x0047e9e0
BYTE g_bCoursePackNamesPending;
// GLOBAL: ROADRASH 0x0047e9e4
BYTE g_bHonestPhilGangRiderNamesPending;
}
