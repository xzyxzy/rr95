// OBJSCHED.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../OBJPOOL.H"
#include "../RACERFLOW.H"
#include "../RACECOLL.H"
#include "../CAMERAFRAME.H"
#include "../RENDERVIEW.H"
#include <stdlib.h>
#include <string.h>
#include "../TILENODE.H"
#include "../RACETRIPLE.H"

// GLOBAL: ROADRASH 0x004c3dfc
BYTE g_bPlayerHasFinished;
// GLOBAL: ROADRASH 0x004c3e00
DWORD g_dwCameraLift;
// GLOBAL: ROADRASH 0x004c3e04
DWORD g_dwCameraPullback;
// GLOBAL: ROADRASH 0x004c3e08
DWORD g_dwEntityBandFrame;
