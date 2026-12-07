// NETDIRTY.C/NETGLOBALS.C/NETSTAGEQUEUE.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include "../NETSTAGE.H"
#include "../RACEWIRE.H"
#include "../RACESYNC.H"
#include "../NETOWN.H"

// GLOBAL: ROADRASH 0x0049a978
RaceStatePacket g_abNetRelayDamage[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x0049aaf8
BYTE g_abNetQueueDirtyHazards[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0049ab38
BYTE g_abNetStageDirtyBikePos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x0049abb8
DWORD g_adwNetRelayRecordCounts[NETWORK_CLIENT_COUNT];
}
