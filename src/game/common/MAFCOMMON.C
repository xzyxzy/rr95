// MAF.C/GAMETICK.C's uninitialized globals, in retail's order.
#define RR_ANIM_SHAPES_ONLY
#include <windows.h>
#include "../CAMERAFRAME.H"
#include "../RACEINIT.H"
#include "../TILEBUILD.H"
#include <process.h>
#include "../MAFSTREAM.H"
#include "../DYNFRAME.H"
#include "../POOLEDALLOC.H"
#include "../ANIMREC.H"
#include "../RENDERNODE.H"
#include "../MAFREQ.H"
#include "../TRACKREC.H"
#include "../RENDERREC.H"
#include <malloc.h>

// GLOBAL: ROADRASH 0x004b7f08
int g_nLastCameraZ;
// Family resident in each stream bank, -1 for none.
// GLOBAL: ROADRASH 0x004b7f10
int g_anMafBankFamily[MAF_STREAM_BANKS];
// Families.RSC archive node, initially null, released separately from its root.
// GLOBAL: ROADRASH 0x004b7f20
void *g_pFamiliesArchive;
// MAF.C's loader thread handle. ReadVideoSettings @ 0x00448b90 addresses the game path minus 2, inside the
// alignment gap after it.
// GLOBAL: ROADRASH 0x004b7f24
HANDLE g_hMafLoaderThread;
