#include <windows.h>

// Retail leaves these 8 bytes untouched: no instruction or data refers to them. LINK drops a communal
// that nothing references, so the Makefile keeps this one with -INCLUDE:. Deleting this file and that
// flag moves every later global down.
BYTE g_abUnused4b7ea8[8];

// TRAFFIC.C's uninitialized globals, in retail's order.
#include "../RACEWIRE.H"
#include "../OBJPOOL.H"
#include "../TRAFFICART.H"
#include "../TRAFFICCONTROL.H"
#include "../ACTORNET.H"
#include "../LIGHTBUILD.H"
#include "../GAMEEVENT.H"
#include "../TRAFFICBUILD.H"
#include "../TRAFFICVIEW.H"
#include <stdlib.h>
#include <string.h>
#include "../NEARBYNET.H"

// GLOBAL: ROADRASH 0x004b7ea0
signed char g_bTrafficSpacingSetting;
// GLOBAL: ROADRASH 0x004b7ea4
int g_nForwardTrafficSpeed;
