// NETGLOBALS.C's uninitialized globals, in retail's order.
#include <windows.h>
#include <string.h>
#include "../NETSTAGE.H"

// GLOBAL: ROADRASH 0x004c2910
RaceStatePacket g_abNetQueueTrafficSnapshots[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004c2f10
RaceStatePacket g_abNetPaceRecords[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004c2fd0
RaceStatePacket g_abNetQueueLight[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004c35d0
RaceStatePacket g_abNetLightRecords[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004c3690
RaceStatePacket g_abNetRecvDamagePackets[RACER_SLOT_COUNT];
