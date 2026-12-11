#if defined(_WIN64)
#include "../compat/xmit_queue_native.h"
#endif
#ifndef RR_NETXMIT_H
#define RR_NETXMIT_H

#include <windows.h>
#include "SESSIONROSTER.H"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    XMIT_RING_SIZE = 16, XMIT_WINDOW_SIZE = 32,
    XMIT_PRIORITY_COUNT = 15, XMIT_FRAME_SIZE = 0x4c,
#ifndef RR_NETWORK_TRANSPORT_TAPI_DEFINED
    NETWORK_TRANSPORT_TAPI = 388,
#define RR_NETWORK_TRANSPORT_TAPI_DEFINED
#endif
    XMIT_FIRST = 4, XMIT_CONTINUATION = 5, XMIT_PRIORITY = 6,
    XMIT_STATUS_NEW = 0x20
#ifdef __cplusplus
    , XMIT_STATUS_READY = 0x2b, XMIT_STATUS_OTHER = 0x58
#endif
};

#ifndef __cplusplus
#define XMIT_STATUS_READY 0x2b
#define XMIT_STATUS_OTHER 0x58
// A g_adwSendQueueRings entry. Each client has a ring of XMIT_RING_SIZE of them. The C++ units never read one,
// and the record's members would renumber their declarations, so they see the table as an opaque extern.
struct XmitQueueEntry {
    void *pPacket;                                     // 0x00
    void (__fastcall *pfnComplete)(int, const void *); // 0x04
    DWORD dwTag;                                       // 0x08
    DWORD dwSize;                                      // 0x0c
    DWORD dwFlags;                                     // 0x10
};

// The first fragment of a message, a NetworkTransmitFrame that spends the start of its payload on the
// message's size and tag.
#pragma pack(push, 1)
struct FirstFragment {
    BYTE bType;       // 0x00, XMIT_FIRST
    BYTE bTick;       // 0x01
    BYTE bSequence;   // 0x02
    int nSize;        // 0x03
    DWORD dwTag;      // 0x07
    BYTE abData[63];  // 0x0b
};
#pragma pack(pop)
#endif

#pragma pack(push, 1)
typedef struct NetworkTransmitFrame {
    BYTE bType;                   // 0x00
    BYTE bTick;                   // 0x01
    BYTE bSequence;               // 0x02
    BYTE abPayload[71];           // 0x03..0x49
    WORD wChecksum;               // 0x4a
} NetworkTransmitFrame;
#pragma pack(pop)
STATIC_ASSERT(sizeof(NetworkTransmitFrame) == XMIT_FRAME_SIZE, NetworkTransmitFrameSize);

extern int g_nNetworkTransport;
extern BYTE g_bIsNetworkHost;
extern DWORD g_adwSendWindowBase[NETWORK_CLIENT_COUNT], g_adwSendLastFragmentOrdinal[NETWORK_CLIENT_COUNT];
extern DWORD g_adwSendSeqNumBase[NETWORK_CLIENT_COUNT], g_adwSendNextFragment[NETWORK_CLIENT_COUNT];
extern DWORD g_adwRecvSeqNumBase[NETWORK_CLIENT_COUNT], g_adwRecvWindowBase[NETWORK_CLIENT_COUNT];
extern DWORD g_adwSendMsgActive[NETWORK_CLIENT_COUNT], g_adwSendQueueTail[NETWORK_CLIENT_COUNT];
#ifdef __cplusplus
#if defined(_WIN64)
extern DWORD g_adwSendQueueRings[RR95_XMIT_QUEUE_DWORDS(NETWORK_CLIENT_COUNT * XMIT_RING_SIZE)];
#else
extern DWORD g_adwSendQueueRings[];
#endif
#else
extern struct XmitQueueEntry g_adwSendQueueRings[NETWORK_CLIENT_COUNT * XMIT_RING_SIZE];
#if defined(_WIN64)
STATIC_ASSERT(sizeof(struct XmitQueueEntry) * NETWORK_CLIENT_COUNT * XMIT_RING_SIZE == sizeof(DWORD) * RR95_XMIT_QUEUE_DWORDS(NETWORK_CLIENT_COUNT * XMIT_RING_SIZE), XmitQueueRingStorage);
#endif
#endif
extern BYTE g_abAckQueueTick[NETWORK_CLIENT_COUNT * XMIT_PRIORITY_COUNT];
extern WORD g_abAckQueueSeq[NETWORK_CLIENT_COUNT * XMIT_PRIORITY_COUNT];
extern DWORD g_abSendFragmentAcked[NETWORK_CLIENT_COUNT * XMIT_WINDOW_SIZE];
extern BYTE g_abSendFragmentTries[NETWORK_CLIENT_COUNT * XMIT_WINDOW_SIZE];
extern BYTE g_abSendFragmentTick[NETWORK_CLIENT_COUNT * XMIT_WINDOW_SIZE];
extern DWORD DAT_004977cc, g_adwSerialReceiveStage[NETWORK_CLIENT_COUNT], g_adwTxIdleTicks[NETWORK_CLIENT_COUNT];
extern DWORD g_adwRxIdleTicks[NETWORK_CLIENT_COUNT], g_adwLinkState[NETWORK_CLIENT_COUNT];
extern BYTE g_bNetTick, g_abClientCloseScheduled[NETWORK_CLIENT_COUNT], g_abResendTicks[NETWORK_CLIENT_COUNT];
extern BYTE g_abHelloFrame[XMIT_FRAME_SIZE];
extern DWORD *g_pSerialPort;
extern WORD g_awCrc16Table[256];

BYTE __fastcall GetReceiveFrameCounter(int nClient, BYTE bOffset);
BYTE __fastcall GetNetworkFrameCounter(int nClient, BYTE bOffset);
int __fastcall GetPacketDataOffset(int nFragment);
int __fastcall SendPriorityPacket(int nClient);
void __fastcall BuildNetworkPacket(int nClient);
void __fastcall AppendChecksum(BYTE *pPacket, int nSize);
WORD __fastcall ComputeChecksum(const BYTE *pData, int nSize);
void ProcessNetworkTransmit(void);
DWORD __fastcall SendNetworkPacket(int nClient, BYTE *pPacket, DWORD dwSize);
void __fastcall SendNetworkStatus(int nClient);
void __fastcall CloseNetworkSocket(int nClient);
void __fastcall SendNetworkData(int nClient, const char *pData, int nSize);
void __fastcall ResetNetworkClient(int nClient);

#ifdef __cplusplus
}
#endif
#endif
