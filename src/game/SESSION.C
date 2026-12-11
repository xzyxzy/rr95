#include "../compat/lan_lobby_bridge.h"
#include "../compat/lan_adapter_bridge.h"
#include "../compat/upstream_declarations.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "NETSESSION.H"
#include "MENU.H"
#include "LOBBY.H"
#include "FRONTEND.H"
#include "SAVEGAME.H"
#include "NETOWN.H"

// The chat and lobby unit's data. Retail lays out this unit's block from 0x0046c448, eight-byte
// aligned after the quick-chat value name, to the modem tick word at 0x0046cf04. Its first
// function literals follow the block: AppendChatLog's "\n" at 0x0046cf08, then HandleDialogFlow's
// "IDLE" at 0x0046cf0c, which the later units pool. The functions after AppendChatLog keep their
// own units.
// GLOBAL: ROADRASH 0x0046c448
int g_nLobbyStatus = 0;
// GLOBAL: ROADRASH 0x0046c44c
int g_nNetworkState = 0;
extern char g_szQuickChatValueName[];
// GLOBAL: ROADRASH 0x0046c450
char *g_pQuickChatValueName = g_szQuickChatValueName;
#if defined(_WIN64)
static MenuControl *g_pQuickChatRow;
#endif
// GLOBAL: ROADRASH 0x0046c458
MenuControl g_abNetworkChatControls[2] = {
    {0, 0, 0x177, 316, 0, 324, 92},
    {0, 0, 0xef, 316, 92, 324, 22}
};
// GLOBAL: ROADRASH 0x0046c4c8
int g_nNetworkChatControlCount = 2;
// The image value 388 selects TAPI, not a timeout.
// GLOBAL: ROADRASH 0x0046c4cc
int g_nNetworkTransport = NETWORK_TRANSPORT_TAPI;
// GLOBAL: ROADRASH 0x0046c4d0
int g_nPendingRosterCheck = 0;

// Five adjacent popup arrays. All items use the shared ExecuteDialogCallback dispatcher,
// which applies the selection before advancing.
// GLOBAL: ROADRASH 0x0046c4d8
MenuControl g_popupHostAiBikers[3] = {
    {0,0,0,316,90,240,30,{0,0,0,0,0,0,0,0},0x8030,0,{0},ExecuteDialogCallback,0,0x4850},
    {0,1,497,316,126,240,30,{1,1,2,2,2,2,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850},
    {0,2,498,316,162,240,30,{2,2,1,1,1,1,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850}
};
// GLOBAL: ROADRASH 0x0046c580
MenuControl g_popupHostTransport[4] = {
    {0,0,0,316,90,240,30,{0,0,0,0,0,0,0,0},0x8030,0,{0},ExecuteDialogCallback,0,0x4850},
    {0,1,388,316,126,240,30,{1,1,3,2,2,3,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850},
    {0,2,389,316,162,240,30,{2,2,1,3,3,1,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850},
    {0,3,390,316,198,240,30,{3,3,2,1,1,2,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850}
};
// GLOBAL: ROADRASH 0x0046c660
MenuControl g_popupHostCars[3] = {
    {0,0,0,316,90,240,30,{0,0,0,0,0,0,0,0},0x8030,0,{0},ExecuteDialogCallback,0,0x4850},
    {0,1,399,316,126,240,30,{1,1,2,2,2,2,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850},
    {0,2,398,316,162,240,30,{2,2,1,1,1,1,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850}
};
// GLOBAL: ROADRASH 0x0046c708
MenuControl g_popupHostLevel[6] = {
    {0,0,0,316,90,240,30,{0,0,0,0,0,0,0,0},0x8030,0,{0},ExecuteDialogCallback,0,0x4850},
    {0,1,91,316,126,240,30,{1,1,5,2,2,5,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850},
    {0,2,92,316,162,240,30,{2,2,1,3,3,1,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850},
    {0,3,93,316,198,240,30,{3,3,2,4,4,2,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850},
    {0,4,94,316,234,240,30,{4,4,3,5,5,3,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850},
    {0,5,95,316,270,240,30,{5,5,4,1,1,4,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850}
};
// GLOBAL: ROADRASH 0x0046c858
MenuControl g_popupJoinTransport[4] = {
    {0,0,0,316,90,240,30,{0,0,0,0,0,0,0,0},0x8030,0,{0},ExecuteDialogCallback,0,0x4850},
    {0,1,388,316,126,240,30,{1,1,3,2,2,3,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850},
    {0,2,389,316,162,240,30,{2,2,1,3,3,1,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850},
    {0,3,390,316,198,240,30,{3,3,2,1,1,2,0,0},0x10,1,{0},ExecuteDialogCallback,0,0x4850}
};

// GLOBAL: ROADRASH 0x0046c938
MenuControl g_manoControls[6] = {
    {0,0,289,0,404,320,25,{3,3,2,1,1,5,0,0},0x5,1,{0},LobbyOpenHostLevelPopup,295,0x4850},
    {0,0,288,0,429,320,25,{4,4,0,2,2,0,0,0},0x5,1,{0},LobbyOpenJoinTransportPopup,294,0x4850},
    {0,MENU_SCREEN_NETWORK_TRACKS,54,0,454,320,26,{5,5,1,0,3,1,0,0},0x20805,0,{0},0,55,0x4850},
    {0,MENU_SCREEN_CHAT_MESSAGES,220,320,404,320,25,{0,0,5,4,4,2,0,0},0x20805,1,{0},LobbyEnterChatMessages,221,0x4850},
    {0,MENU_SCREEN_RESTROOM,6,320,429,320,25,{1,1,3,5,5,3,0,0},0x28805,1,{0},0,7,0x4850},
    {0,0,290,320,454,320,26,{2,2,4,3,0,4,0,0},0x20805,0,{0},CloseDialogSession,296,0x4850}
};
// GLOBAL: ROADRASH 0x0046ca88
int g_nManoControlCount = 6;

// GLOBAL: ROADRASH 0x0046ca90
MenuControl g_quickChatControls[18] = {
    {0, MENU_SCREEN_CHAT_MESSAGES, 272, 0, 120, 100, 40, {0,0,8,1,1,8,0,0}, 0x0, 1, {0}, (void *)EditChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 273, 0, 160, 100, 40, {1,1,0,2,2,0,0,0}, 0x0, 1, {0}, (void *)EditChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 274, 0, 200, 100, 40, {2,2,1,3,3,1,0,0}, 0x0, 1, {0}, (void *)EditChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 275, 0, 240, 100, 40, {3,3,2,4,4,2,0,0}, 0x0, 1, {0}, (void *)EditChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 276, 0, 280, 100, 40, {4,4,3,5,5,3,0,0}, 0x0, 1, {0}, (void *)EditChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 277, 0, 320, 100, 40, {5,5,4,6,6,4,0,0}, 0x0, 1, {0}, (void *)EditChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 278, 0, 360, 100, 40, {6,6,5,7,7,5,0,0}, 0x0, 1, {0}, (void *)EditChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 279, 0, 400, 100, 40, {7,7,6,8,8,6,0,0}, 0x0, 1, {0}, (void *)EditChatMessage, 0, 0x0},
    {0, MENU_SCREEN_MANO, 86, 0, 440, 100, 40, {8,8,7,0,0,7,0,0}, 0x8000, 1, {0}, 0, 0, 0x0},
    {0, 0, 0, 0, 114, 100, 6, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, 0, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 160, 120, 120, 500, 40, {0,0,0,0,0,0,0,0}, 0x0, 0, {0}, (void *)SaveChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 161, 120, 160, 500, 40, {1,1,1,1,1,1,0,0}, 0x0, 0, {0}, (void *)SaveChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 162, 120, 200, 500, 40, {2,2,2,2,2,2,0,0}, 0x0, 0, {0}, (void *)SaveChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 163, 120, 240, 500, 40, {3,3,3,3,3,3,0,0}, 0x0, 0, {0}, (void *)SaveChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 164, 120, 280, 500, 40, {4,4,4,4,4,4,0,0}, 0x0, 0, {0}, (void *)SaveChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 165, 120, 320, 500, 40, {5,5,5,5,5,5,0,0}, 0x0, 0, {0}, (void *)SaveChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 166, 120, 360, 500, 40, {6,6,6,6,6,6,0,0}, 0x0, 0, {0}, (void *)SaveChatMessage, 0, 0x0},
    {0, MENU_SCREEN_CHAT_MESSAGES, 167, 120, 400, 500, 40, {7,7,7,7,7,7,0,0}, 0x0, 0, {0}, (void *)SaveChatMessage, 0, 0x0},
};
// GLOBAL: ROADRASH 0x0046ce80
int g_nQuickChatControlCount = 18;

// GLOBAL: ROADRASH 0x0046ce88
MenuControl g_popupChatMessage[2] = {
    {0, 0, 0, 316, 90, 240, 30, {0, 0, 0, 0, 0, 0, 0, 0},
     0x8030, 0, {0, 0, 0}, ExecuteDialogCallback, 0, 0x4850},
    {0, 0, 184, 316, 0, 324, 57, {1, 1, 1, 1, 1, 1, 0, 0},
     0x10, 1, {0, 0, 0}, SubmitChatText, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x0046cef8
DWORD g_adwRaceResultLocaleIds[3] = {427, 428, 429};
// GLOBAL: ROADRASH 0x0046cf04
DWORD g_dwModemTickCounter = 0xffffffff;

extern int g_nChatLogLines;
void __fastcall RenderDialogItem(MenuControl *, MenuControl *);

// AppendChatLog @ 0x0042f920 -- __cdecl variadic; six-line rolling chat log.
// The original drops the first line with strcpy and appends a newline if absent.
// FUNCTION: ROADRASH 0x0042f920
void __cdecl AppendChatLog(const char *pszFormat, ...)
{
    char szMessage[128];
    char *pNewline = strchr(g_szChatLog, '\n');
    va_list args;
    va_start(args, pszFormat);
    vsprintf(szMessage, pszFormat, args);
    va_end(args);
    if (g_nChatLogLines == 6) {
        strcpy(g_szChatLog, pNewline + 1);
    } else {
        ++g_nChatLogLines;
    }
    if (szMessage[strlen(szMessage) - 1] != '\n') {
        strcat(szMessage, "\n");
    }
    strcat(g_szChatLog, szMessage);
    if (g_abNetworkChatControls[0].hWnd) {
        RenderDialogItem(&g_abNetworkChatControls[0], 0);
    }
}

#include "MENUINPUT.H"
extern MenuControl g_abNetworkChatControls[2];

// UpdateDialogText @ 0x0042fa30 -- __cdecl variadic; unchanged text does not redraw or broadcast.
// Retail leaves packet byte zero uninitialized; only bytes 1 onward hold the message.
// FUNCTION: ROADRASH 0x0042fa30
void __cdecl UpdateDialogText(const char *pszFormat, ...)
{
    char szMessage[128];
    char abPacket[64];
    va_list args;

    va_start(args, pszFormat);
    vsprintf(szMessage, pszFormat, args);
    va_end(args);
    if (strcmp(g_szDlgMessage, szMessage)) {
        strcpy(g_szDlgMessage, szMessage);
        if (g_abNetworkChatControls[1].hWnd) {
            RenderDialogItem(&g_abNetworkChatControls[1], 0);
        }
        if (g_bIsNetworkHost) {
            strncpy(abPacket + 1, g_szDlgMessage, 0x3b);
            BroadcastNetworkMessage(0, 2, abPacket, strlen(abPacket + 1) + 2);
        }
    }
}

// GetRacerName @ 0x0042fb10 -- __fastcall(ECX = client slot); the roster's 0x20-byte slot, name at +0x0c.
// This lookup follows UpdateDialogText, not the earlier HUD display-name selector.
// FUNCTION: ROADRASH 0x0042fb10
char *__fastcall GetRacerName(int nClient)
{
    return (char *)g_abSessionRoster + nClient * SESSION_STRIDE + PLAYER_NAME;
}

#include "CHATSTATE.H"
extern char *g_pQuickChatValueName;

// Later native code blocks live in CHATLOAD.C.
// All original data definitions retain this storage owner.

#include "RACEWIRE.H"
#include "RACERFLOW.H"

extern struct Racer *g_pPlayerRacer;
extern struct Racer *g_pCopRacer;
// COPPENDING.C defines both cop flags at their retail addresses; RACEWIRE.H declares them.
extern BYTE g_bCopAnnouncementPending;
extern BYTE g_abClientRaceFinished[NETWORK_CLIENT_COUNT];
extern DWORD g_dwFrameCounter;

// IsNetworkClientRacing @ 0x0042fb20 -- __fastcall(ECX = client index), boolean result in AL only.
// FUNCTION: ROADRASH 0x0042fb20
char __fastcall IsNetworkClientRacing(int nClient)
{
    if (g_abSessionRoster[nClient * SESSION_STRIDE + SESSION_ACTIVE] && !g_abClientRaceFinished[nClient]) return 1;
    return 0;
}

extern RaceStatePacket g_aNetIncomingOwnerRequest[RACER_SLOT_COUNT];

extern struct RacerTable g_apRacers;

extern BYTE g_bPlayerFinishPlace;

// Later native code blocks live in CLIENTCOUNT.C, COPSTATE.C, COPPENDING.C.

// GetRiderDataByte @ 0x0042fb40 -- __fastcall(ECX = client); AL = the client's joined flag.
// FUNCTION: ROADRASH 0x0042fb40
char __fastcall GetRiderDataByte(int nClient)
{
    return g_abSessionRoster[nClient * SESSION_STRIDE + SESSION_ACTIVE];
}

// ROSTEXT.C's original header/declaration order is retained for byte-exact code.

extern MenuControl g_abNetworkChatControls[2];
void __fastcall BroadcastNetworkMessage(int, DWORD, const void *, DWORD);

char *__fastcall GetRacerName(int nClient);

extern char *g_pQuickChatValueName;

// LoadChatMessages @ 0x0042fb50 -- __fastcall(ECX = registry key).
// Follows the text/client lookups in retail; the registry helper is not part of the
// much later ReadVideoSettings code even though that function calls it.
// FUNCTION: ROADRASH 0x0042fb50
void __fastcall LoadChatMessages(HKEY hKey)
{
    DWORD nBytes;
    int nIndex;
    for (nIndex = 0; nIndex < CHAT_MESSAGE_COUNT; nIndex++) {
        g_pQuickChatValueName[5] = (char)(nIndex + '1');
        nBytes = CHAT_MESSAGE_BYTES;
        RegQueryValueEx(hKey, g_pQuickChatValueName, 0, 0, g_QuickChatRegistryState.abChatMessages[nIndex], &nBytes);
    }
}

// CountRiderDataEntries @ 0x0042fbb0 -- __cdecl; active byte is roster + 7, stride 0x20.
// FUNCTION: ROADRASH 0x0042fbb0
int CountRiderDataEntries(void)
{
    int nCount = 0;
    BYTE *pActive = g_abSessionRoster + SESSION_ACTIVE;

    do {
        if (*pActive) ++nCount;
        pActive += SESSION_STRIDE;
    } while (pActive < g_abSessionRoster + NETWORK_CLIENT_COUNT * SESSION_STRIDE + SESSION_ACTIVE);
    return nCount;
}

// Later native code blocks live in ROSTERREADY.C, ROSTERUPDATE.C.

#include "RACERCONTROL.H"
#include "RACEFORWARD.H"
#include "RACEINPUTPKT.H"

// HaveAllClientsFinished @ 0x0042fbd0 -- __cdecl, boolean result in AL only.
// On the host, client slots 1..7 must either be inactive or have the +6 byte
// HandleRaceFinish sets when that client leaves the race. Slot zero is not examined.
// FUNCTION: ROADRASH 0x0042fbd0
char HaveAllClientsFinished(void)
{
    BYTE *pActive;

    if (g_bIsNetworkHost) {
        pActive = g_abSessionRoster + SESSION_STRIDE + SESSION_ACTIVE;
        do {
            if (*pActive && !pActive[SESSION_FINISHED - SESSION_ACTIVE]) return 0;
            pActive += SESSION_STRIDE;
        } while (pActive < g_abSessionRoster + NETWORK_CLIENT_COUNT * SESSION_STRIDE + SESSION_ACTIVE);
    }
    return 1;
}

// Later native code blocks follow at the end of this file and in COPPENDING.C.
// All original data definitions retain this storage owner.

// ExecuteDialogCallback @ 0x0042fc00 -- __fastcall(ECX = control).
// The nonzero next-screen field is passed to the first callback before focus restoration.
// Kept separate from HandleDialogCommand @ 0x00423200 so its aligned 0x40-byte
// slot links beside the lobby callbacks, not ahead of the window/JPEG block.
// FUNCTION: ROADRASH 0x0042fc00
int __fastcall ExecuteDialogCallback(MenuControl *pControl)
{
    if (pControl->nNextScreen) {
        g_pfnLobbyPopupApplySelection(pControl->nNextScreen);
        ResetDialogFocus();
        if (g_QuickChatRegistryState.pfnCallback) {
            return g_QuickChatRegistryState.pfnCallback((DWORD *)pControl);
        }
        return 0;
    }
    ResetDialogFocus();
    return 0;
}

// LobbyOpenHostLevelPopup @ 0x0042fc40 -- __fastcall(ECX = unused control); host's level popup.
// FUNCTION: ROADRASH 0x0042fc40
DWORD __fastcall LobbyOpenHostLevelPopup(DWORD *pControl)
{
    g_pfnLobbyPopupApplySelection = SelectPlayerLevel;
    g_QuickChatRegistryState.pfnCallback = LobbyOpenHostCarsPopup;
    ArrangeDialogControls(6, g_popupHostLevel, g_abLocalPlayer[PLAYER_LEVEL] + 1);
    return 0;
}

// LobbyOpenHostCarsPopup @ 0x0042fc70 -- __fastcall(ECX = unused control); host's traffic (cars) popup.
// FUNCTION: ROADRASH 0x0042fc70
DWORD __fastcall LobbyOpenHostCarsPopup(DWORD *pControl)
{
    g_pfnLobbyPopupApplySelection = SelectHostCars;
    g_QuickChatRegistryState.pfnCallback = LobbyOpenHostTransportPopup;
    ArrangeDialogControls(3, g_popupHostCars, g_nNetworkTrafficEnabled + 1);
    return 0;
}

// LobbyOpenHostTransportPopup @ 0x0042fca0 -- __fastcall(ECX = unused control); host transport popup.
// FUNCTION: ROADRASH 0x0042fca0
DWORD __fastcall LobbyOpenHostTransportPopup(DWORD *pControl)
{
    g_pfnLobbyPopupApplySelection = SelectHostTransport;
    g_QuickChatRegistryState.pfnCallback = LobbyOpenHostAiBikersPopup;
    rr95_lan_transport_choices(&g_popupHostTransport[1].bEnabled, &g_popupHostTransport[3].bEnabled, &g_nNetworkTransport); ArrangeDialogControls(4, g_popupHostTransport, g_nNetworkTransport - LOBBY_TRANSPORT_BASE);
    return 0;
}

// SelectHostTransport @ 0x0042fce0 -- __fastcall(ECX = 1-based transport selection).
// TAPI starts immediately; successful setup skips the AI bikers popup and stages characters.
// FUNCTION: ROADRASH 0x0042fce0
void __fastcall SelectHostTransport(int nTransport)
{
    g_nNetworkTransport = nTransport + LOBBY_TRANSPORT_BASE;
    if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI && StartHostSession())
        g_QuickChatRegistryState.pfnCallback = LobbyEnterCharacterScreen;
}

// LobbyEnterCharacterScreen @ 0x0042fd10 -- __fastcall(ECX = unused control); characters return to lobby.
// FUNCTION: ROADRASH 0x0042fd10
DWORD __fastcall LobbyEnterCharacterScreen(DWORD *pControl)
{
    StagePendingScreen(MENU_SCREEN_CHARACTERS, SESSION_SCREEN_LOBBY);
    return MENU_SCREEN_CHARACTERS;
}

// StartHostSession @ 0x0042fd30 -- __cdecl; AL reports host-creation success.
// FUNCTION: ROADRASH 0x0042fd30
char StartHostSession(void)
{
    g_bIsNetworkHost = 1;
    InitializeRiderDataSlot(0);
    if (HandleDialogFlow(g_nNetworkTransport)) {
        InitializeDialogState(0);
        return 1;
    }
    CloseDialogSession(0);
    g_QuickChatRegistryState.pfnCallback = 0;
    return 0;
}

// Later native code blocks live in HOSTOPTIONS.C, CHATENTRY.C.
// All original data definitions retain this storage owner.

#include "SESSIONMSG.H"

// The complete lobby control image and callbacks live in LOBBYTAB.C.
extern MenuControl g_manoControls[6];
extern BYTE g_bDialogTimerActive;
extern WORD g_awClientAddressPorts[NETWORK_CLIENT_COUNT];
extern int g_nNetworkBikerMode;
extern char g_szLocalHostName[80];

// InitializeRiderDataSlot @ 0x0042fd70 -- __fastcall(ECX = assigned local client).
// FUNCTION: ROADRASH 0x0042fd70
void __fastcall InitializeRiderDataSlot(int nClient)
{
    g_abLocalPlayer[PLAYER_CLIENT] = (BYTE)nClient;
    g_abLocalPlayer[PLAYER_COURSE] = 0;
    memset(g_abSessionRoster, 0, NETWORK_CLIENT_COUNT * SESSION_STRIDE);
    memcpy(SESSION_SLOTS + nClient, g_abLocalPlayer, sizeof(struct SessionSlot));
}

// Later native code blocks live in SESSIONUI.C, SESSIONPACK.C, SESSIONJOIN.C, SESSIONDEPART.C, SESSIONACK.C.
// All original data definitions retain this storage owner.

// TAPIDIAL.H declares InitiateNetworkConnection's whole DWORD result: ShowRosterDialog consumes
// all of EAX, unlike the inner connection path's AL-only callers.
#include "TAPIDIAL.H"

// HandleDialogFlow @ 0x0042fdb0 -- __fastcall(ECX = transport id); starts the host.
// The two formatted IPX strings are variadic ShowErrorMessage arguments. The network
// and node fields begin at sockaddr offsets 2 and 6.
// FUNCTION: ROADRASH 0x0042fdb0
DWORD __fastcall HandleDialogFlow(int nTransport)
{
    BYTE abAddress[16];
    char szNode[20], szNetwork[20];
    DWORD dwResult;

    PushDialogCursor();
    if (nTransport != NETWORK_TRANSPORT_TAPI) {
        g_dwNetPublishBits = 1;
        dwResult = (BYTE)InitializeNetworkLayer();
        if (dwResult) {
            // STRING: ROADRASH 0x0046cf0c
            ResetAllNetworkClients((DWORD *)"IDLE", g_bIsNetworkHost);
            if (nTransport == ROSTER_IPX) {
                GetLocalAddress(abAddress, 0);
                EncodeHexString(szNetwork, abAddress + 2, 4);
                EncodeHexString(szNode, abAddress + 6, 6);
                ShowErrorMessage(g_pLocaleStrings[13], g_pLocaleStrings[422], szNetwork, szNode);
            }
        }
    } else {
        g_dwNetPublishBits = 3;
        g_bRaceChallengeInProgress = 0;
        g_nNetworkBikerMode = 0;
        dwResult = ShowNetworkSetupDialog() && ShowMessageDialog(1, g_pLocaleStrings[310]) == IDOK;
    }
    PopDialogCursor();
    return dwResult;
}

// Later native code blocks live in LOBBYJOIN.C.
// All original data definitions retain this storage owner.

// LOBBYMENU.C's original header/declaration order is retained for byte-exact code.

char StartHostSession(void);

// LobbyOpenHostAiBikersPopup @ 0x0042fea0 -- __fastcall(ECX = unused control); host's AI bikers popup.
// FUNCTION: ROADRASH 0x0042fea0
DWORD __fastcall LobbyOpenHostAiBikersPopup(DWORD *pControl)
{
    g_pfnLobbyPopupApplySelection = SelectHostAiBikers;
    g_QuickChatRegistryState.pfnCallback = LobbyEnterCharacterScreen;
    ArrangeDialogControls(3, g_popupHostAiBikers, g_nNetworkBikerMode + 1);
    return 0;
}

// SelectHostAiBikers @ 0x0042fed0 -- __fastcall(ECX = 1-based mode); zero still starts the host.
// FUNCTION: ROADRASH 0x0042fed0
void __fastcall SelectHostAiBikers(int nMode)
{
    if (nMode) g_nNetworkBikerMode = nMode - 1;
    StartHostSession();
}

// SelectHostCars @ 0x0042fee0 -- __fastcall(ECX = 1-based row: disable or enable cars).
// FUNCTION: ROADRASH 0x0042fee0
void __fastcall SelectHostCars(int nCarsRow)
{
    if (nCarsRow) g_nNetworkTrafficEnabled = nCarsRow - 1;
}

// LobbyOpenJoinTransportPopup @ 0x0042fef0 -- __fastcall(ECX = unused control); join transport popup.
// FUNCTION: ROADRASH 0x0042fef0
DWORD __fastcall LobbyOpenJoinTransportPopup(DWORD *pControl)
{
    g_pfnLobbyPopupApplySelection = OpenDialogWindow;
    g_QuickChatRegistryState.pfnCallback = LobbyEnterCharacterScreen;
    rr95_lan_transport_choices(&g_popupJoinTransport[1].bEnabled, &g_popupJoinTransport[3].bEnabled, &g_nNetworkTransport); ArrangeDialogControls(4, g_popupJoinTransport, g_nNetworkTransport - LOBBY_TRANSPORT_BASE);
    return 0;
}

// LOBBYCONNECT.C's original header/declaration order is retained for byte-exact code.
// TAPIDIAL.H declares InitiateNetworkConnection's whole DWORD result: ShowRosterDialog consumes
// all of EAX, unlike the inner connection path's AL-only callers.

// OpenDialogWindow @ 0x0042ff30 -- __fastcall(ECX = 1-based transport selection).
// The 0x13-byte join record initializes only bClient here. GetLocalAddress fills
// the socket prefix only for non-TAPI transports. The original tests udp.sin_port even for IPX.
// FUNCTION: ROADRASH 0x0042ff30
void __fastcall OpenDialogWindow(int nTransport)
{
    struct JoinPacket join;
    const char *pszPeer;
    int nResult;

    g_nNetworkTransport = nTransport + LOBBY_TRANSPORT_BASE;
    g_bHasJoinedNetwork = 1;
    if (ShowRosterDialog(g_nNetworkTransport)) {
        join.bClient = 0;
        InitializeDialogState(0);
        if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
            RouteNetworkMessage(0, SESSION_JOIN, &join, 0x13);
            pszPeer = GetSelectedPhonebookName();
        } else {
            char bUsed;
            int nClient;

            CloseNetworkSocket(0);
            do {
                GetLocalAddress(&join, 1);
                bUsed = 0;
                for (nClient = 0; nClient < NETWORK_CLIENT_COUNT; ++nClient) {
                    if (g_SelectedHostEntry.awPorts[nClient] == join.address.udp.sin_port) bUsed = 1;
                }
            } while (bUsed);
            rr95_lan_join_address(g_nNetworkTransport == SESSION_UDP, &join, &g_SelectedHostEntry); InitializeNetworkClient(0, (const union PeerAddress *)&g_SelectedHostEntry);
            ResetClientConnection(0);
            g_dwSessionCounter = 1;
            SendNetworkDatagram(&g_SelectedHostEntry, SESSION_JOIN, (const char *)&join, 0x13);
            pszPeer = g_SelectedHostEntry.szName;
        }
        nResult = ShowMessageDialog(1, g_pLocaleStrings[318], pszPeer);
        switch (nResult) {
        case IDCANCEL:
            break;
        case 4:
        case 5:
            ShowErrorMessage(0, g_pLocaleStrings[417]);
            break;
        default:
            SetCursor(LoadCursor(0, IDC_WAIT));
            return;
        }
        CloseDialogSession(0);
        g_QuickChatRegistryState.pfnCallback = 0;
    } else {
        g_bHasJoinedNetwork = 0;
        DecrementSessionCounter(0, 0);
        g_QuickChatRegistryState.pfnCallback = 0;
    }
}

// ShowRosterDialog @ 0x00430080 -- __fastcall(ECX = transport id); starts joining.
// A direct serial result of 2 is returned unchanged; only modem result 1 waits for
// the connection dialog. Every path balances the visible-cursor nesting count.
// FUNCTION: ROADRASH 0x00430080
DWORD __fastcall ShowRosterDialog(int nTransport)
{
    DWORD dwResult;

    PushDialogCursor();
    if (nTransport != NETWORK_TRANSPORT_TAPI) {
        g_dwNetPublishBits = 1;
        dwResult = (BYTE)InitializeNetworkLayer();
        if (dwResult) {
            ResetAllNetworkClients((DWORD *)"IDLE", g_bIsNetworkHost);
            dwResult = rr95_lan_game_list(nTransport, &g_pRosterHead, &g_SelectedHostEntry);
        }
    } else {
        g_dwNetPublishBits = 3;
        g_bRaceChallengeInProgress = 0;
        g_nNetworkBikerMode = 0;
        dwResult = InitiateNetworkConnection();
        if (dwResult == 1) dwResult = ShowMessageDialog(1, g_pLocaleStrings[311], GetSelectedPhonebookName()) == IDOK;
        if (!dwResult) CloseDialogSession(0);
    }
    PopDialogCursor();
    return dwResult;
}

// SESSION.C's original header/declaration order is retained for byte-exact code.

extern int g_nLobbyStatus;
extern int g_nNetworkState;
// The complete lobby control image and callbacks live in LOBBYTAB.C.
extern MenuControl g_manoControls[6];
extern BYTE g_bDialogTimerActive;
extern WORD g_awClientAddressPorts[NETWORK_CLIENT_COUNT];
extern int g_nNetworkBikerMode;
// InitializeNetworkLayer @ 0x004426c0 passes this buffer and 0x50 to gethostname.
extern char g_szLocalHostName[80];

// InitializeDialogState @ 0x00430140 -- __fastcall(ECX = optional menu control).
// FUNCTION: ROADRASH 0x00430140
int __fastcall InitializeDialogState(MenuControl *pControl)
{
    BYTE bNetwork = g_bHasJoinedNetwork | g_bIsNetworkHost;

    g_manoControls[0].bEnabled = !bNetwork;
    g_manoControls[1].bEnabled = !bNetwork;
    g_manoControls[5].bEnabled = bNetwork;
    if (g_bIsNetworkHost) bNetwork = CountRiderDataEntries() > 1;
    g_manoControls[2].bEnabled = bNetwork;
    SetGameMode(GAME_MODE_NETWORK);
    if (g_bIsNetworkHost && !g_bDialogTimerActive && g_nLobbyStatus != 2 && g_nNetworkTransport != NETWORK_TRANSPORT_TAPI) {
#if defined(_WIN64)
        SetTimer(g_dwMainWindow, SESSION_TIMER, 500, RefreshRosterDialog);
#else
        SetTimer(g_dwMainWindow, SESSION_TIMER, 500, (TIMERPROC)RefreshRosterDialog);
#endif
        g_bDialogTimerActive = 1;
    }
    if (pControl) return pControl->nNextScreen;
    return 0;
}

// RefreshRosterDialog @ 0x004301e0 -- __stdcall TIMERPROC; all four arguments unused, RET 0x10.
// FUNCTION: ROADRASH 0x004301e0
#if defined(_WIN64)
void CALLBACK RefreshRosterDialog(HWND hWnd, UINT nMessage, UINT_PTR nTimer, DWORD dwTime)
#else
void CALLBACK RefreshRosterDialog(HWND hWnd, UINT nMessage, UINT nTimer, DWORD dwTime)
#endif
{
    struct JoinPacket packet;
    int nCount;
    int nFree;

    if (!g_bIsNetworkHost) return;
    nCount = CountRiderDataEntries();
    nFree = NETWORK_CLIENT_COUNT - nCount;
    BuildRosterStatus(nFree, nFree == 0);
    if (nCount == 1) UpdateDialogText(g_pLocaleStrings[391], nFree);
    else if (nFree) UpdateDialogText(g_pLocaleStrings[223], nCount, nFree);
    else UpdateDialogText(g_pLocaleStrings[392], nCount);
    while (ReceiveUdpPacket(&packet, sizeof(packet))) HandleJoinPacket(&packet);
}


// BuildRosterStatus @ 0x00430290 -- __fastcall(ECX = free slots, EDX = status).
// FUNCTION: ROADRASH 0x00430290
void __fastcall BuildRosterStatus(int nFree, int nStatus)
{
    struct RosterPacket packet;

    GetLocalAddress(packet.abAddress, 0);
    packet.bFreeSlots = (BYTE)nFree;
    packet.bLevel = g_abLocalPlayer[PLAYER_LEVEL];
    g_nLobbyStatus = nStatus;
    packet.bStatus = (BYTE)nStatus;
    packet.bMode = (BYTE)g_nNetworkBikerMode;
    packet.bCars = (BYTE)g_nNetworkTrafficEnabled;
    memcpy(packet.awPorts, g_awClientAddressPorts, sizeof(packet.awPorts));
    strcpy(packet.szName, g_abLocalPlayer[PLAYER_NAME] ? (char *)g_abLocalPlayer + PLAYER_NAME : g_szLocalHostName);
    SendBroadcastPacket(&packet, sizeof(packet));
}

// LOBBYMENU.C's original header/declaration order is retained for byte-exact code.

char StartHostSession(void);

// LobbyEnterChatMessages @ 0x00430350 -- __fastcall(ECX = unused control).
// The eight quick-chat labels point into the existing profile strings, not copies.
// FUNCTION: ROADRASH 0x00430350
DWORD __fastcall LobbyEnterChatMessages(DWORD *pControl)
{
    int nSlot;

    for (nSlot = 0; nSlot < CHAT_MESSAGE_COUNT; ++nSlot)
        g_pLocaleStrings[160 + nSlot] = (char *)g_QuickChatRegistryState.abChatMessages[nSlot];
    return MENU_SCREEN_CHAT_MESSAGES;
}

#include "UIRENDER.H"

extern char *g_pQuickChatValueName;

// The saved control at 0x00497404 aliases the existing network block in FRONTEND.H.

enum { CHAT_EDIT_OFFSET = 10, CHAT_TEXT_ID = 160, CHAT_EDIT_ID = 184 };

// EditChatMessage @ 0x00430380 -- __fastcall(ECX = quick-chat selection row).
// Image callback at 0x0046cabc; bytes through RET at 0x004303ec. Disable the
// left column up to its zero-id sentinel, then activate the corresponding editor.
// FUNCTION: ROADRASH 0x00430380
DWORD __fastcall EditChatMessage(MenuControl *pControl)
{
    MenuControl *pRow = g_quickChatControls;
    MenuControl *pEdit;

    while (pRow->dwCtrlId) {
        pRow->bEnabled = 0;
        ++pRow;
    }
    pEdit = pControl + CHAT_EDIT_OFFSET;
    g_pQuickChatRow = pControl;
    pEdit->bEnabled = 1;
    pEdit->dwCtrlId = CHAT_EDIT_ID;
    RefreshDialogFocus(pEdit->hWnd);
    InitializeTextInput(pEdit, (char *)g_QuickChatRegistryState.abChatMessages[pControl - g_quickChatControls], 60);
    return 0;
}

// SaveChatMessage @ 0x004303f0 -- __fastcall(ECX = quick-chat edit row).
// Persists ChatF1..ChatF8.
// Escape restores the row without a write; Enter writes a terminating REG_SZ.
// FUNCTION: ROADRASH 0x004303f0
DWORD __fastcall SaveChatMessage(MenuControl *pControl)
{
    int nIndex = pControl - (g_quickChatControls + CHAT_EDIT_OFFSET);
    HKEY hKey;

    if (pControl->dwDrawFlags == VK_RETURN) {
        if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hKey)) {
            g_pQuickChatValueName[5] = (char)(nIndex + '1');
            RegSetValueEx(hKey, g_pQuickChatValueName, 0, REG_SZ, g_QuickChatRegistryState.abChatMessages[nIndex],
                          strlen((char *)g_QuickChatRegistryState.abChatMessages[nIndex]) + 1);
            RegCloseKey(hKey);
        }
    }
    pControl->bEnabled = 0;
    pControl->dwCtrlId = nIndex + CHAT_TEXT_ID;
    MarkDialogDirty(g_quickChatControls);
    return 0;
}

// MarkDialogDirty @ 0x004304b0 -- __fastcall(ECX = first left-column row).
// Re-enables rows up to the zero-id sentinel, then restores the saved HWND focus.
// FUNCTION: ROADRASH 0x004304b0
void __fastcall MarkDialogDirty(MenuControl *pControl)
{
    while (pControl->dwCtrlId) {
        pControl->bEnabled = 1;
        ++pControl;
    }
    RefreshDialogFocus(g_pQuickChatRow->hWnd);
}

void __fastcall DecrementSessionCounter(int, const void *);

enum { NETWORK_LEAVE = 9, NETWORK_COPY = 0x1 };

// BroadcastNetworkMessage @ 0x004304e0 -- __fastcall(ECX = excluded client, EDX = tag).
// FUNCTION: ROADRASH 0x004304e0
void __fastcall BroadcastNetworkMessage(int nExcluded, DWORD dwTag, const void *pData, DWORD dwSize)
{
    DWORD nSkip = nExcluded;
    DWORD nClient;
    for (nClient = 1; nClient < NETWORK_CLIENT_COUNT; ++nClient) {
        if (g_abSessionRoster[nClient * SESSION_STRIDE + SESSION_ACTIVE] && nClient != nSkip) ProcessNetworkMessage(nClient, pData, dwTag, dwSize, NETWORK_COPY);
    }
}

// Later native code blocks live in SESSIONLEAVE.C, SESSIONDECREMENT.C.
// All original data definitions retain this storage owner.

// RouteNetworkMessage @ 0x00430530 -- __fastcall(ECX = client, EDX = tag); payload and size on stack, RET 8.
// FUNCTION: ROADRASH 0x00430530
void __fastcall RouteNetworkMessage(int nClient, DWORD dwTag, const void *pData, DWORD dwSize)
{
    if (g_bIsNetworkHost && !nClient) {
        BroadcastNetworkMessage(0, dwTag, pData, dwSize);
        return;
    }
    ProcessNetworkMessage(nClient, pData, dwTag, dwSize, 1);
}

DWORD __fastcall SendNetworkPacket(int nClient, BYTE *pPacket, DWORD dwSize);

// SendMessageToOtherRiders @ 0x00430570 -- __fastcall(ECX = excluded client, EDX = frame), size on stack.
// FUNCTION: ROADRASH 0x00430570
void __fastcall SendMessageToOtherRiders(int nExcluded, BYTE *pPacket, DWORD dwSize)
{
    int nClient;
    BYTE *pActive;

    nClient = 1;
    pActive = g_abSessionRoster + SESSION_STRIDE + SESSION_ACTIVE;
    do {
        if (*pActive && nClient != nExcluded) SendNetworkPacket(nClient, pPacket, dwSize);
        pActive += SESSION_STRIDE;
        ++nClient;
    } while (pActive < g_abSessionRoster + NETWORK_CLIENT_COUNT * SESSION_STRIDE + SESSION_ACTIVE);
}

// SendMessageToRider @ 0x004305c0 -- __fastcall(ECX = client, EDX = frame), size on stack.
// On the host, client zero means every occupied remote slot; other destinations use the packet sender.
// FUNCTION: ROADRASH 0x004305c0
void __fastcall SendMessageToRider(int nClient, BYTE *pPacket, DWORD dwSize)
{
    if (g_bIsNetworkHost && !nClient) {
        SendMessageToOtherRiders(0, pPacket, dwSize);
        return;
    }
    SendNetworkPacket(nClient, pPacket, dwSize);
}

int __fastcall SubmitChatText(MenuControl *);

extern MenuControl g_popupChatMessage[2];
extern char g_szChatInput[60];
extern void (__fastcall *g_pfnLobbyPopupApplySelection)(int);

enum { NETWORK_CHAT_MESSAGE = 1 };

// SendRiderPacket @ 0x004305f0 -- __fastcall(ECX = chat text).
// The frame is a client byte followed by the NUL-terminated text. Its size includes
// both the client byte and terminator; AppendChatLog receives the text as its format.
// FUNCTION: ROADRASH 0x004305f0
void __fastcall SendRiderPacket(const char *pszText)
{
    BYTE abMessage[64];

    abMessage[0] = g_abLocalPlayer[PLAYER_CLIENT];
    strcpy((char *)abMessage + 1, pszText);
    RouteNetworkMessage(0, NETWORK_CHAT_MESSAGE, abMessage, strlen((char *)abMessage + 1) + 2);
    AppendChatLog(pszText);
}

// SubmitChatText @ 0x00430660 -- __fastcall(ECX = text-input control), EAX = zero.
// The callback address comes from the second control at 0x0046cec0; Enter sends nonempty text.
// FUNCTION: ROADRASH 0x00430660
int __fastcall SubmitChatText(MenuControl *pControl)
{
    if (pControl->dwDrawFlags == VK_RETURN && g_szChatInput[0]) {
        SendRiderPacket(g_szChatInput);
    }
    ResetDialogFocus();
    return 0;
}

// SelectRiderSlot @ 0x00430690 -- __fastcall(ECX = hotkey slot).
// Slots 0..7 send stored chat strings; every larger unsigned value opens text entry.
// FUNCTION: ROADRASH 0x00430690
void __fastcall SelectRiderSlot(UINT nSlot)
{
    if (nSlot >= 8) {
        ArrangeDialogControls(2, g_popupChatMessage, 1);
        g_szChatInput[0] = 0;
        InitializeTextInput(g_popupChatMessage + 1, g_szChatInput, 60);
    } else if (g_QuickChatRegistryState.abChatMessages[nSlot][0]) {
        SendRiderPacket((char *)g_QuickChatRegistryState.abChatMessages[nSlot]);
    }
}

// SESSION.C's original header/declaration order is retained for byte-exact code.

extern int g_nLobbyStatus;
extern int g_nNetworkState;
// The complete lobby control image and callbacks live in LOBBYTAB.C.
extern MenuControl g_manoControls[6];
extern BYTE g_bDialogTimerActive;
extern WORD g_awClientAddressPorts[NETWORK_CLIENT_COUNT];
extern int g_nNetworkBikerMode;
// InitializeNetworkLayer @ 0x004426c0 passes this buffer and 0x50 to gethostname.
extern char g_szLocalHostName[80];

void __fastcall BuildRosterStatus(int nFree, int nStatus);

// CreateRiderDataPacket @ 0x004306e0 -- __fastcall(ECX = recipient, EDX = roster slot).
// FUNCTION: ROADRASH 0x004306e0
void __fastcall CreateRiderDataPacket(int nRecipient, DWORD dwClient)
{
    struct RiderInfoMessage packet;
    struct SessionSlot *pSlot = SESSION_SLOTS + dwClient;
    const char *pszName;

    if (g_abLocalPlayer[PLAYER_CLIENT] == dwClient) {
        memcpy(pSlot, g_abLocalPlayer, sizeof(*pSlot));
        if (!pSlot->szName[0]) {
            pszName = g_szLocalHostName[0] ? g_szLocalHostName : FormatNumberedPlayerName((BYTE)dwClient);
            strcpy(pSlot->szName, pszName);
        }
    }
    packet.bClient = (BYTE)dwClient;
    packet.bCharacter = pSlot->bCharacter;
    packet.bCourse = pSlot->bCourse;
    packet.bLevel = pSlot->bLevel;
    strcpy(packet.szName, pSlot->szName);
    if (packet.bCourse) AppendChatLog(g_pLocaleStrings[408], packet.szName, g_pLocaleStrings[packet.bCourse + 15]);
    RouteNetworkMessage(nRecipient, MESSAGE_RIDER_INFO, &packet, sizeof(packet));
    if (g_bIsNetworkHost) ProcessRosterEvent();
}

// ProcessRosterEvent @ 0x004307f0 -- __cdecl; once every rider is ready, a lone rider returns to the
// lobby and a group selects a track.
// FUNCTION: ROADRASH 0x004307f0
void ProcessRosterEvent(void)
{
    if (CheckAllRidersReady()) {
        *(BYTE *)&g_nNetworkState = 0;
        if (CountRiderDataEntries() == 1) {
            g_nLobbyStatus = 3;
            InitializeDialogState(0);
            SESSION_SLOTS->bCourse = 0;
            g_abLocalPlayer[PLAYER_COURSE] = 0;
            SwitchScreen(SESSION_SCREEN_LOBBY);
        } else {
            SelectRaceTrack();
        }
    } else if (!g_bDialogTimerActive) {
        UpdateDialogText(g_pLocaleStrings[312], CountActiveRiders(), CountRiderDataEntries());
    }
}

// ROSTER.C's original header/declaration order is retained for byte-exact code.

extern int g_nPendingRosterCheck;

int CountRiderDataEntries(void);

// CountActiveRiders @ 0x00430870 -- __cdecl; counts active slots with a nonzero track vote at +5.
// FUNCTION: ROADRASH 0x00430870
int CountActiveRiders(void)
{
    int nCount = 0;
    BYTE *pActive = g_abSessionRoster + SESSION_ACTIVE;

    do {
        if (*pActive && pActive[PLAYER_COURSE - SESSION_ACTIVE]) ++nCount;
        pActive += SESSION_STRIDE;
    } while (pActive < g_abSessionRoster + NETWORK_CLIENT_COUNT * SESSION_STRIDE + SESSION_ACTIVE);
    return nCount;
}

// CheckAllRidersReady @ 0x004308a0 -- __cdecl; AL return, state 1 means outstanding track votes.
// FUNCTION: ROADRASH 0x004308a0
char CheckAllRidersReady(void)
{
    int nReady;
    int nCount = CountRiderDataEntries();

    nReady = CountActiveRiders();
    if (nCount == nReady) {
        g_nPendingRosterCheck = 0;
        return 1;
    }
    g_nPendingRosterCheck = 1;
    return 0;
}

#include <stdlib.h>

#include "RESULT.H"
int GetRandomInt(void);
void __fastcall BeginRaceLoading(int nCourse);
void __fastcall BroadcastNetworkMessage(int, DWORD, const void *, DWORD);

#include "TRACKVOTE.H"

// SelectRaceTrack @ 0x004308d0 -- __cdecl; the last course starts as the leader and the others are
// compared with it, then the tie break walks all COURSE_COUNT courses before reseeding.
// Each roster slot holds the client's track vote in PLAYER_COURSE, beside SESSION_FINISHED and
// SESSION_ACTIVE; the packet carries the local player's PLAYER_LEVEL.
// FUNCTION: ROADRASH 0x004308d0
void SelectRaceTrack(void)
{
    int nCourse = COURSE_COUNT;
    int anVotes[7] = {0, 0, 0, 0, 0, 0, 0};
    struct TrackVotePacket packet;
    int nTies = 0;
    int nIndex;
    BYTE *pVote = g_abSessionRoster + PLAYER_COURSE;

    do {
        pVote[SESSION_FINISHED - PLAYER_COURSE] = 0;
        if (pVote[SESSION_ACTIVE - PLAYER_COURSE]) ++anVotes[*pVote];
        pVote += SESSION_STRIDE;
    } while (pVote < g_abSessionRoster + NETWORK_CLIENT_COUNT * SESSION_STRIDE + PLAYER_COURSE);
    for (nIndex = 1; nIndex < COURSE_COUNT; ++nIndex) {
        if (anVotes[nIndex] > anVotes[nCourse]) {
            nCourse = nIndex;
            nTies = 0;
        } else if (anVotes[nIndex] == anVotes[nCourse]) {
            ++nTies;
        }
    }
    if (nTies) {
        nTies = GetRandomInt() % (nTies + 1);
        for (nIndex = 1; nIndex <= COURSE_COUNT; ++nIndex) {
            if (anVotes[nIndex] == anVotes[nCourse] && !nTies--) {
                nCourse = nIndex;
                break;
            }
        }
    }
    SetRandomSeed(rand());
    packet.nSeed = GetRandomInt();
    packet.bCourse = (BYTE)nCourse;
    packet.bLevel = g_abLocalPlayer[PLAYER_LEVEL];
    BroadcastNetworkMessage(0, 4, &packet, sizeof(packet));
    UpdateDialogText(g_pLocaleStrings[402], packet.bLevel + 1,
                     g_pLocaleStrings[packet.bCourse + 15]);
    BeginRaceLoading(nCourse);
}

extern BYTE g_bNetworkRaceEntered;

enum { NETWORK_TAG_RACE_READY = 5 };

// ClearRiderSlot @ 0x004309f0 -- __fastcall(ECX = local client index).
// Clears this client's track vote and all eight race-finished flags, then announces the slot.
// FUNCTION: ROADRASH 0x004309f0
void __fastcall ClearRiderSlot(int nClient)
{
    BYTE bClient = (BYTE)nClient;

    g_bNetworkRaceEntered = 1;
    g_abSessionRoster[nClient * SESSION_STRIDE + PLAYER_COURSE] = 0;
    memset(g_abClientRaceFinished, 0, sizeof(g_abClientRaceFinished));
    if (g_bHasJoinedNetwork) RouteNetworkMessage(0, NETWORK_TAG_RACE_READY, &bClient, 1);
    else SendRosterUpdateMessage();
}

// ROSTER.C's original header/declaration order is retained for byte-exact code.

extern int g_nPendingRosterCheck;

int CountRiderDataEntries(void);

int CountActiveRiders(void);

char CheckAllRidersReady(void);

char FindNextRiderSlot(void);

// SendRosterUpdateMessage @ 0x00430a50 -- __cdecl; sends tag 5 once every active track vote is clear.
// FUNCTION: ROADRASH 0x00430a50
void SendRosterUpdateMessage(void)
{
    LARGE_INTEGER counter;
    BYTE bClient;

    if (FindNextRiderSlot()) {
        bClient = g_abLocalPlayer[PLAYER_CLIENT];
        RouteNetworkMessage(0, 5, &bClient, 1);
        QueryPerformanceCounter(&counter);
        PostMessage(g_dwMainWindow, WM_QUIT, 8, counter.LowPart);
    }
}

// FindNextRiderSlot @ 0x00430aa0 -- __cdecl; AL is true only when no active slot still has a track vote.
// FUNCTION: ROADRASH 0x00430aa0
char FindNextRiderSlot(void)
{
    int nClient;

    g_nPendingRosterCheck = 2;
    for (nClient = 0; nClient < NETWORK_CLIENT_COUNT; nClient++) {
        if (g_abSessionRoster[nClient * SESSION_STRIDE + SESSION_ACTIVE] &&
            g_abSessionRoster[nClient * SESSION_STRIDE + PLAYER_COURSE]) return 0;
    }
    g_nPendingRosterCheck = 0;
    return 1;
}

#include "ROSTERUI.H"
char CloseReceiveSocket(void);

// HandleRosterFinalize @ 0x00430ae0 -- __cdecl, called when entering screen 12.
// The low byte alone is the finalized gate. Sessions not over TAPI stop their lobby
// timer and close the discovery sockets before ProcessRosterEvent refreshes UI.
// FUNCTION: ROADRASH 0x00430ae0
void HandleRosterFinalize(void)
{
    if (!(BYTE)g_nNetworkState) {
        if (g_nNetworkTransport != NETWORK_TRANSPORT_TAPI) {
            KillTimer(g_dwMainWindow, SESSION_TIMER);
            g_bDialogTimerActive = 0;
            BuildRosterStatus(0, 2);
            CloseBroadcastSocket();
            CloseReceiveSocket();
        }
        ProcessRosterEvent();
        *(BYTE *)&g_nNetworkState = 1;
    }
}

// SESSION.C's original header/declaration order is retained for byte-exact code.

extern int g_nLobbyStatus;
extern int g_nNetworkState;
// The complete lobby control image and callbacks live in LOBBYTAB.C.
extern MenuControl g_manoControls[6];
extern BYTE g_bDialogTimerActive;
extern WORD g_awClientAddressPorts[NETWORK_CLIENT_COUNT];
extern int g_nNetworkBikerMode;
// InitializeNetworkLayer @ 0x004426c0 passes this buffer and 0x50 to gethostname.
extern char g_szLocalHostName[80];

void __fastcall InitializeRiderDataSlot(int nClient);

int __fastcall InitializeDialogState(MenuControl *pControl);

#if defined(_WIN64)
void CALLBACK RefreshRosterDialog(HWND hWnd, UINT nMessage, UINT_PTR nTimer, DWORD dwTime);
#else
void CALLBACK RefreshRosterDialog(HWND hWnd, UINT nMessage, UINT nTimer, DWORD dwTime);
#endif


void __fastcall BuildRosterStatus(int nFree, int nStatus);

void __fastcall CreateRiderDataPacket(int nRecipient, DWORD dwClient);

void ProcessRosterEvent(void);

// HandleJoinPacket @ 0x00430b30 -- __fastcall(ECX = writable 0x13-byte join packet).
// FUNCTION: ROADRASH 0x00430b30
void __fastcall HandleJoinPacket(struct JoinPacket *pPacket)
{
    int nOther;
    int nClient;
    BYTE *pActive;

    if (g_bIsNetworkHost) {
        if ((!g_nLobbyStatus || g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) && !pPacket->bClient) {
            nClient = 1;
            pActive = g_abSessionRoster + SESSION_STRIDE + SESSION_ACTIVE;
            do {
                if (!*pActive) {
                    pPacket->bClient = (BYTE)nClient;
                    pPacket->bBikerMode = (BYTE)g_nNetworkBikerMode;
                    pPacket->bTrafficEnabled = (BYTE)g_nNetworkTrafficEnabled;
                    if (g_nNetworkTransport != NETWORK_TRANSPORT_TAPI) {
                        if (!InitializeNetworkClient(nClient, &pPacket->address)) break;
                        if (g_nNetworkTransport == SESSION_UDP) g_awClientAddressPorts[nClient] = pPacket->address.udp.sin_port;
                        else g_awClientAddressPorts[nClient] = pPacket->address.ipx.wSocket;
                        ResetClientConnection(nClient);
                        g_dwSessionCounter = 1;
                    } else {
                        g_bPeerConnected = 1;
                        EndMessageDialog(1);
                    }
                    RouteNetworkMessage(nClient, SESSION_JOIN, pPacket, sizeof(*pPacket));
                    memset(SESSION_SLOTS + nClient, 0, sizeof(struct SessionSlot));
                    SESSION_SLOTS[nClient].bActive = 1;
                    nOther = 0;
                    pActive = g_abSessionRoster + SESSION_ACTIVE;
                    do {
                        if (nClient != nOther && *pActive) CreateRiderDataPacket(nClient, nOther);
                        pActive += SESSION_STRIDE;
                        ++nOther;
                    } while (pActive < g_abSessionRoster + NETWORK_CLIENT_COUNT * SESSION_STRIDE + SESSION_ACTIVE);
                    return;
                }
                pActive += SESSION_STRIDE;
                ++nClient;
            } while (pActive < g_abSessionRoster + NETWORK_CLIENT_COUNT * SESSION_STRIDE + SESSION_ACTIVE);
        }
        if (OpenNetworkSocket(&pPacket->address)) {
            ResetClientConnection(0);
            g_dwSessionCounter = 1;
            pPacket->bClient = 0;
            SendNetworkMessage(0, pPacket, SESSION_JOIN, sizeof(*pPacket), 1, ScheduleClientCloseAfterAcks);
        }
    } else {
        SetCursor(LoadCursor(0, IDC_ARROW));
        if (pPacket->bClient) {
            InitializeRiderDataSlot(pPacket->bClient);
            g_nNetworkBikerMode = pPacket->bBikerMode;
            g_nNetworkTrafficEnabled = pPacket->bTrafficEnabled;
            g_abSessionRoster[SESSION_ACTIVE] = 1;
            g_bPeerConnected = 1;
            EndMessageDialog(1);
            g_szChatLog[0] = 0;
            g_szDlgMessage[0] = 0;
            g_nChatLogLines = 0;
        } else {
            EndMessageDialog(5);
        }
    }
}

#include "SESSIONROSTER.H"

// CHATTEXT.C defines the locale ids with the rest of the chat unit's data.
extern DWORD g_adwRaceResultLocaleIds[3];

// SendRiderStatusMessage @ 0x00430cf0 -- __fastcall(ECX = racer, EDX = name); result, position and time on stack.
// The local player's announced name may differ from the roster name serialized into the 40-byte packet.
// FUNCTION: ROADRASH 0x00430cf0
void __fastcall SendRiderStatusMessage(int nRacer, const char *pszName, BYTE bResult, BYTE bPosition, DWORD dwTime)
{
    RiderStatusPacket packet;

    packet.dwTime = dwTime;
    packet.bRacer = (BYTE)nRacer;
    packet.bResult = (BYTE)bResult;
    packet.bPosition = (BYTE)bPosition;
    packet.bClient = GetNetworkClientCount() > nRacer;
    if (packet.bClient) {
        if (g_bHasJoinedNetwork) {
            strcpy(packet.szName, (char *)g_abSessionRoster + nRacer * SESSION_STRIDE + PLAYER_NAME);
        } else if (pszName) {
            AppendChatLog(g_pLocaleStrings[g_adwRaceResultLocaleIds[packet.bResult]], pszName, packet.bPosition + 1);
            strcpy(packet.szName, pszName);
        } else {
            AppendChatLog(g_pLocaleStrings[g_adwRaceResultLocaleIds[packet.bResult]], GetPlayerDisplayName(), packet.bPosition + 1);
            strcpy(packet.szName, (char *)g_abSessionRoster + PLAYER_NAME);
        }
    } else {
        AppendChatLog(g_pLocaleStrings[g_adwRaceResultLocaleIds[packet.bResult]], pszName, packet.bPosition + 1);
        strcpy(packet.szName, pszName);
    }
    RouteNetworkMessage(0, 8, &packet, sizeof(packet));
}

#include "RACERLIFE.H"

#include "TILECORE.H"
#include "INPUT.H"
void BroadcastPositionUpdates(void);
void ProcessActiveRacers(void);
void __fastcall ClearRacerRaceState(struct Racer *pBike);

enum { NETWORK_TAG_RACE_LEAVE = 10, NETWORK_SESSION_LEAVING = 3 };

// AnnounceRaceExit @ 0x00430e00 -- __cdecl; RunGameLoop's network exit notification.
// Releases the racers this client owns, then sends the tag-10 leave message.
// Capture the local client byte before processing the ownership callbacks.
// FUNCTION: ROADRASH 0x00430e00
void AnnounceRaceExit(void)
{
    BYTE bClient = g_abLocalPlayer[PLAYER_CLIENT];

    ProcessActiveRacers();
    RouteNetworkMessage(0, NETWORK_TAG_RACE_LEAVE, &bClient, 1);
    if (g_bIsNetworkHost) {
        g_nLobbyStatus = NETWORK_SESSION_LEAVING;
        AppendChatLog(g_pLocaleStrings[441]);
    }
}

// Later native code blocks live in COPSTATE.C.
// All original data definitions retain this storage owner.

#include "PHONEBOOK.H"
char IsRaceActive(void);

extern BYTE g_bRaceOver;
extern BYTE g_bNetworkRaceEntered;

// SetRaceTermination @ 0x00430e50 -- __cdecl; posts WM_QUIT(8) once a network race is entered, else closes outside a race.
// FUNCTION: ROADRASH 0x00430e50
void SetRaceTermination(void)
{
    g_bRaceOver = 1;
    if (g_bNetworkRaceEntered) {
        PostMessage(g_dwMainWindow, WM_QUIT, 8, 8);
    } else if (!IsRaceActive()) {
        CloseDialogSession(0);
    }
}

int __fastcall CheckNetworkTimeout(int nClient);
DWORD __fastcall GetNetworkPlayerData(int nClient);
int __fastcall ReceiveNetworkPacket(int nClient, DWORD dwTag, void *pDest, int nCapacity);
void __fastcall DispatchNetworkMessage(DWORD dwTag, void *pMessage);
void __fastcall SendSessionDecrement(int nClient);
void __fastcall ReleaseClientRacerAssignments(int nClient);
void __fastcall DeactivateNetworkRacer(int nClient);
void SetRaceTermination(void);

// CHATTEXT.C defines the tick word with the rest of the chat unit's data.
extern DWORD g_dwModemTickCounter;
extern BYTE g_bPeerConnected;

// ProcessNetworkPlayers @ 0x00430e90 -- __stdcall WinMM callback; all five callback arguments are unused.
// FUNCTION: ROADRASH 0x00430e90
#if defined(_WIN64)
void CALLBACK ProcessNetworkPlayers(UINT nTimerId, UINT nMessage, DWORD_PTR dwUser, DWORD_PTR dwReserved1, DWORD_PTR dwReserved2)
#else
void CALLBACK ProcessNetworkPlayers(UINT nTimerId, UINT nMessage, DWORD dwUser, DWORD dwReserved1, DWORD dwReserved2)
#endif
{
    DWORD adwMessage[32];
    DWORD dwTag;
    char *pszName;
    int nClient;
    int i;

    if (g_dwSessionCounter) {
        if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI && (++g_dwModemTickCounter & 1)) return;
        ProcessSerialNetwork();
        ProcessNetworkTransmit();
        if (g_bIsNetworkHost && g_nNetworkTransport != NETWORK_TRANSPORT_TAPI) {
            for (i = 0, nClient = 1; i < NETWORK_CLIENT_COUNT - 1; i++, nClient++) {
                pszName = (char *)g_abSessionRoster + SESSION_STRIDE + PLAYER_NAME + i * SESSION_STRIDE;
                if (pszName[SESSION_ACTIVE - PLAYER_NAME]) {
                    if (CheckNetworkTimeout(nClient)) {
                        AppendChatLog(g_pLocaleStrings[420], *pszName ? pszName : FormatNumberedPlayerName((BYTE)nClient));
                        SendSessionDecrement(nClient);
                        ReleaseClientRacerAssignments(nClient);
                        DeactivateNetworkRacer(nClient);
                        RemoveDepartedClient(nClient);
                    } else {
                        while ((dwTag = GetNetworkPlayerData(nClient)) != 0) {
                            ReceiveNetworkPacket(nClient, 0, adwMessage, sizeof(adwMessage));
                            DispatchNetworkMessage(dwTag, adwMessage);
                        }
                    }
                }
            }
        } else if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
            if (CheckNetworkTimeout(g_bIsNetworkHost)) {
                if (g_bPeerConnected) {
                    AppendChatLog(g_pLocaleStrings[418]);
                    g_bPeerConnected = 0;
                }
                SetRaceTermination();
            } else {
                while ((dwTag = GetNetworkPlayerData(g_bIsNetworkHost)) != 0) {
                    ReceiveNetworkPacket(g_bIsNetworkHost, 0, adwMessage, sizeof(adwMessage));
                    DispatchNetworkMessage(dwTag, adwMessage);
                }
            }
        }
    }
}

// NETLEAVE.C's original header/declaration order is retained for byte-exact code.

int __fastcall ProcessNetworkMessage(int, const void *, DWORD, DWORD, DWORD);
void __fastcall DecrementSessionCounter(int, const void *);
void ShutdownNetworkSockets(void);
void ResetGlobalNetworkState(void);

void __fastcall BroadcastNetworkMessage(int nExcluded, DWORD dwTag, const void *pData, DWORD dwSize);

// SendSessionDecrement @ 0x00431020 -- __fastcall(ECX = departing client).
// The pending-ack dword at 0x00497400 overlaps the tail of g_abSessionRoster's existing storage.
// FUNCTION: ROADRASH 0x00431020
void __fastcall SendSessionDecrement(int nClient)
{
    BYTE bClient = (BYTE)nClient;
    BYTE *pActive;

    g_abSessionRoster[nClient * SESSION_STRIDE + SESSION_ACTIVE] = 0;
    memset(g_abSessionRoster + nClient * SESSION_STRIDE, 0, SESSION_STRIDE);
    if (g_bIsNetworkHost) {
        if (nClient) {
            BroadcastNetworkMessage(0, NETWORK_LEAVE, &bClient, 1);
            return;
        }
        nClient = 1;
        pActive = g_abSessionRoster + SESSION_STRIDE + SESSION_ACTIVE;
        g_nSessionPendingAcks = 0;
        do {
            if (*pActive) {
                ++g_nSessionPendingAcks;
                SendNetworkMessage(nClient, &bClient, NETWORK_LEAVE, 1, NETWORK_COPY, DecrementSessionCounter);
            }
            pActive += SESSION_STRIDE;
            ++nClient;
        } while (pActive < g_abSessionRoster + NETWORK_CLIENT_COUNT * SESSION_STRIDE + SESSION_ACTIVE);
        return;
    }
    SendNetworkMessage(0, &bClient, NETWORK_LEAVE, 1, NETWORK_COPY, DecrementSessionCounter);
}

// SESSION.C's original header/declaration order is retained for byte-exact code.

extern int g_nLobbyStatus;
extern int g_nNetworkState;
// The complete lobby control image and callbacks live in LOBBYTAB.C.
extern MenuControl g_manoControls[6];
extern BYTE g_bDialogTimerActive;
extern WORD g_awClientAddressPorts[NETWORK_CLIENT_COUNT];
extern int g_nNetworkBikerMode;
// InitializeNetworkLayer @ 0x004426c0 passes this buffer and 0x50 to gethostname.
extern char g_szLocalHostName[80];

void __fastcall InitializeRiderDataSlot(int nClient);

int __fastcall InitializeDialogState(MenuControl *pControl);

#if defined(_WIN64)
void CALLBACK RefreshRosterDialog(HWND hWnd, UINT nMessage, UINT_PTR nTimer, DWORD dwTime);
#else
void CALLBACK RefreshRosterDialog(HWND hWnd, UINT nMessage, UINT nTimer, DWORD dwTime);
#endif


void __fastcall BuildRosterStatus(int nFree, int nStatus);

void __fastcall CreateRiderDataPacket(int nRecipient, DWORD dwClient);

void ProcessRosterEvent(void);

void __fastcall HandleJoinPacket(struct JoinPacket *pPacket);

// RemoveDepartedClient @ 0x004310e0 -- __fastcall(ECX = departed client).
// FUNCTION: ROADRASH 0x004310e0
void __fastcall RemoveDepartedClient(int nClient)
{
    switch (g_nPendingRosterCheck) {
    case 1: ProcessRosterEvent(); break;
    case 2: SendRosterUpdateMessage(); break;
    }
    InitializeDialogState(0);
    ScheduleClientClose(nClient);
    g_awClientAddressPorts[nClient] = 0;
}

extern char **g_pLocaleStrings;
extern HWND g_dwMainWindow;
extern BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
extern BYTE g_bRaceOver, g_bNetworkRaceEntered;
extern BYTE g_abLocalPlayer[32];
#include "RIDERSTATUS.H"
struct MenuControl;
struct JoinPacket;
struct RaceStatePacket;
struct RaceSyncPacket;
extern BYTE g_abSessionRoster[SESSION_ROSTER_SIZE], g_abClientRaceFinished[NETWORK_CLIENT_COUNT];

void __cdecl AppendChatLog(const char *, ...);
void __cdecl UpdateDialogText(const char *, ...);
void __fastcall BroadcastNetworkMessage(int, DWORD, const void *, DWORD);
char *__fastcall GetBikerName(BYTE);
char *__fastcall FormatNumberedPlayerName(BYTE);
char *GetPlayerDisplayName(void);
void ProcessRosterEvent(void);
int __fastcall InitializeDialogState(struct MenuControl *);
void __fastcall SelectPlayerLevel(int);
void __fastcall RefreshDialogFocus(HWND);
void __fastcall SetRandomSeed(unsigned int nSeed);
void __fastcall BeginRaceLoading(int nRacer);
void SendRosterUpdateMessage(void);
void __fastcall AddRaceResult(int nRacer, const char *pszName, int nResult, int nPlace, DWORD dwTime, char bLocal);
void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal);
void __fastcall DeactivateNetworkRacer(int nClient);
void __fastcall ReleaseClientRacerAssignments(int nClient);
void __fastcall RemoveDepartedClient(int nClient);
void __fastcall CloseDialogSession(struct MenuControl *pControl);
void __fastcall HandleJoinPacket(struct JoinPacket *pPacket);
void __fastcall HandleRaceCommands(const struct RaceStatePacket *pMessage);
void __fastcall ProcessRaceSyncPacket(struct RaceSyncPacket *pMessage);

void __fastcall HandleChatMessage(struct ChatMessage *pMessage);
void __fastcall HandleRiderInfo(struct RiderInfoMessage *pMessage);
void __fastcall HandleRandomSeedSync(const struct TrackVotePacket *pMessage);
void __fastcall HandleRiderUnready(BYTE *pClient);
void __fastcall HandleTextMessage(struct ChatMessage *pMessage);
void __fastcall HandleRaceResults(struct RiderStatusPacket *pMessage);
void __fastcall HandleRaceFinish(BYTE *pClient);
void __fastcall HandleRiderLeave(BYTE *pMessage);

extern DWORD g_adwRaceResultLocaleIds[3];
extern BYTE g_bDialogTimerActive;

// Values from RECORDS.H; including that header moves DispatchNetworkMessage.
#define PLAYER_CLIENT 0
#define PLAYER_FINISH_PLACE 6

// DispatchNetworkMessage @ 0x00431120 -- __fastcall(ECX = tag, EDX = message); tags 1..12, tag 6 ignored.
// FUNCTION: ROADRASH 0x00431120
void __fastcall DispatchNetworkMessage(DWORD dwTag, void *pMessage)
{
    switch (dwTag) {
    case MESSAGE_CHAT: HandleChatMessage(pMessage); return;
    case MESSAGE_TEXT: HandleTextMessage(pMessage); return;
    case MESSAGE_RIDER_INFO: HandleRiderInfo(pMessage); return;
    case MESSAGE_TRACK_VOTE: HandleRandomSeedSync(pMessage); return;
    case MESSAGE_RIDER_UNREADY: HandleRiderUnready(pMessage); return;
    case MESSAGE_JOIN: HandleJoinPacket(pMessage); return;
    case MESSAGE_RACE_RESULT: HandleRaceResults(pMessage); return;
    case MESSAGE_RIDER_LEAVE: HandleRiderLeave(pMessage); return;
    case MESSAGE_RACE_FINISH: HandleRaceFinish(pMessage); return;
    case MESSAGE_RACE_COMMAND: HandleRaceCommands(pMessage); return;
    case MESSAGE_RACE_SYNC: ProcessRaceSyncPacket(pMessage); return;
    }
}

// HandleChatMessage @ 0x004311b0 -- __fastcall(ECX = client byte + text); host relays to the others.
// FUNCTION: ROADRASH 0x004311b0
void __fastcall HandleChatMessage(struct ChatMessage *pMessage)
{
    char *pszText = pMessage->szText;

    AppendChatLog("%s%s %s\n", SESSION_SLOTS[pMessage->bClient].szName, g_pLocaleStrings[504], pszText);
    if (g_bIsNetworkHost) BroadcastNetworkMessage(pMessage->bClient, MESSAGE_CHAT, pMessage, strlen(pszText) + 2);
}

// HandleRiderInfo @ 0x00431210 -- __fastcall(ECX = 0x18-byte rider record); announces name, rider and course changes.
// FUNCTION: ROADRASH 0x00431210
void __fastcall HandleRiderInfo(struct RiderInfoMessage *pMessage)
{
    struct SessionSlot *pClient = SESSION_SLOTS + pMessage->bClient;
    char *pszName = pMessage->szName;

    pClient->bActive = 1;
    if (strcmp(pClient->szName, pszName)) {
        if (pClient->szName[0]) {
            AppendChatLog(g_pLocaleStrings[403], pClient->szName, pszName);
        } else {
            if (!*pszName) strcpy(pszName, "?");
            AppendChatLog(g_pLocaleStrings[404], pszName);
        }
        strcpy(pClient->szName, pszName);
    }
    if (pClient->bCharacter != pMessage->bCharacter) {
        AppendChatLog(g_pLocaleStrings[pClient->bCharacter ? 405 : 406], pClient->szName, GetBikerName(pMessage->bCharacter));
        pClient->bCharacter = pMessage->bCharacter;
    }
    if (pClient->bCourse != pMessage->bCourse) {
        AppendChatLog(g_pLocaleStrings[pClient->bCourse ? 407 : 408], pClient->szName, g_pLocaleStrings[pMessage->bCourse + 15]);
        pClient->bCourse = pMessage->bCourse;
    }
    if (g_bIsNetworkHost) {
        BroadcastNetworkMessage(pMessage->bClient, MESSAGE_RIDER_INFO, pMessage, sizeof(*pMessage));
        ProcessRosterEvent();
        InitializeDialogState(0);
    } else if (!pMessage->bClient) {
        SelectPlayerLevel(pMessage->bLevel + 1);
        RefreshDialogFocus(0);
    }
}

// HandleRandomSeedSync @ 0x00431380 -- __fastcall(ECX = seed dword, track byte, level byte).
// FUNCTION: ROADRASH 0x00431380
void __fastcall HandleRandomSeedSync(const struct TrackVotePacket *pMessage)
{
    SetRandomSeed(pMessage->nSeed);
    UpdateDialogText(g_pLocaleStrings[402], pMessage->bLevel + 1, g_pLocaleStrings[pMessage->bCourse + 15]);
    BeginRaceLoading(pMessage->bCourse);
}

// HandleRiderUnready @ 0x004313d0 -- __fastcall(ECX = client byte); a joined client quits the race, the host resends the roster.
// FUNCTION: ROADRASH 0x004313d0
void __fastcall HandleRiderUnready(BYTE *pClient)
{
    SESSION_SLOTS[*pClient].bCourse = 0;
    if (g_bHasJoinedNetwork) {
        g_bNetworkRaceEntered = 0;
        PostMessage(g_dwMainWindow, WM_QUIT, 8, 8);
        return;
    }
    SendRosterUpdateMessage();
}

// HandleTextMessage @ 0x00431410 -- __fastcall(ECX = message); text starts at byte 1.
// FUNCTION: ROADRASH 0x00431410
void __fastcall HandleTextMessage(struct ChatMessage *pMessage)
{
    UpdateDialogText(pMessage->szText);
}

// HandleRaceResults @ 0x00431420 -- __fastcall(ECX = time, racer, result, place, finished, name).
// FUNCTION: ROADRASH 0x00431420
void __fastcall HandleRaceResults(struct RiderStatusPacket *pMessage)
{
    char *pszName;

    if (pMessage->bClient) g_abClientRaceFinished[pMessage->bRacer] = 1;
    if (g_bHasJoinedNetwork) {
        if (pMessage->bRacer == g_abLocalPlayer[PLAYER_CLIENT]) {
            g_abLocalPlayer[PLAYER_FINISH_PLACE] = pMessage->bPosition;
            pszName = 0;
        } else {
            pszName = pMessage->szName;
        }
        AppendChatLog(g_pLocaleStrings[g_adwRaceResultLocaleIds[pMessage->bResult]], pszName ? pszName : GetPlayerDisplayName(), pMessage->bPosition + 1);
        AddRaceResult(pMessage->bRacer, pszName, pMessage->bResult, pMessage->bPosition, pMessage->dwTime, pMessage->bClient);
        return;
    }
    RecordRaceResult(pMessage->bRacer, pMessage->szName, pMessage->bResult, pMessage->dwTime, 1);
}

// HandleRaceFinish @ 0x004314d0 -- __fastcall(ECX = client byte); host relays, client 0 posts the finish text.
// FUNCTION: ROADRASH 0x004314d0
void __fastcall HandleRaceFinish(BYTE *pClient)
{
    DeactivateNetworkRacer(*pClient);
    if (g_bIsNetworkHost) {
        SESSION_SLOTS[*pClient].bFinished = 1;
        BroadcastNetworkMessage(*pClient, MESSAGE_RACE_FINISH, pClient, 1);
        ReleaseClientRacerAssignments(*pClient);
        return;
    }
    if (!*pClient) {
        if (!g_bRaceOver) {
            AppendChatLog(g_pLocaleStrings[442], SESSION_SLOTS->szName);
            g_bRaceOver = 1;
        }
        AppendChatLog(g_pLocaleStrings[441]);
    }
}

// HandleRiderLeave @ 0x00431560 -- __fastcall(ECX = client byte); clears the slot and relays or closes.
// FUNCTION: ROADRASH 0x00431560
void __fastcall HandleRiderLeave(BYTE *pMessage)
{
    struct SessionSlot *pClient = SESSION_SLOTS + *pMessage;

    pClient->bActive = 0;
    AppendChatLog(g_pLocaleStrings[420], pClient->szName[0] ? pClient->szName : FormatNumberedPlayerName(*pMessage));
    memset(pClient, 0, sizeof(*pClient));
    DeactivateNetworkRacer(*pMessage);
    if (g_bIsNetworkHost) {
        RemoveDepartedClient(*pMessage);
        if (!g_bDialogTimerActive) ProcessRosterEvent();
        BroadcastNetworkMessage(0, MESSAGE_RIDER_LEAVE, pMessage, 1);
        return;
    }
    if (!*pMessage) CloseDialogSession(0);
}

#include "TAPICALL.H"
void __fastcall SendSessionDecrement(int);
int __fastcall CheckNetworkTimeout(int);
char IsRaceActive(void);
char CloseReceiveSocket(void);

// CHATCONTROLS.C owns SESSION.C's lobby status and network state; NETSESSION.H declares both.

// CloseDialogSession @ 0x00431600 -- __fastcall(ECX = optional control, also a nonzero chat-reset flag).
// The control passes through to InitializeDialogState; zero is used for non-menu teardown.
// FUNCTION: ROADRASH 0x00431600
void __fastcall CloseDialogSession(MenuControl *pControl)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
            SetCursor(LoadCursor(0, IDC_WAIT));
            TeardownTelephonyLine();
        } else {
            SendSessionDecrement(g_abLocalPlayer[PLAYER_CLIENT]);
            *(BYTE *)&g_nNetworkState = 0;
            KillTimer(g_dwMainWindow, SESSION_TIMER);
            g_bDialogTimerActive = 0;
            if (g_bIsNetworkHost) {
                BuildRosterStatus(0, 3);
                CloseReceiveSocket();
                CloseBroadcastSocket();
            } else {
                CloseReceiveSocket();
                CloseBroadcastSocket();
                if (g_abSessionRoster[SESSION_ACTIVE] && !CheckNetworkTimeout(0)) g_nSessionPendingAcks = 1;
                else g_nSessionPendingAcks = 0;
            }
            if (g_nSessionPendingAcks) ShowMessageDialog(0, g_pLocaleStrings[419]);
            else DecrementSessionCounter(0, 0);
        }
        SetCursor(LoadCursor(0, IDC_ARROW));
        g_bIsNetworkHost = 0;
        g_bHasJoinedNetwork = 0;
        if (pControl) {
            g_szChatLog[0] = 0;
            g_nChatLogLines = 0;
        }
        g_szDlgMessage[0] = 0;
        if (!IsRaceActive()) SwitchScreen(SESSION_SCREEN_LOBBY);
    }
    InitializeDialogState(pControl);
}

// NETLEAVE.C's original header/declaration order is retained for byte-exact code.

int __fastcall ProcessNetworkMessage(int, const void *, DWORD, DWORD, DWORD);
void __fastcall DecrementSessionCounter(int, const void *);
void ShutdownNetworkSockets(void);
void ResetGlobalNetworkState(void);

void __fastcall BroadcastNetworkMessage(int nExcluded, DWORD dwTag, const void *pData, DWORD dwSize);

void __fastcall SendSessionDecrement(int nClient);

// DecrementSessionCounter @ 0x00431740 -- __fastcall(ECX = completing client, zero forces shutdown; EDX = packet, unused).
// FUNCTION: ROADRASH 0x00431740
void __fastcall DecrementSessionCounter(int nClient, const void *pPacket)
{
    (void)pPacket;
    if (g_dwSessionCounter && (!nClient || --g_nSessionPendingAcks <= 0)) {
        g_dwSessionCounter = 0;
        ShutdownNetworkSockets();
        ResetGlobalNetworkState();
        EndMessageDialog(2);
    }
}

// SESSION.C's original header/declaration order is retained for byte-exact code.

extern int g_nLobbyStatus;
extern int g_nNetworkState;
// The complete lobby control image and callbacks live in LOBBYTAB.C.
extern MenuControl g_manoControls[6];
extern BYTE g_bDialogTimerActive;
extern WORD g_awClientAddressPorts[NETWORK_CLIENT_COUNT];
extern int g_nNetworkBikerMode;
// InitializeNetworkLayer @ 0x004426c0 passes this buffer and 0x50 to gethostname.
extern char g_szLocalHostName[80];

void __fastcall InitializeRiderDataSlot(int nClient);

int __fastcall InitializeDialogState(MenuControl *pControl);

#if defined(_WIN64)
void CALLBACK RefreshRosterDialog(HWND hWnd, UINT nMessage, UINT_PTR nTimer, DWORD dwTime);
#else
void CALLBACK RefreshRosterDialog(HWND hWnd, UINT nMessage, UINT nTimer, DWORD dwTime);
#endif


void __fastcall BuildRosterStatus(int nFree, int nStatus);

void __fastcall CreateRiderDataPacket(int nRecipient, DWORD dwClient);

void ProcessRosterEvent(void);

void __fastcall HandleJoinPacket(struct JoinPacket *pPacket);

void __fastcall RemoveDepartedClient(int nClient);

// ScheduleClientCloseAfterAcks @ 0x00431780 -- __fastcall(ECX = completing client); shared pending-ack counter.
// FUNCTION: ROADRASH 0x00431780
void __fastcall ScheduleClientCloseAfterAcks(int nClient, const void *pPacket)
{
    (void)pPacket;
    if (--g_nSessionPendingAcks <= 0) ScheduleClientClose(nClient);
}

#include "RACEINIT.H"

char __fastcall CharacterToRacerIndex(char nCharacter); // 0x00415fc0

// BuildRosterTable @ 0x004317a0 -- __fastcall(ECX = roster); remote players first, computer riders after.
// FUNCTION: ROADRASH 0x004317a0
void __fastcall BuildRosterTable(RosterEntry *pRoster)
{
    int nClient;
    int i;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        i = 1;
        for (nClient = 0; nClient < GetNetworkClientCount(); nClient++) {
            if (g_abLocalPlayer[PLAYER_CLIENT] == nClient) continue;
            pRoster[i].bClient = (char)nClient;
            pRoster[i].nKind = -1;
            if (g_abSessionRoster[nClient * SESSION_STRIDE + SESSION_ACTIVE]) pRoster[i].bRacer = CharacterToRacerIndex(g_abSessionRoster[nClient * SESSION_STRIDE + PLAYER_CHARACTER]);
            else pRoster[i].bRacer = 1;
            i++;
        }
    }
    for (i = GetNetworkClientCount(); i < RACERS_BELOW_COP; i++) {
        pRoster[i].bClient = (char)i;
        pRoster[i].nKind = 1;
    }
}

// Later native code blocks live in NETROSTER.C.
// All original data definitions retain this storage owner.

// RACEWIRE.C's original header/declaration order is retained for byte-exact code.

extern struct Racer *g_pPlayerRacer;
extern struct Racer *g_pCopRacer;
extern BYTE g_bCopReleasePending;
extern BYTE g_bCopAnnouncementPending;
extern BYTE g_abClientRaceFinished[NETWORK_CLIENT_COUNT];
extern DWORD g_dwFrameCounter;

char __fastcall IsNetworkClientRacing(int nClient);

// GetNetworkClientCount @ 0x00431840 -- __cdecl; highest occupied client slot plus one, at least one.
// FUNCTION: ROADRASH 0x00431840
int GetNetworkClientCount(void)
{
    int nClient;
    int nLast;
    BYTE *pActive;

    nLast = 0;
    nClient = 0;
    pActive = g_abSessionRoster + SESSION_ACTIVE;
    do {
        if (*pActive && nClient > nLast) nLast = nClient;
        pActive += SESSION_STRIDE;
        ++nClient;
    } while (pActive < g_abSessionRoster + NETWORK_CLIENT_COUNT * SESSION_STRIDE + SESSION_ACTIVE);
    return nLast + 1;
}


// GAMEGATES.C's original header/declaration order is retained for byte-exact code.

char HaveAllClientsFinished(void);

// CountActiveRacers @ 0x00431870 -- __cdecl, count in EAX.
// Count all eight client slots through IsNetworkClientRacing, including slot zero.
// VC4 needs client-before-count declarations but count-before-client initialization.
// FUNCTION: ROADRASH 0x00431870
int CountActiveRacers(void)
{
    unsigned int nClient;
    int nCount;

    nCount = 0;
    nClient = 0;
    do {
        if (IsNetworkClientRacing(nClient)) ++nCount;
        ++nClient;
    } while (nClient < NETWORK_CLIENT_COUNT);
    return nCount;
}
