#ifndef RR_NETSESSION_H
#define RR_NETSESSION_H

#include "MENU.H"
#include "NETFRAME.H"
#include <winsock.h>

enum { SESSION_UDP = 389, SESSION_SCREEN_LOBBY = 11, SESSION_TIMER = 11, SESSION_JOIN = 7 };
// The lobby's broadcast port and IPX socket, and the port a host takes joins on.
#define LOBBY_UDP_PORT 0x1b53
#define LOBBY_IPX_SOCKET 0x42ff
#define LOBBY_JOIN_UDP_PORT 0x1b54

#pragma pack(push, 1)
// A peer's socket address: sockaddr_in over UDP, this form over IPX.
struct IpxAddress {
    short nFamily;      // 0x00
    DWORD dwNetwork;    // 0x02
    BYTE abNode[6];     // 0x06
    WORD wSocket;       // 0x0c
};
union PeerAddress {
    struct sockaddr_in udp; // 0x00
    struct IpxAddress ipx;  // 0x00
    struct sockaddr any;    // 0x00, what the socket calls take
};
// The 0x13-byte SESSION_JOIN request and reply.
struct JoinPacket {
    union PeerAddress address; // 0x00
    BYTE bClient;              // 0x10
    BYTE bBikerMode;           // 0x11
    BYTE bTrafficEnabled;      // 0x12
};
#pragma pack(pop)

extern BYTE g_abSessionRoster[SESSION_ROSTER_SIZE], g_abLocalPlayer[32], g_bHasJoinedNetwork;
extern BYTE g_bDialogTimerActive, g_bPeerConnected, g_dwSessionCounter;
extern int g_nNetworkState;
extern int g_nLobbyStatus, g_nPendingRosterCheck, g_nNetworkBikerMode;
extern int g_nNetworkTrafficEnabled;
extern WORD g_awClientAddressPorts[NETWORK_CLIENT_COUNT];
extern char g_szLocalHostName[80], g_szChatLog[512], g_szDlgMessage[128];
extern int g_nChatLogLines;
extern char **g_pLocaleStrings;
extern HWND g_dwMainWindow;
extern SOCKET g_adwClientSockets[NETWORK_CLIENT_COUNT], g_dwReceiveSocket, g_dwBroadcastSocket;
extern int g_dwNetworkError, g_nBroadcastSendFlags;
extern short g_wLocalPort;

// Client-buffer state is implemented in NETACK.C; the socket helpers in NETSOCK.C.
// Keep the public transport declarations together with their peer-address types.
// ShutdownNetworkClient @ 0x00401bf0 -- __fastcall(ECX = client).
void __fastcall ShutdownNetworkClient(int);
// SetNetworkBuffer @ 0x00401930 -- __fastcall(ECX = client, EDX = optional buffer), capacity on stack.
void __fastcall SetNetworkBuffer(int, void *, DWORD);
// InitializeUdpAddress @ 0x00441c90 -- __fastcall(ECX = address, EDX = optional family output).
// Protocol output and already-network-order port are on the stack.
int __fastcall InitializeUdpAddress(void *, int *, int *, DWORD);
// InitializeIpxAddress @ 0x00441cd0 -- __fastcall(ECX = address, EDX = optional family output).
// Protocol output and already-network-order socket are on the stack.
int __fastcall InitializeIpxAddress(void *, int *, int *, DWORD);
// WaitForNetworkThread @ 0x00441fb0 -- __fastcall(ECX = socket, EDX = address), length on stack.
DWORD __fastcall WaitForNetworkThread(SOCKET, const struct sockaddr *, int);
// GetLocalAddress @ 0x004421e0 -- __fastcall(ECX = output address, DL = force refresh).
void __fastcall GetLocalAddress(void *, char);
// OpenNetworkSocket @ 0x00441ea0 -- __fastcall(ECX = peer address), result in AL.
char __fastcall OpenNetworkSocket(const union PeerAddress *);
// InitializeNetworkClient @ 0x00442070 -- __fastcall(ECX = client, EDX = peer address), result in AL.
char __fastcall InitializeNetworkClient(int, const union PeerAddress *);

// Public lobby helpers: socket transport, chat, roster updates and client-close callbacks.
// These signatures are shared with the menu and transport units; the bodies keep their own units.
// ConnectNetworkSocket @ 0x00442050 -- thread entry, __stdcall(stack = connection arguments).
DWORD WINAPI ConnectNetworkSocket(void *);
// SendBroadcastPacket @ 0x00442330 -- __fastcall(ECX = packet, EDX = length), result in AL.
char __fastcall SendBroadcastPacket(const void *, int);
// UpdateDialogText @ 0x0042fa30 and AppendChatLog @ 0x0042f920 -- __cdecl format and arguments.
void __cdecl UpdateDialogText(const char *, ...);
void __cdecl AppendChatLog(const char *, ...);
// FormatNumberedPlayerName @ 0x0041c030 -- __fastcall(CL = player index), returns the shared text buffer.
char *__fastcall FormatNumberedPlayerName(BYTE);
// SendNetworkMessage @ 0x00401a90 -- __fastcall(ECX = client, EDX = data), tag/size/flags/callback on stack.
int __fastcall SendNetworkMessage(int, const void *, DWORD, DWORD, DWORD, void (__fastcall *)(int, const void *));
// EndMessageDialog @ 0x004435f0 and SetGameMode @ 0x00444fb0 -- __fastcall(ECX = result or mode).
void __fastcall EndMessageDialog(int);
void __fastcall SetGameMode(int);
// ScheduleClientClose @ 0x0043b6e0 and InitializeRiderDataSlot @ 0x0042fd70 -- __fastcall(ECX = client).
void __fastcall ScheduleClientClose(int);
void __fastcall InitializeRiderDataSlot(int);
// RefreshRosterDialog @ 0x004301e0 -- timer callback, four __stdcall stack arguments.
#if defined(_WIN64)
void CALLBACK RefreshRosterDialog(HWND, UINT, UINT_PTR, DWORD);
#else
void CALLBACK RefreshRosterDialog(HWND, UINT, UINT, DWORD);
#endif
// BuildRosterStatus @ 0x00430290 -- __fastcall(ECX = free slots, EDX = status).
void __fastcall BuildRosterStatus(int, int);
// CreateRiderDataPacket @ 0x004306e0 -- __fastcall(ECX = recipient, EDX = client).
void __fastcall CreateRiderDataPacket(int, DWORD);
// HandleJoinPacket @ 0x00430b30 -- __fastcall(ECX = join packet).
void __fastcall HandleJoinPacket(struct JoinPacket *);
// RemoveDepartedClient @ 0x004310e0 -- __fastcall(ECX = client).
void __fastcall RemoveDepartedClient(int);
// ScheduleClientCloseAfterAcks @ 0x00431780 -- __fastcall(ECX = client, EDX = completed packet).
void __fastcall ScheduleClientCloseAfterAcks(int, const void *);
// ClearNetworkFlag @ 0x0043c3e0 and ClearPriorityTable @ 0x00401210 -- __fastcall(ECX = client).
void __fastcall ClearNetworkFlag(int);
void __fastcall ClearPriorityTable(int);
// DecodeHexNibble @ 0x00441aa0 -- __fastcall(CL = character), result in AL.
char __fastcall DecodeHexNibble(char);
// DecodeHexString @ 0x00441a50 -- __fastcall(ECX = bytes, EDX = text), byte count on stack.
void __fastcall DecodeHexString(char *, const char *, int);
// ReceiveUdpPacket @ 0x00441d00 -- __fastcall(ECX = destination, EDX = capacity); also receives IPX.
int __fastcall ReceiveUdpPacket(void *, DWORD);
// InitializeDialogState @ 0x00430140 -- __fastcall(ECX = optional menu control).
int __fastcall InitializeDialogState(MenuControl *);

int CountRiderDataEntries(void);
int CountActiveRiders(void);
char CheckAllRidersReady(void);
void SendRosterUpdateMessage(void);
void SelectRaceTrack(void);
void __fastcall RouteNetworkMessage(int, DWORD, const void *, DWORD);
void __fastcall SwitchScreen(int);
void ProcessRosterEvent(void);
void __fastcall ResetClientConnection(int);
void InitializeNetworkBuffer(void);

#endif
