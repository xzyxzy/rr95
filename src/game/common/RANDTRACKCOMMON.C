// RANDTRACK.C's uninitialized globals, in retail's order.
#include <windows.h>
#include <string.h>
#include "../RACERSPEC.H"
#include "../TILESTREAM.H"

// GLOBAL: ROADRASH 0x004c6b40
BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES];
