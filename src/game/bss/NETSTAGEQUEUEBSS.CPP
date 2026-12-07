// NETDIRTY.C/NETGLOBALS.C/NETSTAGEQUEUE.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include "../NETSTAGE.H"
#include "../RACEWIRE.H"
#include "../RACESYNC.H"
#include "../NETOWN.H"

// GLOBAL: ROADRASH 0x004978f8
BYTE g_abPendingNetRelayFrames[NETWORK_CLIENT_COUNT * RACE_FORWARD_FRAME_SIZE];
// GLOBAL: ROADRASH 0x00497b58
RaceStatePacket g_abNetRelayRecentBikePos[RACER_SLOT_COUNT];
// Four tables just outside the network bank, which runs from g_NetworkTables (0x00498118) to the end of
// g_abNetRelayEjections (0x0049bc58): two directly below it, two directly above. All four are uninitialized in retail.
// GLOBAL: ROADRASH 0x00497cd8
BYTE g_abNetRelayDirtyOwnerAssign[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004980d8
BYTE g_abNetStageDirtyStateUpdate[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
// Each table from 0x00498da8 on, where these six end, is its own global.
// GLOBAL: ROADRASH 0x00498118
struct NetworkTables g_NetworkTables;
// Flags that SetNetworkDirtyFlag and MarkNetworkDirtyExtended raise for the staging senders.
// GLOBAL: ROADRASH 0x00498da8
BYTE g_abNetStageDirtyChallenge[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x00498db0
BYTE g_abNetStageDirtySessionInWorld[NETWORK_CLIENT_COUNT];
}
