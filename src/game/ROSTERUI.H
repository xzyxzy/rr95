#ifndef ROSTERUI_H
#define ROSTERUI_H

#include "NETSESSION.H"
#include <commctrl.h>

enum { ROSTER_DIALOG = 100, HOST_ENTRY_DIALOG = 402, ROSTER_IPX = 390,
       ROSTER_LIST = 1001, ROSTER_DISCOVER = 1002, ROSTER_MANUAL = 1003,
       HOST_COMBO = 4001, HOST_NETWORK = 4002, HOST_NODE = 4003, HOST_UNUSED = 4004,
       HOST_ADD = 4005, HOST_EDIT = 4006, HOST_DELETE = 4007,
       HOST_NAME_LABEL = 4013, HOST_ADDRESS_LABEL = 4015,
       ROSTER_COLUMN_NAME = 0, ROSTER_COLUMN_LEVEL = 1, ROSTER_COLUMN_FREE = 2,
       ROSTER_COLUMN_MODE = 3, ROSTER_COLUMN_CARS = 4, ROSTER_COLUMN_STATUS = 5 };

#if defined(_WIN64)
#pragma pack(push, 8)
#else
#pragma pack(push, 1)
#endif
#include "ROSTERPACKET.H"
typedef struct RosterPacket RosterPacket;

// CreateRosterNode @ 0x004167c0 allocates 0x40 and links through pNext.
typedef struct RosterNode {
    RosterPacket packet; // 0x00
    BYTE _pad039[0x3c - 0x39]; // 0x39
    struct RosterNode *pNext; // 0x3c
} RosterNode;

// CreateIpxHostEntry @ 0x00416cb0 copies 0x68 bytes before the list link.
typedef struct IpxHostRecord {
    char szKey[16]; // 0x00
    char szName[64]; // 0x10
    char szNetwork[10]; // 0x50
    char szNode[14]; // 0x5a
} IpxHostRecord;
typedef struct IpxHostNode {
    IpxHostRecord host; // 0x00
    struct IpxHostNode *pNext; // 0x68
} IpxHostNode;

// CreateRosterListView @ 0x00416fb0 advances these image records by 0x10.
typedef struct RosterControlLayout {
    WORD wX, wY, wWidth, wHeight; // 0x00, 0x02, 0x04, 0x06
    int nId; // 0x08
    int nTextId; // 0x0c
} RosterControlLayout;
#pragma pack(pop)
#if defined(_WIN64)
STATIC_ASSERT(sizeof(RosterPacket) == 0x39 && sizeof(RosterNode) == 0x48 && offsetof(RosterNode, pNext) == 0x40, RosterNodeSize);
#else
STATIC_ASSERT(sizeof(RosterNode) == 0x40, RosterNodeSize);
#endif
STATIC_ASSERT(sizeof(IpxHostRecord) == 0x68, IpxHostRecordSize);
#if defined(_WIN64)
STATIC_ASSERT(sizeof(IpxHostNode) == 0x70 && offsetof(IpxHostNode, pNext) == 0x68, IpxHostNodeSize);
#else
STATIC_ASSERT(sizeof(IpxHostNode) == 0x6c, IpxHostNodeSize);
#endif
STATIC_ASSERT(sizeof(RosterControlLayout) == 0x10, RosterControlLayoutSize);

extern IpxHostNode *g_pIpxHostHead;
extern BYTE g_bHaveIpxHosts;
extern RosterNode *g_pSelectedRosterNode, *g_pRosterHead;
extern int g_nRosterHostFindMode;
extern IpxHostRecord g_CurrentIpxHostEdit;
extern HWND g_hRosterListView, g_hActiveDialog;
extern RosterPacket g_SelectedHostEntry;
extern RosterControlLayout g_aIpxRosterLayout[14], g_aTcpIpRosterLayout[14], g_aHostEntryLayout[11];
extern int g_anRosterStatusLocaleIds[4], g_anRosterCarsLocaleIds[2], g_anRosterAiBikersLocaleIds[3];
extern char g_szIntFormat[], g_szRegName[], g_szRegKeyClass[], g_szRegEntryFormat[];

void __fastcall ProcessRosterEntry(const RosterPacket *pPacket);
RosterNode *__fastcall CreateRosterNode(const RosterPacket *pPacket);
void __fastcall RemoveRosterNode(RosterNode *pNode, RosterNode *pPrevious);
#if defined(_WIN64)
INT_PTR CALLBACK RosterDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam);
#else
BOOL CALLBACK RosterDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam);
#endif
BOOL __fastcall InitRosterDialog(HWND hWnd, WPARAM wParam, int nTransport);
void __fastcall LoadIpxHosts(HWND hWnd);
void __fastcall SaveRosterConfig(HWND hWnd, const IpxHostRecord *pHost);
void __fastcall UpdateRosterControls(HWND hWnd, BYTE bEnabled);
LRESULT __fastcall CreateIpxHostEntry(HWND hWnd, IpxHostRecord *pHost, char bPersist);
#if defined(_WIN64)
void CALLBACK RosterTimerCallback(HWND hWnd, UINT nMessage, UINT_PTR nTimer, DWORD dwTime);
#else
void CALLBACK RosterTimerCallback(HWND hWnd, UINT nMessage, UINT nTimer, DWORD dwTime);
#endif
void __fastcall UpdateRosterButtons(HWND hWnd, int nId);
HWND __fastcall CreateRosterListView(HWND hWnd, int nTransport);
BOOL __fastcall HandleRosterCommand(HWND hWnd, int nId, LPARAM lParam, int nNotify);
IpxHostNode *__fastcall FindIpxHostEntry(const char *pszName);
void __fastcall SaveIpxHostEntry(const char *pszName);
void __fastcall DeleteRosterEntry(HWND hWnd, const char *pszName);
#if defined(_WIN64)
INT_PTR CALLBACK HostEntryDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam);
#else
BOOL CALLBACK HostEntryDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam);
#endif
char __fastcall ValidateIpxAddress(IpxHostRecord *pHost);
BOOL __fastcall HandleRosterNotify(HWND hWnd, WPARAM wParam, NMHDR *pNotify);
void FreeIpxHostList(void);
void FreeRosterList(void);
int CALLBACK CompareRosterEntries(LPARAM lFirst, LPARAM lSecond, LPARAM nColumn);
char __fastcall ReceiveBroadcastPacket(void *pData, int nSize);
char *__stdcall FormatNetworkAddress(union PeerAddress address);
void __fastcall SetControlFont(HWND hWnd);
void __cdecl ShowErrorMessage(const char *pszCaption, const char *pszFormat, ...);
char CloseBroadcastSocket(void);
void __fastcall EncodeHexString(char *pszHex, const BYTE *pBytes, int nCount);

#endif
