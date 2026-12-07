// COURSE.C/BIKEPHYSICS.C's uninitialized globals, in retail's order.
#define RR_RECORDS_ENTITY_ONLY
#include <windows.h>
#include "../ASSETTAB.H"
#include "../RENDERREC.H"
#include "../RENDERVIEW.H"
#include <stdlib.h>
#include "../RECORDS.H"

// Three-entry selector tables, indexed by SelectRoadLaneShape @ 0x0043c0b0.
// GLOBAL: ROADRASH 0x004c3cd0
void *g_apCrossStreetRoadShapes[3]; // +4 is copied from +0 by ResetRenderBuckets; +8 receives CEL 4.
// GLOBAL: ROADRASH 0x004c3ce0
void *g_apRoadShapes[3]; // CEL 0, CEL 1, CEL 2.
// GLOBAL: ROADRASH 0x004c3cec
int g_nRacerAcceleration;
