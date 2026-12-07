// DISPCEL.C's uninitialized globals, in retail's order.
#include <windows.h>
#include <string.h>
#include "../RENDERREC.H"
#include "../RENDERPOOL.H"
#include "../POOLNODE.H"
#include "../DYNFRAME.H"

// GLOBAL: ROADRASH 0x004b7e70
struct RenderNode *g_pFlatColorTemplate;
