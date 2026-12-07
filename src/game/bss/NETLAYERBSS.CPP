// NETACK.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#include "../NETFRAME.H"
#include "../NETXMIT.H"
#include "../NETSESSION.H"
#include <time.h>

// GLOBAL: ROADRASH 0x00479310
DWORD g_adwSendLastFragmentOrdinal[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x00479330
BYTE g_abAckQueueTick[NETWORK_CLIENT_COUNT * XMIT_PRIORITY_COUNT];
// GLOBAL: ROADRASH 0x004793a8
DWORD g_adwSendSeqNumBase[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004793c8
DWORD g_adwSendQueueHead[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004793e8
DWORD g_adwSendMsgDoneCount[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x00479408
DWORD g_abRecvFragmentDone[NETWORK_CLIENT_COUNT][XMIT_WINDOW_SIZE];
}
