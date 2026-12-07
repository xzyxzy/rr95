// NETGLOBALS.C's uninitialized globals, in retail's order.
#include <windows.h>
#include <string.h>
#include "../NETSTAGE.H"

// GLOBAL: ROADRASH 0x004c39a0
RaceStatePacket g_abNetSendRemount[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c3b20
DWORD g_dwNetTrafficPending;
// GLOBAL: ROADRASH 0x004c3b30
RaceStatePacket g_abNetSendBikePos[RACER_SLOT_COUNT];
