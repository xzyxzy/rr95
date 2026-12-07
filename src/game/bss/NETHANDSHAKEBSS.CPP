// NETHANDSHAKE.C/NETACK.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#include "../NETFRAME.H"
#include "../NETXMIT.H"
#include "../NETSESSION.H"
#include <time.h>
#include "../HELLOFRAME.H"

// GLOBAL: ROADRASH 0x00497880
BYTE g_abHelloFrame[XMIT_FRAME_SIZE];
// GLOBAL: ROADRASH 0x004978d0
DWORD g_adwLinkState[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004978f0
DWORD g_dwLastPeerHelloId;
}
