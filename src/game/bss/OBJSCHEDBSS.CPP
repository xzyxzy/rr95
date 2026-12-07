// COLLPAIR.C/RACESOUND.C/OBJSCHED.C's uninitialized globals, in retail's order.
extern "C" {
#include "../STREAMCTL.H"
#include "../CAMERAFRAME.H"
#include "../GAMEEVENT.H"
#include "../MIDIASSET.H"
#include "../SOUNDLOAD.H"
#include "../MIXERUI.H"
#include "../SAVEGAME.H"
#include "../OBJPOOL.H"
#include "../RENDERREC.H"
#include "../RACECOLL.H"
#include <stdlib.h>
#include <string.h>

// GLOBAL: ROADRASH 0x004977b0
int g_nRiderSlideVolume;
// GLOBAL: ROADRASH 0x004977b4
BYTE g_bCollisionResolved;
// The entity bookkeeping InitializeEntitySystem (OBJSCHED.C) seeds.
// GLOBAL: ROADRASH 0x004977b8
BYTE g_bEntityReleasePending;
// GLOBAL: ROADRASH 0x004977bc
int g_nEntityScanStart;
// GLOBAL: ROADRASH 0x004977c0
int g_nEntityScanResumeIndex;
}
