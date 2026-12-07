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
#define RACE_COMMAND_BRANCHES 4

#pragma pack(push, 1)
typedef struct RaceCommandSlot {
    int anBranch[RACE_COMMAND_BRANCHES];   // 0x00, -1 when cleared
    int anPosition[RACE_COMMAND_BRANCHES]; // 0x10
    BYTE abValid[RACE_COMMAND_BRANCHES];   // 0x20
} RaceCommandSlot;
#pragma pack(pop)

// Host relay and local outgoing copies of kind-2 records.
// GLOBAL: ROADRASH 0x004c4180
RaceStatePacket g_aNetSendFork[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c4300
int DAT_004c4300[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c4340
RaceCommandSlot g_aRaceCommandSlots[RACER_SLOT_COUNT];
