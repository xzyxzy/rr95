// RACERVIS.C's uninitialized globals, in retail's order.
#define RR_ANIMLOOK_CLIENT_RECORDS
#include <windows.h>
#include "../RACERVIS.H"
#include "../ANIMLOOK.H"
#include "../RACEWIRE.H"
#include "../RACERCONTROL.H"
#include <stdlib.h>
#include "../SKINBLIT.H"
#include "../ANIMIDS.H"

// GLOBAL: ROADRASH 0x004b9d00
AnimFrame g_aRiderAnimFly[5];
// GLOBAL: ROADRASH 0x004b9d70
AnimFrame g_aRiderAnimRun[6];
// GLOBAL: ROADRASH 0x004b9df0
AnimFrame g_aRiderAnimClubScL[2];
// GLOBAL: ROADRASH 0x004b9e20
AnimFrame g_aRiderAnimBFl[5];
