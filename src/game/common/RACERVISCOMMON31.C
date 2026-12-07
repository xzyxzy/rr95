// RACERVIS.C/ROOTWINDOW.C's uninitialized globals, in retail's order.
#define RR_ANIMLOOK_CLIENT_RECORDS
#include <windows.h>
#include "../RACERVIS.H"
#include "../ANIMLOOK.H"
#include "../RACEWIRE.H"
#include "../RACERCONTROL.H"
#include <stdlib.h>
#include "../SKINBLIT.H"
#include "../ANIMIDS.H"
#include "../SCREENFLOW.H"
#include "../UIRENDER.H"
#include "../RACEFADE.H"
#include "../KEYCOMMAND.H"
#include <string.h>
#include "../SPLASH.H"

// GLOBAL: ROADRASH 0x004ba0f0
AnimFrame g_aCopAnimFFl[7];
// GLOBAL: ROADRASH 0x004ba17c
HWND g_hActiveDialog;
