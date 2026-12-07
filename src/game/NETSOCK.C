// stdio.h comes first: this order keeps WaitForSingleObject as the import cached in ESI.
#include <stdio.h>
#include "NETSESSION.H"
#include <string.h>
#include "NETXMIT.H"
#include <winsock.h>
#include "ROSTERUI.H"

// DecodeHexString @ 0x00441a50 -- __fastcall(ECX = bytes, EDX = text), byte count on stack.
// FUNCTION: ROADRASH 0x00441a50
void __fastcall DecodeHexString(char *pBytes, const char *pszHex, int nCount)
{
    const char *pText = pszHex;

    while (nCount--) {
        *pBytes = DecodeHexNibble(*pText++) << 4;
        *pBytes += DecodeHexNibble(*pText++);
        ++pBytes;
    }
}

// DecodeHexNibble @ 0x00441aa0 -- __fastcall(CL = signed character), AL returns -1 for non-hex input.
// FUNCTION: ROADRASH 0x00441aa0
char __fastcall DecodeHexNibble(char cDigit)
{
    if (cDigit >= '0' && cDigit <= '9') return cDigit - '0';
    if (cDigit >= 'A' && cDigit <= 'F') return cDigit - 'A' + 10;
    if (cDigit >= 'a' && cDigit <= 'f') return cDigit - 'a' + 10;
    return -1;
}

char __fastcall EncodeHexNibble(BYTE bDigit);

// EncodeHexString @ 0x00441ad0 -- __fastcall(ECX = output, EDX = input), byte count on stack.
// The destination advances twice and the source once for each input byte.
// Source-before-destination local cursors preserve VC4's EDI/EBX allocation.
// FUNCTION: ROADRASH 0x00441ad0
void __fastcall EncodeHexString(char *pOutput, const BYTE *pSource, int nCount)
{
    const BYTE *pBytes = pSource;
    char *pszHex = pOutput;

    while (nCount--) {
        *pszHex++ = EncodeHexNibble((BYTE)(*pBytes >> 4));
        *pszHex++ = EncodeHexNibble((BYTE)(*pBytes++ & 0xf));
    }
    *pszHex = 0;
}

// EncodeHexNibble @ 0x00441b20 -- __fastcall(CL = unsigned nibble); AL is the result.
// FUNCTION: ROADRASH 0x00441b20
char __fastcall EncodeHexNibble(BYTE bDigit)
{
    if (bDigit <= 9) return bDigit + '0';
    if (bDigit <= 15) return bDigit + 'A' - 10;
    return 'X';
}

char CloseReceiveSocket(void);

enum { NETWORK_JOIN_UDP_PORT = 0x1b54, NETWORK_JOIN_IPX_PORT = 0x4242 };

// SendNetworkDatagram @ 0x00441b40 -- __fastcall(ECX = writable peer address, EDX = unused tag).
// Payload and length are stack arguments, RET 8; only AL is the result. The UDP
// path overwrites the peer's family/port, while IPX writes family/socket only.
// Retail leaves the temporary socket open after bind or send failure.
// FUNCTION: ROADRASH 0x00441b40
char __fastcall SendNetworkDatagram(void *pPeer, int nTag, const char *pData, int nSize)
{
    struct sockaddr address;
    int nFamily;
    int nProtocol;
    int nAddressSize;
    SOCKET hSocket;

    if (g_dwReceiveSocket != INVALID_SOCKET) CloseReceiveSocket();
    if (g_nNetworkTransport == SESSION_UDP) {
        memset(&address, 0, sizeof(address));
        nAddressSize = InitializeUdpAddress(&address, &nFamily, &nProtocol, htons(NETWORK_JOIN_UDP_PORT));
        *(WORD *)pPeer = address.sa_family;
        *((WORD *)pPeer + 1) = *(WORD *)address.sa_data;
    } else {
        memset(&address, 0, sizeof(struct IpxAddress));
        nAddressSize = InitializeIpxAddress(&address, &nFamily, &nProtocol, htons(NETWORK_JOIN_IPX_PORT));
        InitializeIpxAddress(pPeer, 0, 0, htons(NETWORK_JOIN_IPX_PORT));
    }
    hSocket = socket(nFamily, SOCK_DGRAM, nProtocol);
    if (hSocket == INVALID_SOCKET) return 0;
    g_dwNetworkError = bind(hSocket, &address, nAddressSize);
    if (g_dwNetworkError == SOCKET_ERROR) return 0;
    g_dwNetworkError = sendto(hSocket, pData, nSize, 0, (struct sockaddr *)pPeer, nAddressSize);
    if (g_dwNetworkError == SOCKET_ERROR) return 0;
    g_dwNetworkError = closesocket(hSocket);
    return g_dwNetworkError != SOCKET_ERROR;
}

// InitializeUdpAddress @ 0x00441c90 -- __fastcall(ECX = address, EDX = optional family output).
// Protocol output and already-network-order port are stack arguments; padding is left unchanged.
// FUNCTION: ROADRASH 0x00441c90
int __fastcall InitializeUdpAddress(void *pAddress, int *pFamily, int *pProtocol, DWORD dwPort)
{
    struct sockaddr_in *pInet = (struct sockaddr_in *)pAddress;

    if (pFamily) *pFamily = AF_INET;
    if (pProtocol) *pProtocol = 0;
    pInet->sin_family = AF_INET;
    pInet->sin_port = (WORD)dwPort;
    pInet->sin_addr.s_addr = htonl(INADDR_ANY);
    return 16;
}

// InitializeIpxAddress @ 0x00441cd0 -- __fastcall(ECX = address, EDX = optional family output).
// Family 6 is IPX, not IPv6; writes only family and network-order socket in the 14-byte address.
// FUNCTION: ROADRASH 0x00441cd0
int __fastcall InitializeIpxAddress(void *pAddress, int *pFamily, int *pProtocol, DWORD dwPort)
{
    WORD *pWords = (WORD *)pAddress;

    if (pFamily) *pFamily = AF_IPX;
    if (pProtocol) *pProtocol = 1000;
    pWords[0] = AF_IPX;
    pWords[6] = (WORD)dwPort;
    return 14;
}

extern short g_wLocalPort;
extern int g_nLocalAddressTransport;
extern union PeerAddress g_pReceiveSockAddr;
extern int g_nBroadcastAddrLength;
extern union PeerAddress g_BroadcastSockAddr;
extern int g_nLocalSockAddrLength;
extern union PeerAddress g_CachedLocalAddress;

// ReceiveUdpPacket @ 0x00441d00 -- __fastcall(ECX = destination, EDX = capacity).
// The persistent socket also handles IPX; receive availability is clamped using signed comparisons.
// FUNCTION: ROADRASH 0x00441d00
int __fastcall ReceiveUdpPacket(void *pDest, DWORD dwCapacity)
{
    u_long dwAvailable = 0;
    int nProtocol;
    int nFamily;

    if (g_dwReceiveSocket == INVALID_SOCKET) {
        if (g_nNetworkTransport == SESSION_UDP) {
            memset(&g_pReceiveSockAddr, 0, sizeof(g_pReceiveSockAddr.udp));
            g_nLocalSockAddrLength = InitializeUdpAddress(&g_pReceiveSockAddr, &nFamily, &nProtocol, htons(LOBBY_JOIN_UDP_PORT));
        } else {
            memset(&g_pReceiveSockAddr, 0, sizeof(g_pReceiveSockAddr.ipx));
            g_nLocalSockAddrLength = InitializeIpxAddress(&g_pReceiveSockAddr, &nFamily, &nProtocol, htons(0x4242));
        }
        g_dwReceiveSocket = socket(nFamily, SOCK_DGRAM, nProtocol);
        if (g_dwReceiveSocket == INVALID_SOCKET) return 0;
        g_dwNetworkError = bind(g_dwReceiveSocket, &g_pReceiveSockAddr.any, g_nLocalSockAddrLength);
        if (g_dwNetworkError == SOCKET_ERROR) return 0;
    }
    g_dwNetworkError = ioctlsocket(g_dwReceiveSocket, FIONREAD, &dwAvailable);
    if (g_dwNetworkError == SOCKET_ERROR) return 0;
    if (dwAvailable) {
        if ((int)dwCapacity < (int)dwAvailable) dwAvailable = dwCapacity;
        g_dwNetworkError = recvfrom(g_dwReceiveSocket, (char *)pDest, dwAvailable, 0, &g_pReceiveSockAddr.any, &g_nLocalSockAddrLength);
        if (g_dwNetworkError == SOCKET_ERROR) return 0;
        return g_dwNetworkError;
    }
    return 0;
}

// CloseNetworkSocket @ 0x00441e70 -- __fastcall(ECX = client); clears the socket even when closesocket fails.
// FUNCTION: ROADRASH 0x00441e70
void __fastcall CloseNetworkSocket(int nClient)
{
    if (g_adwClientSockets[nClient] != INVALID_SOCKET) {
        g_dwNetworkError = closesocket(g_adwClientSockets[nClient]);
        g_adwClientSockets[nClient] = INVALID_SOCKET;
    }
}

#pragma pack(push, 1)
typedef struct NetworkConnectArgs {
    SOCKET hSocket; // 0x00
    const struct sockaddr *pAddress; // 0x04
    int nLength; // 0x08
} NetworkConnectArgs;

#pragma pack(pop)
STATIC_ASSERT(sizeof(NetworkConnectArgs) == 12, NetworkConnectArgsSize);

// OpenNetworkSocket @ 0x00441ea0 -- __fastcall(ECX = peer address), AL result.
// Retail keeps the socket open on bind failure; only a failed connect closes it.
// FUNCTION: ROADRASH 0x00441ea0
char __fastcall OpenNetworkSocket(const union PeerAddress *pPeer)
{
    union PeerAddress address;
    int nFamily;
    int nProtocol;
    int nLength;

    if (g_nNetworkTransport == SESSION_UDP) {
        memset(&address, 0, sizeof(address.udp));
        nLength = InitializeUdpAddress(&address, &nFamily, &nProtocol, pPeer->udp.sin_port);
    } else {
        memset(&address, 0, sizeof(address.ipx));
        nLength = InitializeIpxAddress(&address, &nFamily, &nProtocol, pPeer->ipx.wSocket);
    }
    g_adwClientSockets[0] = socket(nFamily, SOCK_DGRAM, nProtocol);
    if (g_adwClientSockets[0] == INVALID_SOCKET) return 0;
    g_dwNetworkError = bind(g_adwClientSockets[0], &address.any, nLength);
    if (g_dwNetworkError == SOCKET_ERROR) return 0;
    if (g_nNetworkTransport == SESSION_UDP) {
        address.udp.sin_addr.s_addr = pPeer->udp.sin_addr.s_addr;
    } else {
        address.ipx.dwNetwork = pPeer->ipx.dwNetwork;
        // Stepping pPeer itself to the node keeps retail's load order in the copy.
        pPeer = (const union PeerAddress *)pPeer->ipx.abNode;
        memcpy(address.ipx.abNode, pPeer, sizeof(address.ipx.abNode));
    }
    if (WaitForNetworkThread(g_adwClientSockets[0], &address.any, nLength)) {
        CloseNetworkSocket(0);
        return 0;
    }
    return 1;
}

// WaitForNetworkThread @ 0x00441fb0 -- __fastcall(ECX = socket, EDX = address), length on stack.
// Retail makes up to three attempts while the wait times out and does not close the worker handles.
// FUNCTION: ROADRASH 0x00441fb0
DWORD __fastcall WaitForNetworkThread(SOCKET hSocket, const struct sockaddr *pAddress, int nLength)
{
    DWORD dwResult;
    NetworkConnectArgs args;
    DWORD dwThreadId;
    int nAttempt;
    HANDLE hThread;

    args.hSocket = hSocket;
    args.pAddress = pAddress;
    args.nLength = nLength;
    dwResult = 0;
    nAttempt = 0;
    do {
        hThread = CreateThread(0, 0, ConnectNetworkSocket, &args, 0, &dwThreadId);
        if (WaitForSingleObject(hThread, 2000) == WAIT_TIMEOUT) {
            TerminateThread(hThread, 0);
            dwResult = WAIT_TIMEOUT;
        } else if (!GetExitCodeThread(hThread, &dwResult)) {
            dwResult = 0xffffffff;
        }
    } while (dwResult == WAIT_TIMEOUT && ++nAttempt < 3);
    return dwResult;
}

// ConnectNetworkSocket @ 0x00442050 -- __stdcall thread entry, returns connect's status in EAX.
// FUNCTION: ROADRASH 0x00442050
DWORD WINAPI ConnectNetworkSocket(void *pParameter)
{
    NetworkConnectArgs *pArgs = (NetworkConnectArgs *)pParameter;
    return connect(pArgs->hSocket, pArgs->pAddress, pArgs->nLength);
}

// InitializeNetworkClient @ 0x00442070 -- __fastcall(ECX = client, EDX = peer address), AL result.
// FUNCTION: ROADRASH 0x00442070
char __fastcall InitializeNetworkClient(int nClient, const union PeerAddress *pPeer)
{
    u_long dwNonblocking = 1;
    union PeerAddress address;
    int nFamily;
    int nProtocol;
    int nLength;
    int nPort;

    if (g_nNetworkTransport == SESSION_UDP) {
        memset(&address, 0, sizeof(address.udp));
        nPort = nClient ? pPeer->udp.sin_port : g_wLocalPort;
        nLength = InitializeUdpAddress(&address, &nFamily, &nProtocol, nPort);
    } else {
        memset(&address, 0, sizeof(address.ipx));
        nPort = nClient ? pPeer->ipx.wSocket : g_wLocalPort;
        nLength = InitializeIpxAddress(&address, &nFamily, &nProtocol, nPort);
    }
    g_adwClientSockets[nClient] = socket(nFamily, SOCK_DGRAM, nProtocol);
    if (g_adwClientSockets[nClient] == INVALID_SOCKET) return 0;
    g_dwNetworkError = ioctlsocket(g_adwClientSockets[nClient], FIONBIO, &dwNonblocking);
    if (g_dwNetworkError == SOCKET_ERROR) {
        CloseNetworkSocket(nClient);
        return 0;
    }
    g_dwNetworkError = bind(g_adwClientSockets[nClient], &address.any, nLength);
    if (g_dwNetworkError == SOCKET_ERROR) {
        CloseNetworkSocket(nClient);
        return 0;
    }
    if (g_nNetworkTransport == SESSION_UDP) {
        address.udp.sin_addr.s_addr = pPeer->udp.sin_addr.s_addr;
    } else {
        address.ipx.dwNetwork = pPeer->ipx.dwNetwork;
        // Stepping pPeer itself to the node keeps retail's load order in the copy.
        pPeer = (const union PeerAddress *)pPeer->ipx.abNode;
        memcpy(address.ipx.abNode, pPeer, sizeof(address.ipx.abNode));
    }
    if (WaitForNetworkThread(g_adwClientSockets[nClient], &address.any, nLength)) {
        CloseNetworkSocket(nClient);
        return 0;
    }
    return 1;
}

// GetLocalAddress @ 0x004421e0 -- __fastcall(ECX = 16-byte output, DL = force refresh).
// A failed API leaves the output untouched; retail does not close the socket on the early error paths.
// FUNCTION: ROADRASH 0x004421e0
void __fastcall GetLocalAddress(void *pDest, char bRefresh)
{
    struct hostent *pHost;
    int nLength;
    int nProtocol;
    int nFamily;
    SOCKET hSocket;

    if (g_nNetworkTransport != g_nLocalAddressTransport || bRefresh) {
        if (g_nNetworkTransport == SESSION_UDP) {
            pHost = gethostbyname(g_szLocalHostName);
            nLength = InitializeUdpAddress(&g_CachedLocalAddress, &nFamily, &nProtocol, htons(0));
            g_CachedLocalAddress.udp.sin_addr.s_addr = *(DWORD *)pHost->h_addr_list[0];
        } else {
            memset(&g_CachedLocalAddress, 0, sizeof(g_CachedLocalAddress.ipx));
            nLength = InitializeIpxAddress(&g_CachedLocalAddress, &nFamily, &nProtocol, htons(0));
        }
        hSocket = socket(nFamily, SOCK_DGRAM, nProtocol);
        if (hSocket == INVALID_SOCKET) return;
        g_dwNetworkError = bind(hSocket, &g_CachedLocalAddress.any, nLength);
        if (g_dwNetworkError == SOCKET_ERROR) return;
        g_dwNetworkError = getsockname(hSocket, &g_CachedLocalAddress.any, &nLength);
        if (g_dwNetworkError == SOCKET_ERROR) return;
        if (g_nNetworkTransport == SESSION_UDP) g_wLocalPort = g_CachedLocalAddress.udp.sin_port;
        else g_wLocalPort = g_CachedLocalAddress.ipx.wSocket;
        g_dwNetworkError = closesocket(hSocket);
        if (g_dwNetworkError == SOCKET_ERROR) return;
        g_nLocalAddressTransport = g_nNetworkTransport;
    }
    memcpy(pDest, &g_CachedLocalAddress, sizeof(g_CachedLocalAddress));
}

// SendBroadcastPacket @ 0x00442330 -- __fastcall(ECX = packet, EDX = length), AL result.
// FUNCTION: ROADRASH 0x00442330
char __fastcall SendBroadcastPacket(const void *pPacket, int nLength)
{
    int nEnabled = 1;
    int nFamily;
    int nProtocol;

    if (g_dwBroadcastSocket == INVALID_SOCKET) {
        if (g_nNetworkTransport == SESSION_UDP) {
            memset(&g_BroadcastSockAddr, 0, sizeof(g_BroadcastSockAddr.udp));
            g_nBroadcastAddrLength = InitializeUdpAddress(&g_BroadcastSockAddr, &nFamily, &nProtocol, htons(LOBBY_UDP_PORT));
        } else {
            memset(&g_BroadcastSockAddr, 0, sizeof(g_BroadcastSockAddr.ipx));
            g_nBroadcastAddrLength = InitializeIpxAddress(&g_BroadcastSockAddr, &nFamily, &nProtocol, htons(LOBBY_IPX_SOCKET));
        }
        g_dwBroadcastSocket = socket(nFamily, SOCK_DGRAM, nProtocol);
        if (g_dwBroadcastSocket == INVALID_SOCKET) return 0;
        g_dwNetworkError = bind(g_dwBroadcastSocket, &g_BroadcastSockAddr.any, g_nBroadcastAddrLength);
        if (g_dwNetworkError == SOCKET_ERROR) return 0;
        if (g_nNetworkTransport == SESSION_UDP) {
            g_BroadcastSockAddr.udp.sin_addr.s_addr = htonl(INADDR_BROADCAST);
            g_nBroadcastSendFlags = 0;
        } else {
            DecodeHexString((char *)&g_BroadcastSockAddr.ipx.dwNetwork, "00000000", sizeof(g_BroadcastSockAddr.ipx.dwNetwork));
            DecodeHexString((char *)g_BroadcastSockAddr.ipx.abNode, "FFFFFFFFFFFF", sizeof(g_BroadcastSockAddr.ipx.abNode));
            g_nBroadcastSendFlags = 4;
        }
        g_dwNetworkError = setsockopt(g_dwBroadcastSocket, SOL_SOCKET, SO_BROADCAST, (char *)&nEnabled, sizeof(nEnabled));
        if (g_dwNetworkError == SOCKET_ERROR) return 0;
    }
    g_dwNetworkError = sendto(g_dwBroadcastSocket, (const char *)pPacket, nLength, g_nBroadcastSendFlags, &g_BroadcastSockAddr.any, g_nBroadcastAddrLength);
    return g_dwNetworkError != SOCKET_ERROR;
}

// CloseBroadcastSocket @ 0x004424d0 -- __cdecl, AL result; retain the handle on close failure.
// FUNCTION: ROADRASH 0x004424d0
char CloseBroadcastSocket(void)
{
    if (g_dwBroadcastSocket != INVALID_SOCKET) {
        g_dwNetworkError = closesocket(g_dwBroadcastSocket);
        if (g_dwNetworkError == SOCKET_ERROR) return 0;
        g_dwBroadcastSocket = INVALID_SOCKET;
    }
    return 1;
}

// CloseReceiveSocket @ 0x00442500 -- __cdecl, AL result; retain the handle on close failure.
// FUNCTION: ROADRASH 0x00442500
char CloseReceiveSocket(void)
{
    if (g_dwReceiveSocket != INVALID_SOCKET) {
        g_dwNetworkError = closesocket(g_dwReceiveSocket);
        if (g_dwNetworkError == SOCKET_ERROR) return 0;
        g_dwReceiveSocket = INVALID_SOCKET;
    }
    return 1;
}

// GLOBAL: ROADRASH 0x0046e0fc
short g_wLocalPort = 0;
// GLOBAL: ROADRASH 0x0046e100
SOCKET g_dwReceiveSocket = INVALID_SOCKET;
// GLOBAL: ROADRASH 0x0046e104
int g_nLocalAddressTransport = 0;
// GLOBAL: ROADRASH 0x0046e108
SOCKET g_dwBroadcastSocket = INVALID_SOCKET;
extern int g_nBroadcastRecvAddrLength;
extern char g_szNetworkAddressText[80];
extern union PeerAddress g_BroadcastRecvAddr;

// ReceiveBroadcastPacket @ 0x00442530 -- __fastcall(ECX = output, EDX = capacity); AL is the result.
// Receives lobby broadcasts through the broadcast socket, not the separate join
// socket used by ReceiveUdpPacket. The result is the low byte of FIONREAD, not recvfrom.
// FUNCTION: ROADRASH 0x00442530
char __fastcall ReceiveBroadcastPacket(void *pData, int nSize)
{
    int nEnabled = 1;
    u_long dwAvailable;
    int nProtocol;
    int nFamily;

    if (g_dwBroadcastSocket == INVALID_SOCKET) {
        if (g_nNetworkTransport == SESSION_UDP) {
            memset(&g_BroadcastRecvAddr, 0, sizeof(g_BroadcastRecvAddr.udp));
            g_nBroadcastRecvAddrLength = InitializeUdpAddress(&g_BroadcastRecvAddr, &nFamily, &nProtocol, htons(LOBBY_UDP_PORT));
        } else {
            memset(&g_BroadcastRecvAddr, 0, sizeof(g_BroadcastRecvAddr.ipx));
            g_nBroadcastRecvAddrLength = InitializeIpxAddress(&g_BroadcastRecvAddr, &nFamily, &nProtocol, htons(LOBBY_IPX_SOCKET));
        }
        g_dwBroadcastSocket = socket(nFamily, SOCK_DGRAM, nProtocol);
        if (g_dwBroadcastSocket == INVALID_SOCKET) return 0;
        g_dwNetworkError = bind(g_dwBroadcastSocket, &g_BroadcastRecvAddr.any, g_nBroadcastRecvAddrLength);
        if (g_dwNetworkError == SOCKET_ERROR) return 0;
        if (g_nNetworkTransport == ROSTER_IPX) {
            g_dwNetworkError = setsockopt(g_dwBroadcastSocket, SOL_SOCKET, SO_BROADCAST, (char *)&nEnabled, sizeof(nEnabled));
            if (g_dwNetworkError == SOCKET_ERROR) return 0;
        }
    }
    g_dwNetworkError = ioctlsocket(g_dwBroadcastSocket, FIONREAD, &dwAvailable);
    if (g_dwNetworkError == SOCKET_ERROR) return 0;
    if (dwAvailable) {
        g_dwNetworkError = recvfrom(g_dwBroadcastSocket, (char *)pData, nSize, 0, &g_BroadcastRecvAddr.any, &g_nBroadcastRecvAddrLength);
        if (g_dwNetworkError == SOCKET_ERROR) return 0;
    }
    return (char)dwAvailable;
}

// GLOBAL: ROADRASH 0x0046e10c
char g_bWinsockStarted = 0;
enum { NETWORK_ERROR_GENERAL = 443, NETWORK_ERROR_CAPTION = 444, NETWORK_ERROR_SYSTEM = 445,
       NETWORK_ERROR_VERSION = 446, NETWORK_ERROR_ARGUMENT = 447 };

// InitializeNetworkLayer @ 0x004426c0 -- __cdecl; only AL is consumed by its callers.
// Uses Winsock 1.1. A hostname failure does not change the successful AL result.
// FUNCTION: ROADRASH 0x004426c0
char InitializeNetworkLayer(void)
{
    WSADATA data;
    int nMessage;

    g_dwNetworkError = WSAStartup(0x101, &data);
    if (g_dwNetworkError) {
        switch (g_dwNetworkError) {
        case WSAEINVAL: nMessage = NETWORK_ERROR_ARGUMENT; break;
        case WSASYSNOTREADY: nMessage = NETWORK_ERROR_SYSTEM; break;
        case WSAVERNOTSUPPORTED: nMessage = NETWORK_ERROR_VERSION; break;
        default: nMessage = NETWORK_ERROR_GENERAL; break;
        }
        ShowErrorMessage(g_pLocaleStrings[NETWORK_ERROR_CAPTION], g_pLocaleStrings[nMessage], g_dwNetworkError);
        return 0;
    }
    memset(g_adwClientSockets, 0xff, sizeof(g_adwClientSockets));
    g_bWinsockStarted = 1;
    gethostname(g_szLocalHostName, sizeof(g_szLocalHostName));
    return 1;
}

extern SOCKET g_dwReceiveSocket;
extern SOCKET g_dwBroadcastSocket;
extern int g_dwNetworkError;

// ShutdownNetworkSockets @ 0x00442770 -- __cdecl; once Winsock is started, closes every open socket and calls WSACleanup.
// FUNCTION: ROADRASH 0x00442770
void ShutdownNetworkSockets(void)
{
    if (g_bWinsockStarted) {
        SOCKET *pSocket = g_adwClientSockets;
        do {
            if (*pSocket != INVALID_SOCKET) {
                g_dwNetworkError = closesocket(*pSocket);
                *pSocket = INVALID_SOCKET;
            }
        } while (++pSocket < g_adwClientSockets + NETWORK_CLIENT_COUNT);

        if (g_dwReceiveSocket != INVALID_SOCKET) {
            g_dwNetworkError = closesocket(g_dwReceiveSocket);
            g_dwReceiveSocket = INVALID_SOCKET;
        }
        if (g_dwBroadcastSocket != INVALID_SOCKET) {
            g_dwNetworkError = closesocket(g_dwBroadcastSocket);
            g_dwBroadcastSocket = INVALID_SOCKET;
        }
        WSACleanup();
        g_bWinsockStarted = 0;
    }
}

// ReadNetworkSocket @ 0x004427f0 -- __fastcall(ECX = destination, EDX = capacity), client output on stack.
// The client output advances even for a socket with no available bytes; the first API error aborts the scan.
// FUNCTION: ROADRASH 0x004427f0
int __fastcall ReadNetworkSocket(char *pDest, DWORD dwCapacity, DWORD *pClient)
{
    u_long nAvailable = 0;
    DWORD nClient = 0;
    do {
        if (g_adwClientSockets[nClient] != INVALID_SOCKET) {
            g_dwNetworkError = ioctlsocket(g_adwClientSockets[nClient], FIONREAD, &nAvailable);
            if (g_dwNetworkError == SOCKET_ERROR) return 0;
            *pClient = nClient;
            if (nAvailable) {
                if ((int)dwCapacity < (int)nAvailable) nAvailable = dwCapacity;
                g_dwNetworkError = recv(g_adwClientSockets[nClient], pDest, nAvailable, 0);
                if (g_dwNetworkError == SOCKET_ERROR) return 0;
                return g_dwNetworkError;
            }
        }
        ++nClient;
    } while (nClient < NETWORK_CLIENT_COUNT);
    return 0;
}

// SendNetworkData @ 0x004428a0 -- __fastcall(ECX = client, EDX = payload).
// Retail retains WSAEWOULDBLOCK across later successful sends; do not reset the retry state inside the loop.
// FUNCTION: ROADRASH 0x004428a0
void __fastcall SendNetworkData(int nClient, const char *pData, int nSize)
{
    int nError;

    if (g_adwClientSockets[nClient] != INVALID_SOCKET) {
        nError = 0;
        do {
            g_dwNetworkError = send(g_adwClientSockets[nClient], pData, nSize, 0);
            if (g_dwNetworkError == SOCKET_ERROR) {
                nError = WSAGetLastError();
                if (nError != WSAEWOULDBLOCK) return;
                Sleep(0);
            }
        } while (nError == WSAEWOULDBLOCK);
    }
}

// FormatNetworkAddress @ 0x00442900 -- __stdcall(16-byte sockaddr by value), RET 16.
// Formats the IPX network, node and host-order socket into the shared string.
// FUNCTION: ROADRASH 0x00442900
char *__stdcall FormatNetworkAddress(union PeerAddress address)
{
    char szNetwork[20], szNode[20];

    EncodeHexString(szNetwork, (BYTE *)&address.ipx.dwNetwork, sizeof(address.ipx.dwNetwork));
    EncodeHexString(szNode, address.ipx.abNode, sizeof(address.ipx.abNode));
    // STRING: ROADRASH 0x0046e120
    sprintf(g_szNetworkAddressText, "%s-%s:%x", szNetwork, szNode, ntohs(address.ipx.wSocket));
    return g_szNetworkAddressText;
}

extern SOCKET g_adwClientSockets[NETWORK_CLIENT_COUNT];
extern int g_nBroadcastSendFlags;
