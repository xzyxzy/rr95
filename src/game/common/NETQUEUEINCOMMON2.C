// NETQUEUEIN.C/RACEWIRE.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../RACEWIRE.H"
#include "../RACERFLOW.H"
#include "../NETXMIT.H"
#include "../BIKECONTROL.H"
#include "../RACESYNC.H"
#include "../NETSTATEIN.H"
#include "../NETOWN.H"
#include "../RACEFORWARD.H"
#include "../TRAFFICBUILD.H"
#include <string.h>
#include <limits.h>
#include "../NETPUBLISH.H"

// Received race commands (message 11 kind 3), replayed through ProcessRaceCommand.
// GLOBAL: ROADRASH 0x004c48c0
RaceStatePacket g_aNetRecvRaceCommand[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c4a40
RaceStatePacket g_aNetIncomingOwnerRequest[RACER_SLOT_COUNT];
