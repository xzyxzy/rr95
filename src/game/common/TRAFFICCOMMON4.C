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

// The next traffic vehicle and hazard actor ids.
// GLOBAL: ROADRASH 0x004b7e98
int g_nTrafficCarNumber;
// GLOBAL: ROADRASH 0x004b7e9c
int g_nForwardSpawnPeriod;
