// NETGLOBALS.C's uninitialized globals, in retail's order.
#include <windows.h>
#include <string.h>
#include "../NETSTAGE.H"

// GLOBAL: ROADRASH 0x004c1400
RaceStatePacket g_abNetRecvRiderPos[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c1580
RaceStatePacket g_abNetRecvEjection[RACER_SLOT_COUNT * NETWORK_EJECTION_RECORDS];
// GLOBAL: ROADRASH 0x004c1880
DWORD g_dwLatencyProbeFrame;
// GLOBAL: ROADRASH 0x004c1890
RaceStatePacket g_abNetSendDamage[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c1a10
RaceStatePacket g_abNetRecvRemount[RACER_SLOT_COUNT];
