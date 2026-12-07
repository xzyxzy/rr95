// Shared player-state and nearby-rider storage, in retail's order.
#include <windows.h>
#include <ddraw.h>
#include "../MENU.H"
#include "../SAVEGAME.H"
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

// GLOBAL: ROADRASH 0x004b8a10
BYTE g_abLocalPlayer[SAVE_STATE_BYTES];
// GLOBAL: ROADRASH 0x004b8a30
struct Rider *g_pNearestRider;
