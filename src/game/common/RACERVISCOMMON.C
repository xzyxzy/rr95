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

// Frame arrays the sequence tables point at.
// GLOBAL: ROADRASH 0x004b9020
AnimFrame g_aRiderAnimClubBackhandLeft[3];
// GLOBAL: ROADRASH 0x004b9060
AnimFrame g_aRiderAnimSta[5];
// GLOBAL: ROADRASH 0x004b90d0
AnimFrame g_aCopAnimHit[2];
