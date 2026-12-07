// DISPCEL.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include "../RENDERREC.H"
#include "../RENDERPOOL.H"
#include "../POOLNODE.H"
#include "../DYNFRAME.H"

// GLOBAL: ROADRASH 0x0049e660
struct RenderNode *g_pRenderPoolFirstEmptySlot;
// The render pool's count, last slot and cursor; all zero in the retail image.
// GLOBAL: ROADRASH 0x0049e664
int g_nRenderPoolCount;
// GLOBAL: ROADRASH 0x0049e668
struct RenderNode *g_pRenderPoolTailSlot;
// GLOBAL: ROADRASH 0x0049e66c
struct RenderNode *g_pRenderPoolBase;
}
