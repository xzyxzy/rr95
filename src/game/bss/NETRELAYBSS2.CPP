// NETGLOBALS.C/NETSTAGEQUEUE.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include "../NETSTAGE.H"
#include "../RACEWIRE.H"
#include "../RACESYNC.H"

// GLOBAL: ROADRASH 0x0049ad58
RaceStatePacket g_abNetRelayRacerStatusCopies[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x0049b958
RaceStatePacket g_abNetRelayEjections[RACER_SLOT_COUNT * NETWORK_EJECTION_RECORDS];
// GLOBAL: ROADRASH 0x0049bc58
BYTE g_abNetRelayDirtyCopState[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0049bc98
BYTE g_abNetBikeMountState[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x0049bca8
BYTE g_abNetQueueDirtyTraffic[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
}
