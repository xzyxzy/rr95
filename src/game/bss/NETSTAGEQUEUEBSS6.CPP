// COPDIRTY.C/NETDIRTY.C/NETSTAGEQUEUE.C's uninitialized globals, in retail's order.
extern "C" {
#include "../NETSTAGE.H"
#include <windows.h>
#include <string.h>
#include "../RACEWIRE.H"
#include "../RACESYNC.H"
#include "../NETOWN.H"

// GLOBAL: ROADRASH 0x00499bb0
BYTE g_abNetStageDirtyOwnerRequest[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x00499c30
BYTE g_abNetRelayDirtyUnusedFlags[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x00499cb0
BYTE g_abNetRelayDirtyDamage[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// SetNetworkDirtyFlag @ 0x0043c4e0's tag-13 stride reaches past these 64 bytes
// into the light flags.
// GLOBAL: ROADRASH 0x00499d30
BYTE g_abNetStageDirtyCopState[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
}
