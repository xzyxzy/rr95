// HUDDRAW.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../POLYGON.H"

// All four slots are zero in the retail image.
// GLOBAL: ROADRASH 0x004b7eb0
DWORD g_dwRenderLeftBound;
// GLOBAL: ROADRASH 0x004b7eb4
DWORD g_dwRenderTop;
// GLOBAL: ROADRASH 0x004b7eb8
DWORD g_dwRenderWidth;
// GLOBAL: ROADRASH 0x004b7ebc
DWORD g_dwRenderBottom;
// GLOBAL: ROADRASH 0x004b7ec0
BYTE *g_pFrameBuffer;
