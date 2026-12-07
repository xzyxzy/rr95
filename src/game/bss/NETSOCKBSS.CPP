// NETSOCK.C's uninitialized globals, in retail's order.
extern "C" {
#include <stdio.h>
#include "../NETSESSION.H"
#include <string.h>
#include "../NETXMIT.H"
#include <winsock.h>
#include "../ROSTERUI.H"
#include <stddef.h>

// GLOBAL: ROADRASH 0x0049bcf8
int g_nBroadcastRecvAddrLength;
// The socket loop ends at the broadcast flags.
// GLOBAL: ROADRASH 0x0049bd00
SOCKET g_adwClientSockets[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x0049bd20
int g_nBroadcastSendFlags;
// GLOBAL: ROADRASH 0x0049bd28
char g_szNetworkAddressText[80];
// GLOBAL: ROADRASH 0x0049bd78
int g_dwNetworkError;
// GLOBAL: ROADRASH 0x0049bd80
union PeerAddress g_pReceiveSockAddr;
// GLOBAL: ROADRASH 0x0049bd90
int g_nBroadcastAddrLength;
}
