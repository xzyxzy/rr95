// OBJSCHED.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../OBJPOOL.H"
#include "../RACERFLOW.H"
#include "../RACECOLL.H"
#include "../CAMERAFRAME.H"
#include "../RENDERVIEW.H"
#include <stdlib.h>
#include <string.h>
#include "../TILENODE.H"
#include "../RACETRIPLE.H"

// GLOBAL: ROADRASH 0x004c3d20
ObjNode *g_pEntityRearBandCursor;
// UpdateRenderList's visible entities, up to 50.
// GLOBAL: ROADRASH 0x004c3d30
BYTE *g_apVisibleEntities[50];
// GLOBAL: ROADRASH 0x004c3df8
int g_nRaceFinishCount;
