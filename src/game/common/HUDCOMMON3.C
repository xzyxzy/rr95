// CHEATS.C/MUSICTHREAD.C/RACEWIRE.C's uninitialized globals, in retail's order.
#include <windows.h>
#include "../RACEWIRE.H"
#include "../RACERFLOW.H"
#include "../NETXMIT.H"
#include "../MUSICMSG.H"
#include <mmsystem.h>
#include <unknwn.h>
#include <string.h>
#include <conio.h>
#include "../KEYCOMMAND.H"
#include "../ACTORNET.H"
#include <ctype.h>

// GLOBAL: ROADRASH 0x004c7f70
struct RacerTable g_apRacers;
// GLOBAL: ROADRASH 0x004c7ff0
BYTE g_bPlayerFinishPlace;
// One registered message id per MUSIC_MSG_* constant (MUSICMSG.H).
// GLOBAL: ROADRASH 0x004c8000
UINT g_auMusicMessageIds[10];
// GLOBAL: ROADRASH 0x004c8028
BYTE g_bKeyCommandsUnlocked;
// GLOBAL: ROADRASH 0x004c8029
BYTE g_bHudDebugInfoEnabled;
