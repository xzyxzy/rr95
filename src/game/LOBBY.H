#ifndef LOBBY_H
#define LOBBY_H

#include "ROSTERUI.H"
#include "CHATSTATE.H"
#include "SCREENFLOW.H"

enum { LOBBY_TRANSPORT_BASE = 387 };
extern MenuControl g_popupHostAiBikers[3], g_popupHostTransport[4], g_popupHostCars[3], g_popupHostLevel[6], g_popupJoinTransport[4];
extern void (__fastcall *g_pfnLobbyPopupApplySelection)(int);
extern DWORD g_dwNetPublishBits;
extern BYTE g_bRaceChallengeInProgress;
extern MenuControl g_popupChatMessage[2];

DWORD __fastcall LobbyOpenHostLevelPopup(DWORD *pControl);
DWORD __fastcall LobbyOpenHostCarsPopup(DWORD *pControl);
DWORD __fastcall LobbyOpenHostTransportPopup(DWORD *pControl);
void __fastcall SelectHostTransport(int nTransport);
DWORD __fastcall LobbyEnterCharacterScreen(DWORD *pControl);
char StartHostSession(void);
DWORD __fastcall HandleDialogFlow(int nTransport);
DWORD __fastcall LobbyOpenHostAiBikersPopup(DWORD *pControl);
void __fastcall SelectHostAiBikers(int nMode);
void __fastcall SelectHostCars(int nCarsRow);
DWORD __fastcall LobbyOpenJoinTransportPopup(DWORD *pControl);
void __fastcall OpenDialogWindow(int nTransport);
DWORD __fastcall ShowRosterDialog(int nTransport);
DWORD __fastcall LobbyEnterChatMessages(DWORD *pControl);
void __fastcall CloseDialogSession(MenuControl *pControl);
void __fastcall StagePendingScreen(int nSelector, int nScreen);
void __fastcall SelectPlayerLevel(int nLevel);
int __fastcall ExecuteDialogCallback(MenuControl *pControl);
void PushDialogCursor(void);
void PopDialogCursor(void);
char InitializeNetworkLayer(void);
int __fastcall ResetAllNetworkClients(const DWORD *pId, int nServer);
void __fastcall DecrementSessionCounter(int nClient, const void *pPacket);
char __fastcall SendNetworkDatagram(void *pPeer, int nTag, const char *pData, int nSize);
int __cdecl ShowMessageDialog(BYTE bCancelable, const char *pszFormat, ...);
char *GetSelectedPhonebookName(void);

#endif
