// NETGLOBALS.C/TRAFFIC.C's uninitialized globals, in retail's order.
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
#include "../NETSTAGE.H"

// GLOBAL: ROADRASH 0x004c1274
ObjList *g_pHazardActorPool;
// GLOBAL: ROADRASH 0x004c1278
DWORD g_dwNextHazardActorNum;
// GLOBAL: ROADRASH 0x004c1280
RaceStatePacket g_abNetHazardRecords[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004c1340
RaceStatePacket g_abNetTrafficRecords[NETWORK_CLIENT_COUNT];
