// HUD horizon/surface and traffic pool/light storage, in retail's order.
extern "C" {
#include "../UIRENDER.H"
#include <string.h>
#include "../HUDDRAW.H"
#include <windows.h>
#include <io.h>
#include "../OBJPOOL.H"

// GLOBAL: ROADRASH 0x0049e644
int g_nHorizonStripWidth;
// GLOBAL: ROADRASH 0x0049e648
int g_nHorizonHalfMaxX;
// GLOBAL: ROADRASH 0x0049e64c
DWORD g_dwHudSurfaceRows;
// GLOBAL: ROADRASH 0x0049e650
int g_nHorizonHalfWidth;
// GLOBAL: ROADRASH 0x0049e654
ObjList *g_pTrafficPool;
// GLOBAL: ROADRASH 0x0049e658
BYTE g_bPendingLightPhase;
}
