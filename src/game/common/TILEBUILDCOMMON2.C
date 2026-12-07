// OBJQUERY.C/TILESTATE.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../TRAFFICCONTROL.H"
#include <stdlib.h>
#include "../TILEBUILD.H"

// Near edge of the loaded road window as a track position (tiles << 8).
// GLOBAL: ROADRASH 0x0049f240
int g_nTrackScrollBase;
// GLOBAL: ROADRASH 0x0049f250
struct RingSegment g_aRingSegments[TILE_RING_COUNT];
