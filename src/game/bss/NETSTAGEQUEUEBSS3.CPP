// NETDIRTY.C/NETGLOBALS.C/NETSTAGEQUEUE.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include "../NETSTAGE.H"
#include "../RACEWIRE.H"
#include "../RACESYNC.H"
#include "../NETOWN.H"

// GLOBAL: ROADRASH 0x004990d8
RaceStatePacket g_abNetRelayRemount[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x00499258
BYTE g_abNetStageDirtyPace[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x00499260
BYTE g_abNetRelayDirtyRemountFlags[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004992e0
BYTE g_abNetStageDirtyTransitions[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x00499320
BYTE g_abNetStageDirtyHazard[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x00499328
BYTE g_abNetStageDirtyDamage[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
}
