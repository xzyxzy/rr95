// NETDIRTY.C/NETGLOBALS.C/NETQUEUEIN.C/NETSTAGEQUEUE.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include "../NETSTAGE.H"
#include "../RACEWIRE.H"
#include "../RACESYNC.H"
#include "../NETOWN.H"
#include "../BIKECONTROL.H"
#include "../NETSTATEIN.H"
#include "../RACEFORWARD.H"
#include "../TRAFFICBUILD.H"
#include <limits.h>
#include "../NETPUBLISH.H"

// GLOBAL: ROADRASH 0x00498db8
int g_anPredictedRacerState[6];
// Relay, staging and queue flags from the same bank, cleared here with the staging flags.
// GLOBAL: ROADRASH 0x00498dd0
BYTE g_abNetRelayDirtyRiderPos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x00498e50
BYTE g_abNetStageDirtyRemount[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x00498ed0
BYTE g_abNetStageDirtyUnusedTable[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x00498f50
RaceStatePacket g_abNetRelayRiderPos[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004990d0
BYTE g_abNetStageDirtyTraffic[NETWORK_CLIENT_COUNT];
}
