// GAMETICK.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../CAMERAFRAME.H"
#include "../RACEINIT.H"
#include "../TILEBUILD.H"

// Simulation-side camera snapshot, including the byte-wide cadence flag.
// GLOBAL: ROADRASH 0x004b7ee0
int g_anCameraFrame[10];
