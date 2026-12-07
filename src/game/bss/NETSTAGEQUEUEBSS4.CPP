// NETDIRTY.C/NETSTAGEQUEUE.C's uninitialized globals, in retail's order.
extern "C" {
#include "../NETSTAGE.H"
#include <windows.h>
#include <string.h>
#include "../RACEWIRE.H"
#include "../RACESYNC.H"
#include "../NETOWN.H"

// GLOBAL: ROADRASH 0x004993a8
BYTE g_abNetStageDirtySessionOwners[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004993b0
BYTE g_abNetRelayDirtyEjection[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
}
