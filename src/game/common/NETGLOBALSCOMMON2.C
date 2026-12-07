// NETGLOBALS.C's uninitialized globals, in retail's order.
#include <windows.h>
#include <string.h>
#include "../NETSTAGE.H"

// GLOBAL: ROADRASH 0x004c1b90
RaceStatePacket g_abNetQueueHazard[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004c2190
RaceStatePacket g_abNetRecvBikePos[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c2310
RaceStatePacket g_abNetSendInputRecords[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c2490
RaceStatePacket g_abNetSendRiderPos[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c2610
RaceStatePacket g_abNetSendEjection[RACER_SLOT_COUNT * NETWORK_EJECTION_RECORDS];
