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

// GLOBAL: ROADRASH 0x004b9100
AnimFrame g_aRiderAnimScL[2];
// GLOBAL: ROADRASH 0x004b9130
AnimFrame g_aRiderAnimClubLeft[3];
// GLOBAL: ROADRASH 0x004b9170
AnimFrame g_aRiderAnimBStR[1];
