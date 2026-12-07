// ASSETLOAD.C/SESSION.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../NETSESSION.H"
#include <string.h>
#include "../SESSIONMSG.H"

// InitializeNetworkLayer @ 0x004426c0 passes this buffer and 0x50 to gethostname.
// GLOBAL: ROADRASH 0x004c1220
char g_szLocalHostName[80];
// The course tree's root, which LoadCourseData stores from FinalizeCourseTree.
// GLOBAL: ROADRASH 0x004c1270
struct TileNode *g_pCourseTree;
