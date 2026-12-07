// TILESTATE.C's uninitialized globals, in retail's order.
#define RR_TRACK_RECORDS
#include <windows.h>
#include "../TILECORE.H"
#include "../TILEFORK.H"
#include "../TILEGEOM.H"
#include "../MAFSTREAM.H"
#include "../TILEBUILD.H"

// GLOBAL: ROADRASH 0x0049e810
BYTE g_bTrackWalkCompleted;
// GLOBAL: ROADRASH 0x0049e820
struct RingSegment *g_pSegmentTable[TILE_RING_COUNT];
