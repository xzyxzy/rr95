// FADELIMIT.C/RACELOAD.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <excpt.h>
#include <stdarg.h>
#include <windef.h>
#include <winbase.h>
#include "../RACEWIRE.H"
#include "../RACEFADE.H"
#include "../RACEINPUT.H"
#include "../RACERCONTROL.H"
#include "../TAPICALL.H"
#include "../MENUINPUT.H"
#include <string.h>
#include "../TILENODE.H"
#include "../HUDDRAW.H"
#include <malloc.h>

// AnimatePaletteFadeOut @ 0x00415e90 uses this address as the palette endpoint.
// GLOBAL: ROADRASH 0x00482758
DWORD g_dwSavedNetworkTimeout;
// All-black palette RunGameLoop installs when it cuts the closing fade.
// GLOBAL: ROADRASH 0x00482760
PALETTEENTRY g_aBlackPalette[RACE_PALETTE_ENTRIES];
// GLOBAL: ROADRASH 0x00482b60
LARGE_INTEGER g_liRaceClockOrigin;
// Set when a modem (TAPI) race ends; every later race then cuts both fades.
// GLOBAL: ROADRASH 0x00482b68
BYTE g_bSkipRaceFades;
// GLOBAL: ROADRASH 0x00482b6c
int g_nRaceTickCount;
}
