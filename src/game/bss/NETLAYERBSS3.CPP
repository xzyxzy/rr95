// NETACK.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#include "../NETFRAME.H"
#include "../NETXMIT.H"
#include "../NETSESSION.H"
#include <time.h>

// GLOBAL: ROADRASH 0x0047a360
DWORD g_adwNetReceiveBufferCapacity[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047a380
DWORD g_adwClientXmitSeqEpoch[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047a3a0
BYTE g_abSendFragmentTries[NETWORK_CLIENT_COUNT * XMIT_WINDOW_SIZE];
// GLOBAL: ROADRASH 0x0047a4a0
DWORD g_adwSendEpochPending[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047a4c0
int g_anRecvMsgSize[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047a4e0
void *g_apRecvBuffer[NETWORK_CLIENT_COUNT];
}
