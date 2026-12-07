// NETDIRTY.C/NETGLOBALS.C/NETSTAGEQUEUE.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include "../NETSTAGE.H"
#include "../RACEWIRE.H"
#include "../RACESYNC.H"
#include "../NETOWN.H"

// GLOBAL: ROADRASH 0x00499430
BYTE g_abNetStageFrames[NETWORK_CLIENT_COUNT * sizeof(NetworkStageFrame)];
// GLOBAL: ROADRASH 0x00499690
DWORD g_adwNetStageRecordCounts[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004996b0
BYTE g_abNetStageDirtyOwnerAssign[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x00499730
BYTE g_abNetRelayDirtyRacerStatus[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x00499b30
BYTE g_abNetStageDirtyRacerStatus[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
}
