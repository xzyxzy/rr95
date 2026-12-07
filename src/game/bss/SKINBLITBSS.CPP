// SKINBLIT.C's uninitialized globals, in retail's order.
extern "C" {
#include "../SKINBLIT.H"
#include "../POOLEDALLOC.H"
#include <conio.h>
#include "../RENDERREC.H"
#include "../RESULT.H"
#include "../DYNFRAME.H"

struct BikerFileSlot {
    DWORD *pBuffer;
    struct PooledAlloc alloc;
};

// ReadBikerSpriteFile @ 0x004436a0 builds eight-byte entries; the two normal
// tables have 326 frames and the two police tables have 45 frames. The police
// shadow table is declared at the normal size, as retail's spacing shows.
// GLOBAL: ROADRASH 0x0049bfe0
BikerFrame g_aShadowFrames[BIKER_FRAME_COUNT];
// GLOBAL: ROADRASH 0x0049ca10
BikerFrame g_aBobBikerFrames[BIKER_FRAME_COUNT];
// GLOBAL: ROADRASH 0x0049d440
BikerFrame g_aShadoCFrames[BIKER_FRAME_COUNT];
// GLOBAL: ROADRASH 0x0049de70
struct BikerFileSlot g_aCopFramesBufferAlloc;
// GLOBAL: ROADRASH 0x0049de80
struct BikerFileSlot g_aShadoCFileAlloc;
// GLOBAL: ROADRASH 0x0049de90
struct BikerFileSlot g_aShadowFileAlloc;
// GLOBAL: ROADRASH 0x0049dea0
struct BikerFileSlot g_aBobFileSlot;
// GLOBAL: ROADRASH 0x0049deb0
BikerFrame g_aCopFrames[COP_FRAME_COUNT];
}
