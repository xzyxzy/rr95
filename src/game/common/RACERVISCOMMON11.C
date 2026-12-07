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

#define RACER_ANIM_SETS 2

// GLOBAL: ROADRASH 0x004b9490
AnimFrame g_aCopAnimSprk[4];
// GLOBAL: ROADRASH 0x004b94e0
AnimChunkPair g_adwRacerShadowChunks[RACER_ANIM_SETS];
