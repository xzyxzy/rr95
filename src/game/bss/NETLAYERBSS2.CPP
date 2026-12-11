// NETACK.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#include "../NETFRAME.H"
#include "../NETXMIT.H"
#include "../NETSESSION.H"
#include <time.h>

// GLOBAL: ROADRASH 0x00479808
DWORD g_adwSendNextFragment[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x00479828
WORD g_abAckQueueSeq[NETWORK_CLIENT_COUNT * XMIT_PRIORITY_COUNT];
// GLOBAL: ROADRASH 0x00479918
DWORD *g_pNetworkPacketAvailableList;
// NETXMIT.H shows C++ units the ring as DWORDs: five per XmitQueueEntry.
// GLOBAL: ROADRASH 0x00479920
#if defined(_WIN64)
DWORD g_adwSendQueueRings[RR95_XMIT_QUEUE_DWORDS(NETWORK_CLIENT_COUNT * XMIT_RING_SIZE)];
#else
DWORD g_adwSendQueueRings[NETWORK_CLIENT_COUNT * XMIT_RING_SIZE * 5];
#endif
// GLOBAL: ROADRASH 0x0047a320
DWORD g_adwRecvLastFragment[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0047a340
DWORD g_adwSendWindowBase[NETWORK_CLIENT_COUNT];
}
