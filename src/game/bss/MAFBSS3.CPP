// MAF.C/MAFREQUEST.C's uninitialized globals, in retail's order.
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

// GLOBAL: ROADRASH 0x0049e5c8
HANDLE g_hMafLoaderEvent;
// GLOBAL: ROADRASH 0x0049e5cc
BYTE g_bMafLoaderRunning;
// The MAF bank request ring PostMafBankRequest and DrainMafBankRequestRing (MAF.C) use.
// Eight three-dword requests end exactly at the per-bank lock array, 0x0049e630.
// GLOBAL: ROADRASH 0x0049e5d0
struct MafRequest g_aMafRequestRingSlots[MAF_REQUEST_COUNT];
// GLOBAL: ROADRASH 0x0049e630
DWORD g_adwMafBankLock[MAF_STREAM_BANKS];
// GLOBAL: ROADRASH 0x0049e640
DWORD g_dwMafLoaderLock;
}
