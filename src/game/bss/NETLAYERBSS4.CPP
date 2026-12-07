// NETACK.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#include "../NETFRAME.H"
#include "../NETXMIT.H"
#include "../NETSESSION.H"
#include <time.h>

#define NETWORK_RECV_BUFFER_SIZE 0x7d0

// GLOBAL: ROADRASH 0x0047a500
DWORD g_adwRecvSeqNumBase[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047a520
BYTE g_abRecvBufferStorage[NETWORK_CLIENT_COUNT * NETWORK_RECV_BUFFER_SIZE];
// GLOBAL: ROADRASH 0x0047e3a0
BYTE g_abSendFragmentTick[NETWORK_CLIENT_COUNT * XMIT_WINDOW_SIZE];
// GLOBAL: ROADRASH 0x0047e4a0
void *g_pNetworkPacketPool;
}
