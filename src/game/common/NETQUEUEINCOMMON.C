// CAMSCROLL.C/NETQUEUEIN.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../BIKECONTROL.H"
#include "../RACESYNC.H"
#include "../NETSTATEIN.H"
#include "../NETOWN.H"
#include "../RACEFORWARD.H"
#include "../TRAFFICBUILD.H"
#include <string.h>
#include <limits.h>
#include "../NETPUBLISH.H"
#include "../RACEWIRE.H"

// GLOBAL: ROADRASH 0x004c4580
int g_aCameraScrollBases[RACER_SLOT_COUNT];
// Host relay and local outgoing copies of kind-3 records.
// GLOBAL: ROADRASH 0x004c45c0
RaceStatePacket g_aNetSendRaceCommand[RACER_SLOT_COUNT];
// Received fork records (message 11 kind 2), indexed by the sender's racer nibble.
// GLOBAL: ROADRASH 0x004c4740
RaceStatePacket g_aNetRecvFork[RACER_SLOT_COUNT];
