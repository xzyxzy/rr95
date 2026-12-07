// NETSOCK.C's uninitialized globals, in retail's order.
extern "C" {
#include <stdio.h>
#include "../NETSESSION.H"
#include <string.h>
#include "../NETXMIT.H"
#include <winsock.h>
#include "../ROSTERUI.H"
#include <stddef.h>

// GLOBAL: ROADRASH 0x0049bd98
union PeerAddress g_BroadcastSockAddr;
// GLOBAL: ROADRASH 0x0049bda8
int g_nLocalSockAddrLength;
// GLOBAL: ROADRASH 0x0049bdb0
union PeerAddress g_CachedLocalAddress;
// GLOBAL: ROADRASH 0x0049bdc0
union PeerAddress g_BroadcastRecvAddr;
}
