// CARANIM.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../TRAFFICART.H"
#include "../MENU.H"
#include "../TRAFFICBUILD.H"
#include "../TRAFFICVIEW.H"
#include "../RECORDS.H"

// FindNearestRacers' gap to the nearest rider (OBJSCHED.C).
// GLOBAL: ROADRASH 0x004b8a34
int g_nNearestRiderGap;
// GLOBAL: ROADRASH 0x004b8a40
TrafficAnimFrame g_aTrafficAnimFrames[45];
