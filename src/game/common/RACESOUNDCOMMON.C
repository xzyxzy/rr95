#include <windows.h>

// Existing unidentified allocation at 0x004c8090, retained by COMMON_KEEP.
// Name-hash order places it after the race format pointer and its four-byte alignment gap.
// Deleting this allocation shifts every later global.
BYTE g_abUnused4c8090[20];

// SOUND.C/RACESOUND.C's race format storage; the adjacent placeholder stays unidentified.
#include <unknwn.h>
#include <mmreg.h>
#include <msacm.h>
#include <string.h>
#include "../SOUNDLOAD.H"
#include "../SOUND.H"
#include "../STREAMCTL.H"

// GLOBAL: ROADRASH 0x004c8088
void *g_pRacePrimaryFormat;
