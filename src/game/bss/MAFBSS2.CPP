// MAF.C/MAFTHREAD.C's uninitialized globals, in retail's order.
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

// Per-stream bank sizes, busy flags and the loader busy flag.
// GLOBAL: ROADRASH 0x0049e560
DWORD g_adwMafBankSize[MAF_STREAM_BANKS];
// GLOBAL: ROADRASH 0x0049e570
DWORD g_dwMafFamilyChunkCount;
// GLOBAL: ROADRASH 0x0049e574
DWORD g_dwMafMaxScratchSize;
// Pending loader request: family, bank, kind.
// GLOBAL: ROADRASH 0x0049e578
struct MafRequest g_anMafPendingRequest;
// GLOBAL: ROADRASH 0x0049e588
struct PooledAlloc g_aMafScratchAlloc;
// One pooled record per stream bank.
// GLOBAL: ROADRASH 0x0049e598
struct PooledAlloc g_aMafBankAlloc[MAF_STREAM_BANKS];
}
