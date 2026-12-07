// NETDIRTY.C/NETSTAGEQUEUE.C's uninitialized globals, in retail's order.
extern "C" {
#include "../NETSTAGE.H"
#include <windows.h>
#include <string.h>
#include "../RACEWIRE.H"
#include "../RACESYNC.H"
#include "../NETOWN.H"

// GLOBAL: ROADRASH 0x0049abd8
BYTE g_abNetStageDirtyInput[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x0049ac58
BYTE g_abNetRelayDirtyInput[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x0049acd8
BYTE g_abNetStageDirtyRiderPos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
}
