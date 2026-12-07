// DISPCEL.C/TILESTATE.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../OBJPOOL.H"
#include <string.h>
#include "../RENDERREC.H"
#include "../RENDERPOOL.H"
#include "../POOLNODE.H"
#include "../DYNFRAME.H"

// GLOBAL: ROADRASH 0x004b6e60
ObjList *g_apRejoinEdges[2];
// GLOBAL: ROADRASH 0x004b6e68
ObjList *g_pRejoinEdgeNodePool;
// One 0x1000-byte zero-initialized image region. Element 2, at 0x004b6e78, is part of
// it, not separate storage; templates read it before the first table build.
// GLOBAL: ROADRASH 0x004b6e70
DWORD g_adwReciprocalTable[1024];
