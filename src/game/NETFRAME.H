#ifndef RR_NETFRAME_H
#define RR_NETFRAME_H

#include "NETXMIT.H"
#include "SERIAL.H"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    RX_HANDSHAKE = 1, RX_AGGREGATE = 9, RX_GAMEPLAY = 10,
    RX_PACKET_IDLE = 0, RX_PACKET_ASSEMBLING = 1, RX_PACKET_READY = 2,
    SERIAL_RX_INITIAL = 1, SERIAL_RX_RESET = 2, SERIAL_RX_SYNC = 3,
    SERIAL_RX_TYPE = 4, SERIAL_RX_BODY = 5, SERIAL_RX_MARKER = 0x10,
    SERIAL_READ_CAPACITY = 16000, SERIAL_QUEUE_LIMIT = 200
};

extern DWORD g_adwSendQueueHead[NETWORK_CLIENT_COUNT], g_adwSendMsgDoneCount[NETWORK_CLIENT_COUNT];
extern DWORD g_adwClientXmitSeqEpoch[NETWORK_CLIENT_COUNT], g_adwSendEpochPending[NETWORK_CLIENT_COUNT];
extern DWORD g_adwRecvLastFragment[NETWORK_CLIENT_COUNT], g_adwRecvSeqEpoch[NETWORK_CLIENT_COUNT];
extern DWORD g_adwRecvMsgTags[NETWORK_CLIENT_COUNT], g_adwRecvEpochPending[NETWORK_CLIENT_COUNT];
extern DWORD g_adwRecvAssemblyPhase[NETWORK_CLIENT_COUNT];
extern DWORD g_abRecvFragmentDone[NETWORK_CLIENT_COUNT][XMIT_WINDOW_SIZE];
extern char g_bTapiRxPacketType;
extern int g_anRecvMsgSize[NETWORK_CLIENT_COUNT], g_nActiveSerialRxFrameBytes, g_nSerialRxMarkerCount;
extern void *g_apRecvBuffer[NETWORK_CLIENT_COUNT];
extern DWORD g_adwRxFrameCounts[NETWORK_CLIENT_COUNT], g_dwLastPeerHelloId;

void __fastcall ReturnNetworkPacketToPool(DWORD *pPacket);
void __fastcall ResetPlayerNetworkState(int nClient);
void __fastcall ClearNetworkReceiveState(int nClient);
void __fastcall StartQueuedTransmit(int nClient);
int __fastcall CalculatePacketIndex(int nSize);
void __fastcall ProcessNetworkEventQueue(int nClient);
void __fastcall ExecuteNetworkCallback(int nClient, DWORD *pPacket, BYTE bFlags, DWORD dwUnused);
int __fastcall ExpandAckSequence(int nClient, BYTE bSequence);
int __fastcall ExpandReceiveSequence(int nClient, BYTE bSequence);
void __fastcall UpdateNetworkPriority(int nClient, BYTE bSequence, BYTE bTick);
void __fastcall ConfirmPacketReceive(int nClient, const NetworkTransmitFrame *pFrame);
void __fastcall UpdateNetworkState(int nClient);
void __fastcall ProcessNetworkPacket(int nClient, const NetworkTransmitFrame *pFrame);
void __fastcall AdvanceNetworkState(int nClient);
void __fastcall ProcessSerialBuffer(SerialPort *pPort);
int __fastcall StartSerialRead(SerialPort *pPort);
int __fastcall CheckSerialData(SerialPort *pPort);
int __fastcall VerifyChecksum(const BYTE *pFrame, int nSize);
void ProcessSerialNetwork(void);
void __fastcall DispatchNetworkPacket(int nClient, const BYTE *pFrame);
DWORD __fastcall HandlePacketHandshake(int nClient, const BYTE *pFrame);
void __fastcall HandleGameplayFrame(int nClient, const BYTE *pFrame);
int __fastcall ReadNetworkSocket(char *pDest, DWORD dwCapacity, DWORD *pClient);

#ifdef __cplusplus
}
#endif

#endif
