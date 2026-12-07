// ASSETPATH.C/GAMEFREE.C's uninitialized globals, in retail's order.
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include "../MENUINPUT.H"
#include "../RENDERDD.H"

// BuildAssetPath @ 0x00443380 reads the 256-byte game root.
// GLOBAL: ROADRASH 0x004b7f30
char g_szGamePath[256];
// GLOBAL: ROADRASH 0x004b8030
BYTE g_abHalfBrightPalette[0x400];
// The input buffer follows the dim palette at 0x004b8030+0x400; palette loops
// use this boundary.
// GLOBAL: ROADRASH 0x004b8430
char g_szTextInputBuffer[82];
// GLOBAL: ROADRASH 0x004b8484
int g_nNetworkTrafficEnabled;
// Full race palette in retail's uninitialized image tail; the loader supplies zeros.
// Two consumers form an address two bytes before its first entry.
// GLOBAL: ROADRASH 0x004b8490
BYTE g_abFullBrightPalette[0x400];
// Music-thread synchronization handle, initially zero in the retail image.
// StopMusicThread @ 0x00402f50 waits on it before this wrapper closes it.
// GLOBAL: ROADRASH 0x004b8890
HANDLE g_hAudioSyncSemaphore;
// GLOBAL: ROADRASH 0x004b88a0
CRITICAL_SECTION g_RaceStateCritSec;
// GLOBAL: ROADRASH 0x004b88c0
CRITICAL_SECTION g_RaceSyncLock;
