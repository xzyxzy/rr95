// OBJQUERY.C/RACEPLACE.C/TILESTATE.C/TRAFFICSTEP.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../TILECORE.H"
#include "../TILEFORK.H"
#include "../TILEGEOM.H"
#include "../MAFSTREAM.H"
#include "../TRAFFICCONTROL.H"
#include <stdlib.h>
#include "../RACEWIRE.H"
#include "../TILENODE.H"
#include "../RENDERREC.H"
#include "../TRAFFICBUILD.H"
#include "../CAMERAFRAME.H"

// Far edge of the loaded road window as a track position (tiles << 8).
// GLOBAL: ROADRASH 0x004b6e50
int g_nRenderFarClip;
// GLOBAL: ROADRASH 0x004b6e54
BYTE g_bTileRenderingInitialized;
// Finish line as a track position (tiles << 8), zero until the tile renderer
// binds the first strip that carries a finish offset.
// GLOBAL: ROADRASH 0x004b6e58
int g_nFinishLinePosition;
// GLOBAL: ROADRASH 0x004b6e5c
int g_nTrackPosition;
