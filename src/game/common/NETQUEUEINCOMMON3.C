// Uninitialized globals, in retail's order.
#include <windows.h>
#include "../RACESYNC.H"
#include "../ROSTERUI.H"
#include "../TEXTURE.H"

// The network tables and front-end state that open the run of globals SetupOpponentAI @ 0x00407990
// reaches through its biased spec-table address.
// GLOBAL: ROADRASH 0x004c4bc0
RaceStatePacket g_aNetworkReceivedRacerStatus[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c4d40
RaceStatePacket g_abChallengeRecord;
// GLOBAL: ROADRASH 0x004c4d60
RaceSyncPacket g_aRaceSyncOutList[NETWORK_CLIENT_COUNT];
// ApplyInWorldMaskSnapshot's loop over the in-world masks ends at the owner-request table.
// GLOBAL: ROADRASH 0x004c4e20
WORD g_awClientInWorldMasks[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004c4e30
RaceStatePacket g_aSendOwnerRequest[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c4fb0
signed char g_abNetworkRacerOwner[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c4fc0
RaceStatePacket g_aNetIncomingOwnerAssign[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c5140
RaceStatePacket g_abNetSessionOwnerBuffer;
// GLOBAL: ROADRASH 0x004c5160
RaceSyncPacket g_aRaceSyncStateInBuffer[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004c5220
RaceStatePacket g_aNetRacerStateOut[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c53a0
RaceStatePacket g_abNetSessionInWorldBuf;
// GLOBAL: ROADRASH 0x004c53c0
RaceSyncPacket g_aRaceSyncTransitionsInPerClient[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004c5480
RaceStatePacket g_aNetSentOwnerAssign[RACER_SLOT_COUNT];
// GLOBAL: ROADRASH 0x004c5600
RaceStatePacket g_abNetRecvCopStatePackets[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004c56c0
RaceSyncPacket g_aRaceSyncStateOutBuf[NETWORK_CLIENT_COUNT];
// One tag-13 record per network racer; its staging flags have a stride of eight.
// GLOBAL: ROADRASH 0x004c5780
RaceStatePacket g_abNetSendCopStateBuf[NETWORK_CLIENT_COUNT];
// GLOBAL: ROADRASH 0x004c5840
char g_szDlgMessage[128];
// GLOBAL: ROADRASH 0x004c58c0
char g_szChatLog[512];
// GLOBAL: ROADRASH 0x004c5ac0
RosterPacket g_SelectedHostEntry;
// GLOBAL: ROADRASH 0x004c5af9
BYTE g_bIsNetworkHost;
// A separate dword between g_bIsNetworkHost and g_bHasJoinedNetwork; the image starts at zero.
// GLOBAL: ROADRASH 0x004c5afc
DWORD g_dwNetPublishBits;
// GLOBAL: ROADRASH 0x004c5b00
BYTE g_bHasJoinedNetwork;
// GLOBAL: ROADRASH 0x004c5b04
int g_nDialogExtent;
// GLOBAL: ROADRASH 0x004c5b10
char g_szChatDraftText[60];
// GLOBAL: ROADRASH 0x004c5b50
char g_szDebugMsgBuffer[80];
// GLOBAL: ROADRASH 0x004c5ba0
BYTE g_bSnapshotRequest;
// GLOBAL: ROADRASH 0x004c5ba1
BYTE g_bRaceMessageIsPinned;
// GLOBAL: ROADRASH 0x004c5ba2
BYTE g_bBindingAnyButtonPressed;
// GLOBAL: ROADRASH 0x004c5ba3
BYTE g_bSkipJoystickButtonsUp;
// Unused on purpose: no instruction touches the 12 bytes from 0x004c5ba4, and this filler, aligned to
// 0x004c5ba8, keeps the splash globals at retail's offsets.
// GLOBAL: ROADRASH 0x004c5ba8
DWORD g_adwJoyUnused[2];
// GLOBAL: ROADRASH 0x004c5bb0
BYTE g_bSplashScrollingInProgress;
// GLOBAL: ROADRASH 0x004c5bb4
int g_nSplashScrollY;
// GLOBAL: ROADRASH 0x004c5bb8
int g_nSplashLineFirst;
// GLOBAL: ROADRASH 0x004c5bbc
int g_nSplashTextTickCount;
// GLOBAL: ROADRASH 0x004c5bc0
DWORD g_dwSplashLineFormat;
// Message storage ends before g_bPopupBoxVisible at 0x004c5cd0.
// GLOBAL: ROADRASH 0x004c5bd0
char g_szHudRaceMessage[256];
// GLOBAL: ROADRASH 0x004c5cd0
BYTE g_bPopupBoxVisible;
// GLOBAL: ROADRASH 0x004c5cd1
BYTE g_bSuppressFramesCatchUp;
// GLOBAL: ROADRASH 0x004c5cd2
WORD g_wNextTrafficLightNumber;
// GLOBAL: ROADRASH 0x004c5ce0
POINT g_aHillBandsCorners[8];
// GLOBAL: ROADRASH 0x004c5d20
BYTE *g_pTextureLineSource;
// GLOBAL: ROADRASH 0x004c5d30
TextureVertex g_aTextureQuadVertices[4];
