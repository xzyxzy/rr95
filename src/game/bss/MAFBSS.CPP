// MAF.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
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

// GLOBAL: ROADRASH 0x0049e540
struct PooledAlloc g_aMafRootFamilyBufferAlloc;
// Archive loading mode returned by LoadFamiliesArchive, initially zero in
// the retail image. Nonzero modes also require loading the root family.
// GLOBAL: ROADRASH 0x0049e54c
DWORD g_dwMafArchiveMode;
// GLOBAL: ROADRASH 0x0049e550
void *g_pMafStreamBank[MAF_STREAM_BANKS];
}
