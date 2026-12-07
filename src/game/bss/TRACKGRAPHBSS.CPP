// TILESTATE.C's graph-walk global, in retail's order.
extern "C" {
#include "../TILEFORK.H"
#include "../TILECORE.H"

// GLOBAL: ROADRASH 0x0049e670
DWORD *g_pFinishWalkOrigin; // TILECORE.H's C++ view of the TileNode pointer
}
