// DISPCEL.C/RACEINPUT.C's uninitialized globals, in retail's order.
#include <windows.h>
#include <string.h>
#include "../RENDERREC.H"
#include "../RENDERPOOL.H"
#include "../POOLNODE.H"
#include "../DYNFRAME.H"
#include "../RACEINPUT.H"

// GLOBAL: ROADRASH 0x004b7e74
struct RenderNode *g_pDefaultRenderTemplate;
// GLOBAL: ROADRASH 0x004b7e78
int g_nJoyThrottleAxis;
// GLOBAL: ROADRASH 0x004b7e7c
int g_nJoySteerAxis;
