// NETACK.C/VIDEO.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#include "../NETFRAME.H"
#include "../NETXMIT.H"
#include "../NETSESSION.H"
#include <time.h>
#include "../VIDEO.H"
#include "../RENDERDD.H"
#include <stdio.h>
#include "../UIRENDER.H"
#include "../MUSICMSG.H"
#include "../MIXERUI.H"
#include "../SOUNDLOAD.H"
#include "../INPUT.H"

// GLOBAL: ROADRASH 0x0047e548
DWORD g_adwRecvEpochPending[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047e568
DWORD g_adwRecvAssemblyPhase[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047e588
DWORD g_abSendFragmentAcked[NETWORK_CLIENT_COUNT * XMIT_WINDOW_SIZE];
// GLOBAL: ROADRASH 0x0047e988
DWORD g_adwSendQueueTail[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047e9a8
HINSTANCE g_hVideoInstance;
// GLOBAL: ROADRASH 0x0047e9ac
MCIDEVICEID g_dwAviDeviceId;
// GLOBAL: ROADRASH 0x0047e9b0
BYTE g_bSkipVideoNotify;
// GLOBAL: ROADRASH 0x0047e9b4
int g_nVideoDriverOpen;
}
