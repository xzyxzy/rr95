// RENDERLIST.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include "../TEXTURE.H"
#include "../RENDERPOOL.H"
#include "../RENDERREC.H"
#include <stddef.h>
#include "../SESSIONROSTER.H"
#include "../DYNFRAME.H"
#include "../POOLEDALLOC.H"

// Writers at 0x004101bc/0x004101d2 store a DWORD shift (15/16); SAR reads CL.
// Both slots are zero in the retail image. Keep their actual storage width.
// GLOBAL: ROADRASH 0x00481fa8
DWORD g_dwRenderNodeCoordShift;
// GLOBAL: ROADRASH 0x00481fb0
BYTE g_abFlatColorTextureChunk[48];
// The list head starts null in the retail image.
// GLOBAL: ROADRASH 0x00481fe0
struct QuadQueueNode *g_pSceneRenderListHead;
// GLOBAL: ROADRASH 0x00481fe4
struct DynamicFrame *g_pBikerSpriteFrameSheet;
// The biker sprite sheet's pooled record.
// GLOBAL: ROADRASH 0x00481fe8
struct PooledAlloc g_aBikerSheetAlloc;
// GLOBAL: ROADRASH 0x00481ff4
DWORD g_dwRenderNodeCoordSnapMask;
}
