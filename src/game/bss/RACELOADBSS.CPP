// MESSAGE.C/RACELOAD.C's uninitialized globals, in retail's order.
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
#include <windows.h>
#include <string.h>
#include "../TILENODE.H"
#include "../HUDDRAW.H"
#include <malloc.h>
#include <stdio.h>
#include "../PHONEBOOK.H"
#include "../LOBBY.H"

// This declaration position keeps the SDK build's frame/deadline comparison in retail order.
// GLOBAL: ROADRASH 0x0049bdd0
DWORD g_dwNetworkPaceDeadline;
// The flag plus text occupy 0x100 bytes before BuildAssetPath's output, g_szAssetPath.
// GLOBAL: ROADRASH 0x0049bdd8
BYTE g_abMessageDialogBuffer[256];
}
