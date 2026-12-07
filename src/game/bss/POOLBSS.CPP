// RSRC.C/POOL.C/SOUND.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <unknwn.h>
#include <mmreg.h>
#include <msacm.h>
#include <string.h>
#include "../SOUNDLOAD.H"
#include "../SOUND.H"
#include "../STREAMCTL.H"
#include <stdlib.h>
#include "../TILESTREAM.H"
#include <io.h>
#include <stdio.h>
#include <stddef.h>
#include "../ARCHIVE.H"

// GLOBAL: ROADRASH 0x00482310
DWORD g_dwSoundChannels;
// GLOBAL: ROADRASH 0x00482314
BYTE *g_pPoolScratchStart;
// GLOBAL: ROADRASH 0x00482318
BYTE *g_pPoolArenaLimit;
// GLOBAL: ROADRASH 0x0048231c
BYTE *g_pPoolArenaBase;
// GLOBAL: ROADRASH 0x00482320
BYTE *g_pPoolTouchNextPage;
// GLOBAL: ROADRASH 0x00482324
BYTE *g_pPoolRaceMark;
// GLOBAL: ROADRASH 0x00482328
BYTE *g_pPoolOriginMark;
// GLOBAL: ROADRASH 0x0048232c
BYTE *g_pPoolNextAllocCursor;
// GLOBAL: ROADRASH 0x00482330
DWORD g_aFamilyHeaderScratch[4];
}
