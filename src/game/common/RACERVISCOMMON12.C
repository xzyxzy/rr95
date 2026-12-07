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

// GLOBAL: ROADRASH 0x004b94f0
AnimFrame g_aRiderAnimLan[4];
// GLOBAL: ROADRASH 0x004b9540
AnimFrame g_aRiderAnimRol[8];
// GLOBAL: ROADRASH 0x004b95e0
AnimFrame g_aRiderAnimSprk[4];
// GLOBAL: ROADRASH 0x004b9630
AnimFrame g_aCopAnimBStL[1];
// GLOBAL: ROADRASH 0x004b9650
AnimFrame g_aRiderAnimChainBackhandRight[5];
