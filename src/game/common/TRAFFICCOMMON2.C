// TRAFFIC.C's uninitialized globals, in retail's order.
#include <windows.h>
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

// GLOBAL: ROADRASH 0x004b7e88
int g_nOncomingSpawnGap;
// GLOBAL: ROADRASH 0x004b7e8c
signed char g_bTrafficSpeed;
