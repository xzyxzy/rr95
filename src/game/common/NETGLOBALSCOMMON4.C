// NETGLOBALS.C's uninitialized globals, in retail's order.
#include <windows.h>
#include <string.h>
#include "../NETSTAGE.H"

// GLOBAL: ROADRASH 0x004c3810
RaceStatePacket g_abNetRecvInput[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c3990
DWORD g_dwNetRemoteFrame;
