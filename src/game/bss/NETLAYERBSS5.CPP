// NETACK.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#include "../NETFRAME.H"
#include "../NETXMIT.H"
#include "../NETSESSION.H"
#include <time.h>

// GLOBAL: ROADRASH 0x0047e4a8
DWORD g_adwSendMsgCount[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047e4c8
DWORD g_adwRecvSeqEpoch[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047e4e8
DWORD g_adwRecvMsgTags[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047e508
DWORD g_adwRecvWindowBase[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047e528
DWORD g_adwSendMsgActive[NETWORK_CLIENT_COUNT];
}
