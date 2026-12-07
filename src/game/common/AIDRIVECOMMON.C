// HUDDRAW.C/RACEWIRE.C/GAMEFREE.C/BIKEMOVE.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../POLYGON.H"
#include "../RENDERDD.H"
#include "../UIRENDER.H"
#include "../RACEFADE.H"
#include "../RACEWIRE.H"
#include "../RACERFLOW.H"
#include "../NETXMIT.H"
#include "../BIKEIMPACT.H"
#include "../ATTACKANIM.H"
#include "../SAVEGAME.H"
#include "../RACERSPEC.H"
#include "../RACERMOUNT.H"
#include "../GAMEEVENT.H"
#include "../ANIMCHAN.H"
#include "../TRAFFICVIEW.H"
#include "../CAMERAFRAME.H"
#include "../AISTEER.H"
#include <stdlib.h>
#include <string.h>

// GLOBAL: ROADRASH 0x004b7ec4
int g_dwRenderPitch;
// GLOBAL: ROADRASH 0x004b7ec8
int g_nHorizonHeight;
// GLOBAL: ROADRASH 0x004b7ecc
DWORD g_dwFrameCounter;
// GLOBAL: ROADRASH 0x004b7ed0
DWORD g_dwInputMask;
