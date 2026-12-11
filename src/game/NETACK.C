#include "NETFRAME.H"

// The event and sequence prefix runs to ExpandReceiveSequence @ 0x00401120 and
// the packet functions follow it; the whole file compiles under its -Zd rule.
// It defines no data: the network storage is in the NETLAYERBSS objects.

// ProcessNetworkEventQueue @ 0x00401010 -- __fastcall(ECX = client); callback/free precede advancing the ring.
// FUNCTION: ROADRASH 0x00401010
void __fastcall ProcessNetworkEventQueue(int nClient)
{
    int nIndex = nClient * XMIT_RING_SIZE + g_adwSendQueueTail[nClient];
    if (g_adwSendQueueRings[nIndex].dwFlags) ExecuteNetworkCallback(nClient, g_adwSendQueueRings[nIndex].pPacket, (BYTE)g_adwSendQueueRings[nIndex].dwFlags, 0);
    ++g_adwSendMsgDoneCount[nClient];
    g_adwSendQueueTail[nClient] = (g_adwSendQueueTail[nClient] + 1) & (XMIT_RING_SIZE - 1);
    g_adwSendSeqNumBase[nClient] += g_adwSendLastFragmentOrdinal[nClient] + 1;
    ResetPlayerNetworkState(nClient);
}

// ExecuteNetworkCallback @ 0x00401080 -- __fastcall(ECX = client, EDX = packet); flags and unused dword on stack (RET 8).
// FUNCTION: ROADRASH 0x00401080
void __fastcall ExecuteNetworkCallback(int nClient, DWORD *pPacket, BYTE bFlags, DWORD dwUnused)
{
    (void)dwUnused;
    if (bFlags & 4) g_adwSendQueueRings[nClient * XMIT_RING_SIZE + g_adwSendQueueTail[nClient]].pfnComplete(nClient, pPacket);
    if (bFlags & 1) ReturnNetworkPacketToPool(pPacket);
}

// GetReceiveFrameCounter @ 0x004010c0 -- __fastcall(ECX = client, EDX = offset); caller consumes AL only.
// FUNCTION: ROADRASH 0x004010c0
BYTE __fastcall GetReceiveFrameCounter(int nClient, BYTE bOffset)
{
    return (BYTE)g_adwRecvSeqNumBase[nClient] + bOffset;
}

// GetNetworkFrameCounter @ 0x004010d0 -- __fastcall(ECX = client, EDX = offset); caller consumes AL only.
// FUNCTION: ROADRASH 0x004010d0
BYTE __fastcall GetNetworkFrameCounter(int nClient, BYTE bOffset)
{
    return (BYTE)g_adwSendSeqNumBase[nClient] + bOffset;
}

// ExpandAckSequence @ 0x004010e0 -- __fastcall(ECX = client, EDX = sequence byte); expands wrapped ACKs.
// FUNCTION: ROADRASH 0x004010e0
int __fastcall ExpandAckSequence(int nClient, BYTE bSequence)
{
    int nDelta = (bSequence - g_adwSendSeqNumBase[nClient]) & 0xff;
    if (nDelta <= 0x80 && g_adwSendEpochPending[nClient]) nDelta += 0x100;
    return g_adwClientXmitSeqEpoch[nClient] + nDelta;
}

// ExpandReceiveSequence @ 0x00401120 -- __fastcall(ECX = client, EDX = sequence); expands incoming fragment sequence bytes.
// FUNCTION: ROADRASH 0x00401120
int __fastcall ExpandReceiveSequence(int nClient, BYTE bSequence)
{
    int nDelta = bSequence;
    nDelta -= g_adwRecvSeqNumBase[nClient];
    nDelta &= 0xff;
    if (nDelta <= 0x80 && g_adwRecvEpochPending[nClient]) nDelta += 0x100;
    nDelta += g_adwRecvSeqEpoch[nClient];
    return nDelta;
}

#include "NETSESSION.H"

// A slot of g_abAckQueueSeq with nothing queued.
#define ACK_QUEUE_EMPTY 0xffff
#define NETWORK_RECV_BUFFER_SIZE 0x7d0

enum { PACKET_COPY = 0x1, PACKET_CALLBACK = 0x4, PACKET_CAPACITY = 128, PACKET_RING_MASK = 0xf };
enum { RECEIVE_PACKET_READY = 2 };

// The packet that answers a queued frame: the four header bytes, then the CRC-16 trailer SendNetworkPacket
// appends on TAPI, which is why the size counts two bytes nothing here writes.
#pragma pack(push, 1)
struct PriorityFrame {
    BYTE bType;      // 0x00, XMIT_PRIORITY
    BYTE bTick;      // 0x01
    BYTE bSequence;  // 0x02
    BYTE bAck;       // 0x03, the receive frame counter
    WORD wChecksum;  // 0x04
};
#pragma pack(pop)

extern DWORD *g_pNetworkPacketAvailableList;
extern DWORD g_adwNetReceiveBufferCapacity[NETWORK_CLIENT_COUNT];
extern BYTE g_abRecvBufferStorage[NETWORK_CLIENT_COUNT * NETWORK_RECV_BUFFER_SIZE];
extern void *g_pNetworkPacketPool;
extern DWORD g_adwSendMsgCount[NETWORK_CLIENT_COUNT];

DWORD *AcquireNetworkPacket(void);
int __fastcall QueueNetworkEvent(int nClient, const void *pData, DWORD dwTag, DWORD dwSize, DWORD dwFlags);
void __fastcall ReleaseNetworkPackets(int);
void FreeNetworkPacketPool(void);

// GetPacketDataOffset @ 0x00401160 -- __fastcall(ECX = fragment index); the first frame reserves eight header bytes.
// FUNCTION: ROADRASH 0x00401160
int __fastcall GetPacketDataOffset(int nFragment)
{
    if (!nFragment) return 0;
    return nFragment * 71 - 8;
}

// CalculatePacketIndex @ 0x00401180 -- __fastcall(ECX = payload size).
// FUNCTION: ROADRASH 0x00401180
int __fastcall CalculatePacketIndex(int nSize)
{
    if (nSize <= 63) return 0;
    return (nSize - 63) / 71 + 1;
}

// UpdateNetworkPriority @ 0x004011a0 -- __fastcall(ECX = client, EDX = sequence), tick on stack; sorted 15-entry insertion.
// FUNCTION: ROADRASH 0x004011a0
void __fastcall UpdateNetworkPriority(int nClient, BYTE bSequence, BYTE bTick)
{
    int nSlot;
    int nOld, nOldTick;
    for (nSlot = 0; nSlot < XMIT_PRIORITY_COUNT; ++nSlot) {
        if ((BYTE)bSequence <= g_abAckQueueSeq[nClient * XMIT_PRIORITY_COUNT + nSlot]) {
            nOld = g_abAckQueueSeq[nClient * XMIT_PRIORITY_COUNT + nSlot];
            g_abAckQueueSeq[nClient * XMIT_PRIORITY_COUNT + nSlot] = (BYTE)bSequence;
            nOldTick = g_abAckQueueTick[nClient * XMIT_PRIORITY_COUNT + nSlot];
            g_abAckQueueTick[nClient * XMIT_PRIORITY_COUNT + nSlot] = bTick;
            if (nOld == 0xffff) return;
            if ((BYTE)bSequence == nOld) return;
            bTick = (BYTE)nOldTick;
            bSequence = nOld;
        }
    }
}

// ClearPriorityTable @ 0x00401210 -- __fastcall(ECX = client index).
// FUNCTION: ROADRASH 0x00401210
void __fastcall ClearPriorityTable(int nClient)
{
    memset(g_abAckQueueSeq + nClient * XMIT_PRIORITY_COUNT, 0xff, XMIT_PRIORITY_COUNT * sizeof(WORD));
}

// SendPriorityPacket @ 0x00401230 -- __fastcall(ECX = client); removes one entry from the 15-slot priority table.
// FUNCTION: ROADRASH 0x00401230
int __fastcall SendPriorityPacket(int nClient)
{
    struct PriorityFrame frame;
    int nSlot = 0, nIndex;
    WORD *pPriority = g_abAckQueueSeq + nClient * XMIT_PRIORITY_COUNT;

    do {
        if (*pPriority != ACK_QUEUE_EMPTY) {
            frame.bType = XMIT_PRIORITY;
            nIndex = nClient * XMIT_PRIORITY_COUNT + nSlot;
            frame.bSequence = (BYTE)g_abAckQueueSeq[nIndex];
            frame.bAck = GetReceiveFrameCounter(nClient, (BYTE)g_adwRecvWindowBase[nClient]);
            frame.bTick = g_abAckQueueTick[nIndex];
            SendNetworkPacket(nClient, (BYTE *)&frame, sizeof(frame));
            g_abAckQueueSeq[nIndex] = ACK_QUEUE_EMPTY;
            return 1;
        }
        ++pPriority;
        ++nSlot;
    } while (nSlot < XMIT_PRIORITY_COUNT);
    return 0;
}

// ConfirmPacketReceive @ 0x004012c0 -- __fastcall(ECX = client, EDX = ACK frame); accepts ACKs from the window base through base + 30.
// FUNCTION: ROADRASH 0x004012c0
void __fastcall ConfirmPacketReceive(int nClient, const NetworkTransmitFrame *pFrame)
{
    int nAck = ExpandAckSequence(nClient, pFrame->bSequence);
    if (nAck >= (int)g_adwSendWindowBase[nClient] && nAck <= (int)g_adwSendWindowBase[nClient] + 30 && nAck <= (int)g_adwSendLastFragmentOrdinal[nClient]) {
        g_abSendFragmentAcked[nClient * XMIT_WINDOW_SIZE + (nAck & 31)] = 1;
        while (g_abSendFragmentAcked[nClient * XMIT_WINDOW_SIZE + ((int)g_adwSendWindowBase[nClient] & 31)]) {
            UpdateNetworkState(nClient);
        }
        if ((int)g_adwSendLastFragmentOrdinal[nClient] < (int)g_adwSendWindowBase[nClient]) {
            ProcessNetworkEventQueue(nClient);
            StartQueuedTransmit(nClient);
        }
    }
}

// UpdateNetworkState @ 0x00401350 -- __fastcall(ECX = client); retires the slot behind the old base, not the base itself.
// FUNCTION: ROADRASH 0x00401350
void __fastcall UpdateNetworkState(int nClient)
{
    int nSlot;
    int nNext;
    nNext = ++g_adwSendWindowBase[nClient];
    nSlot = nClient * XMIT_WINDOW_SIZE + ((nNext - 2) & 31);
    g_abSendFragmentAcked[nSlot] = 0;
    g_abSendFragmentTries[nSlot] = 0;
    g_abSendFragmentTick[nSlot] = 0;
    if ((nNext & 0xff) >= 0xa0) {
        g_adwSendEpochPending[nClient] = 1;
        return;
    }
    if (g_adwSendEpochPending[nClient] && (nNext & 0xff) >= 0x20) {
        g_adwSendEpochPending[nClient] = 0;
        g_adwClientXmitSeqEpoch[nClient] += 0x100;
    }
}

// ProcessNetworkPacket @ 0x004013d0 -- __fastcall(ECX = client, EDX = data frame); dispatcher supplies only types 4, 5 and 9.
// FUNCTION: ROADRASH 0x004013d0
void __fastcall ProcessNetworkPacket(int nClient, const NetworkTransmitFrame *pFrame)
{
    int nSequence = ExpandReceiveSequence(nClient, pFrame->bSequence);
    DWORD nMarks;
    DWORD dwLength;
    const BYTE *pData;

    switch (pFrame->bType) {
    case XMIT_FIRST:
        pData = ((const struct FirstFragment *)pFrame)->abData;
        dwLength = sizeof(((const struct FirstFragment *)pFrame)->abData);
        if (!nSequence && g_adwRecvAssemblyPhase[nClient] == RX_PACKET_IDLE) {
            ClearNetworkReceiveState(nClient);
            g_adwRecvMsgTags[nClient] = ((const struct FirstFragment *)pFrame)->dwTag;
            g_anRecvMsgSize[nClient] = ((const struct FirstFragment *)pFrame)->nSize;
            g_adwRecvLastFragment[nClient] = CalculatePacketIndex(g_anRecvMsgSize[nClient]);
            g_adwRecvAssemblyPhase[nClient] = RX_PACKET_ASSEMBLING;
        }
        break;
    case XMIT_CONTINUATION:
        dwLength = sizeof(pFrame->abPayload);
        pData = pFrame->abPayload;
        break;
    case RX_AGGREGATE:
        dwLength = 3 * sizeof(pFrame->abPayload);
        pData = pFrame->abPayload;
        break;
    }
    if (nSequence >= (int)g_adwRecvWindowBase[nClient] && nSequence <= (int)(g_adwRecvWindowBase[nClient] + 30) &&
        nSequence <= (int)g_adwRecvLastFragment[nClient]) {
        if (g_adwRecvAssemblyPhase[nClient] == RX_PACKET_READY) return;
        if (pFrame->bType == RX_AGGREGATE) UpdateNetworkPriority(nClient, (BYTE)(pFrame->bSequence + 2), pFrame->bTick);
        else UpdateNetworkPriority(nClient, pFrame->bSequence, pFrame->bTick);
        if (g_adwRecvAssemblyPhase[nClient] != RX_PACKET_ASSEMBLING) return;
        nMarks = nClient * sizeof(g_abRecvFragmentDone[0]);
        *(DWORD *)((BYTE *)g_abRecvFragmentDone + nMarks + (nSequence & 31) * 4) = 1;
        if (pFrame->bType == RX_AGGREGATE) {
            *(DWORD *)((BYTE *)g_abRecvFragmentDone + nMarks + ((nSequence + 1) & 31) * 4) = 1;
            *(DWORD *)((BYTE *)g_abRecvFragmentDone + nMarks + ((nSequence + 2) & 31) * 4) = 1;
            if (g_adwRecvLastFragment[nClient] - nSequence == 2) {
                dwLength = g_anRecvMsgSize[nClient] - GetPacketDataOffset(nSequence);
            }
        }
        if (g_adwRecvLastFragment[nClient] == (DWORD)nSequence) {
            dwLength = g_anRecvMsgSize[nClient] - GetPacketDataOffset(nSequence);
        }
        memcpy((BYTE *)g_apRecvBuffer[nClient] + GetPacketDataOffset(nSequence), pData, dwLength);
        while (*(DWORD *)((BYTE *)g_abRecvFragmentDone + nMarks + (g_adwRecvWindowBase[nClient] & 31) * 4)) AdvanceNetworkState(nClient);
        if ((int)g_adwRecvWindowBase[nClient] <= (int)g_adwRecvLastFragment[nClient]) return;
        g_adwRecvAssemblyPhase[nClient] = RX_PACKET_READY;
        g_adwRecvSeqNumBase[nClient] += g_adwRecvLastFragment[nClient] + 1;
        g_adwRecvEpochPending[nClient] = 0;
        g_adwRecvSeqEpoch[nClient] = 0;
        g_adwRecvLastFragment[nClient] = 0;
        g_adwRecvWindowBase[nClient] = 0;
        memset((BYTE *)g_abRecvFragmentDone + nMarks, 0, sizeof(g_abRecvFragmentDone[0]));
        return;
    }
    nSequence -= g_adwRecvWindowBase[nClient];
    if ((nSequence >= 0xf0 && nSequence <= 0xff) || (nSequence < 0 && nSequence >= -0x20)) {
        UpdateNetworkPriority(nClient, pFrame->bSequence, pFrame->bTick);
    }
}

// AdvanceNetworkState @ 0x00401660 -- __fastcall(ECX = client); advances the receive window and byte-wrap epoch.
// FUNCTION: ROADRASH 0x00401660
void __fastcall AdvanceNetworkState(int nClient)
{
    DWORD dwNext = g_adwRecvWindowBase[nClient] + 1;
    DWORD *pMarks;
    g_adwRecvWindowBase[nClient] = dwNext;
    pMarks = g_abRecvFragmentDone[nClient];
    pMarks[(dwNext - 2) & 31] = 0;
    dwNext &= 0xff;
    if ((int)dwNext >= 0xa0) {
        g_adwRecvEpochPending[nClient] = 1;
        return;
    }
    if (g_adwRecvEpochPending[nClient] && (int)dwNext >= 0x20) {
        g_adwRecvEpochPending[nClient] = 0;
        g_adwRecvSeqEpoch[nClient] += 0x100;
    }
}

// StartQueuedTransmit @ 0x004016d0 -- __fastcall(ECX = client); starts the tail message's transmit unless one is already active.
// FUNCTION: ROADRASH 0x004016d0
void __fastcall StartQueuedTransmit(int nClient)
{
    int nPackets;

    if (!g_adwSendMsgActive[nClient] && g_adwSendQueueHead[nClient] != g_adwSendQueueTail[nClient]) {
        ResetPlayerNetworkState(nClient);
        nPackets = CalculatePacketIndex(g_adwSendQueueRings[nClient * XMIT_RING_SIZE + g_adwSendQueueTail[nClient]].dwSize);
        g_adwSendMsgActive[nClient] = 1;
        g_adwSendLastFragmentOrdinal[nClient] = nPackets;
    }
}

// BuildNetworkPacket @ 0x00401730 -- __fastcall(ECX = client); 32-slot retry window, 63 then 71 payload bytes.
// The final two frame bytes are filled only by the serial checksum path, as in retail.
// FUNCTION: ROADRASH 0x00401730
void __fastcall BuildNetworkPacket(int nClient)
{
    NetworkTransmitFrame packet;
    int nFirst, nFragment, nSlot;
    DWORD dwSize, dwLength;
    BYTE *pDest;

    nFirst = g_adwSendWindowBase[nClient];
    while ((int)g_adwSendNextFragment[nClient] >= nFirst) {
        DWORD dwNext = g_adwSendNextFragment[nClient];
        if ((int)dwNext > (int)g_adwSendWindowBase[nClient] + 30 ||
            (int)dwNext > (int)g_adwSendLastFragmentOrdinal[nClient] ||
            !g_abSendFragmentAcked[nClient * XMIT_WINDOW_SIZE + (dwNext & 31)]) {
            break;
        }
        g_adwSendNextFragment[nClient] = dwNext + 1;
    }
    if ((int)g_adwSendNextFragment[nClient] < nFirst ||
        (int)g_adwSendNextFragment[nClient] > (int)g_adwSendWindowBase[nClient] + 30 ||
        (int)g_adwSendNextFragment[nClient] > (int)g_adwSendLastFragmentOrdinal[nClient]) {
        g_adwSendNextFragment[nClient] = nFirst;
    }
    nFragment = (int)g_adwSendNextFragment[nClient];
    nSlot = nClient * XMIT_WINDOW_SIZE + (nFragment & 31);
    if (g_abSendFragmentTries[nSlot] && (signed char)(g_abSendFragmentTick[nSlot] + g_abResendTicks[nClient] - g_bNetTick) > 0) {
        g_adwSendNextFragment[nClient] = nFragment + 1;
        return;
    }
    if (!nFragment) {
        nSlot = nClient * XMIT_RING_SIZE + g_adwSendQueueTail[nClient];
        packet.bType = XMIT_FIRST;
        ((struct FirstFragment *)&packet)->nSize = g_adwSendQueueRings[nSlot].dwSize;
        ((struct FirstFragment *)&packet)->dwTag = g_adwSendQueueRings[nSlot].dwTag;
        dwSize = sizeof(((struct FirstFragment *)&packet)->abData);
        pDest = ((struct FirstFragment *)&packet)->abData;
    } else {
        dwSize = sizeof(packet.abPayload);
        pDest = packet.abPayload;
        packet.bType = XMIT_CONTINUATION;
    }
    if (g_adwSendLastFragmentOrdinal[nClient] == (DWORD)nFragment) {
        memset(pDest, 0, dwSize);
        dwLength = g_adwSendQueueRings[nClient * XMIT_RING_SIZE + g_adwSendQueueTail[nClient]].dwSize;
        dwSize = dwLength - GetPacketDataOffset(g_adwSendLastFragmentOrdinal[nClient]);
    }
    packet.bSequence = GetNetworkFrameCounter(nClient, (BYTE)g_adwSendNextFragment[nClient]);
    packet.bTick = g_bNetTick;
    memcpy(pDest, (BYTE *)g_adwSendQueueRings[nClient * XMIT_RING_SIZE + g_adwSendQueueTail[nClient]].pPacket +
           GetPacketDataOffset(g_adwSendNextFragment[nClient]), dwSize);
    SendNetworkPacket(nClient, (BYTE *)&packet, sizeof(packet));
    nSlot = nClient * XMIT_WINDOW_SIZE + (g_adwSendNextFragment[nClient] & 31);
    ++g_abSendFragmentTries[nSlot];
    g_abSendFragmentTick[nSlot] = g_bNetTick;
    ++g_adwSendNextFragment[nClient];
}

// SetNetworkBuffer @ 0x00401930 -- __fastcall(ECX = client, EDX = optional buffer), capacity on stack.
// FUNCTION: ROADRASH 0x00401930
void __fastcall SetNetworkBuffer(int nClient, void *pBuffer, DWORD dwCapacity)
{
    if (pBuffer) {
        g_apRecvBuffer[nClient] = pBuffer;
        g_adwNetReceiveBufferCapacity[nClient] = dwCapacity;
    } else {
        g_adwNetReceiveBufferCapacity[nClient] = NETWORK_RECV_BUFFER_SIZE;
        g_apRecvBuffer[nClient] = g_abRecvBufferStorage + nClient * NETWORK_RECV_BUFFER_SIZE;
    }
}

// ProcessNetworkMessage @ 0x00401970 -- __fastcall(ECX = client, EDX = payload).
// FUNCTION: ROADRASH 0x00401970
int __fastcall ProcessNetworkMessage(int nClient, const void *pData, DWORD dwTag, DWORD dwSize, DWORD dwFlags)
{
    int nSequence;

    if (g_pNetworkPacketPool) {
        nSequence = QueueNetworkEvent(nClient, pData, dwTag, dwSize, dwFlags);
        if (nSequence) StartQueuedTransmit(nClient);
        return nSequence;
    }
    return 0;
}

// QueueNetworkEvent @ 0x004019c0 -- __fastcall(ECX = client, EDX = payload).
// FUNCTION: ROADRASH 0x004019c0
int __fastcall QueueNetworkEvent(int nClient, const void *pData, DWORD dwTag, DWORD dwSize, DWORD dwFlags)
{
    void *pPacket;
    DWORD dwHead, dwIndex, dwSequence;

    if (((g_adwSendQueueHead[nClient] + 1) & PACKET_RING_MASK) == g_adwSendQueueTail[nClient]) return 0;
    if (dwFlags & PACKET_COPY) {
        if (dwSize > PACKET_CAPACITY) return 0;
        pPacket = AcquireNetworkPacket();
        if (!pPacket) return 0;
        memcpy(pPacket, pData, dwSize);
    } else {
        pPacket = (void *)pData;
    }
    dwHead = g_adwSendQueueHead[nClient];
    dwIndex = nClient * XMIT_RING_SIZE + dwHead;
    g_adwSendQueueRings[dwIndex].pPacket = pPacket;
    g_adwSendQueueRings[dwIndex].dwTag = dwTag;
    dwSequence = g_adwSendMsgCount[nClient];
    g_adwSendQueueRings[dwIndex].dwSize = dwSize;
    g_adwSendQueueRings[dwIndex].dwFlags = dwFlags;
    g_adwSendQueueHead[nClient] = (dwHead + 1) & PACKET_RING_MASK;
    g_adwSendMsgCount[nClient] = ++dwSequence;
    return dwSequence;
}

// SendNetworkMessage @ 0x00401a90 -- __fastcall(ECX = client, EDX = payload).
// FUNCTION: ROADRASH 0x00401a90
int __fastcall SendNetworkMessage(int nClient, const void *pData, DWORD dwTag, DWORD dwSize, DWORD dwFlags, void (__fastcall *pfnComplete)(int, const void *))
{
    DWORD dwHead;
    int nSequence;

    if (g_pNetworkPacketPool) {
        dwHead = g_adwSendQueueHead[nClient];
        nSequence = QueueNetworkEvent(nClient, pData, dwTag, dwSize, (dwFlags & PACKET_COPY) | PACKET_CALLBACK);
        if (nSequence) {
            g_adwSendQueueRings[nClient * XMIT_RING_SIZE + dwHead].pfnComplete = pfnComplete;
            StartQueuedTransmit(nClient);
        }
        return nSequence;
    }
    pfnComplete(nClient, pData);
    return 0;
}

// GetNetworkPlayerData @ 0x00401b00 -- __fastcall(ECX = client); EAX is the queued message tag.
// FUNCTION: ROADRASH 0x00401b00
DWORD __fastcall GetNetworkPlayerData(int nClient)
{
    if (g_adwRecvAssemblyPhase[nClient] == RECEIVE_PACKET_READY) return g_adwRecvMsgTags[nClient];
    return 0;
}

// ReceiveNetworkPacket @ 0x00401b20 -- __fastcall(ECX = client, EDX = optional tag), stack destination and capacity.
// The length comparison is signed; the entire receive state is cleared even for a truncated copy.
// FUNCTION: ROADRASH 0x00401b20
int __fastcall ReceiveNetworkPacket(int nClient, DWORD dwTag, void *pDest, int nCapacity)
{
    int nBytes;

    if (g_adwRecvAssemblyPhase[nClient] == RECEIVE_PACKET_READY && (!dwTag || g_adwRecvMsgTags[nClient] == dwTag)) {
        nBytes = g_anRecvMsgSize[nClient];
        if (nBytes >= nCapacity) nBytes = nCapacity;
        memcpy(pDest, g_apRecvBuffer[nClient], nBytes);
        ClearNetworkReceiveState(nClient);
        return nBytes;
    }
    return 0;
}

// FreeNetworkPacketPool @ 0x00401b90 -- no arguments, declared __cdecl.
// Called by ShutdownRaceState and ResetGlobalNetworkState.
// Free a live buffer and clear its slot; null is a no-op.
// FUNCTION: ROADRASH 0x00401b90
void FreeNetworkPacketPool(void)
{
    if (g_pNetworkPacketPool) {
        free(g_pNetworkPacketPool);
        g_pNetworkPacketPool = 0;
    }
}

// AcquireNetworkPacket @ 0x00401bb0 -- __cdecl; pops the free-list head and returns it in EAX, or null.
// FUNCTION: ROADRASH 0x00401bb0
DWORD *AcquireNetworkPacket(void)
{
    DWORD *pPacket = g_pNetworkPacketAvailableList;
#if defined(_WIN64)
    if (pPacket) memcpy(&g_pNetworkPacketAvailableList, pPacket, sizeof(g_pNetworkPacketAvailableList));
#else
    if (pPacket) g_pNetworkPacketAvailableList = (DWORD *)*pPacket;
#endif
    return pPacket;
}

// ReturnNetworkPacketToPool @ 0x00401bd0 -- __fastcall(ECX = returned packet).
// Returns an existing packet to the free list; no heap allocation or release.
// FUNCTION: ROADRASH 0x00401bd0
void __fastcall ReturnNetworkPacketToPool(DWORD *pPacket)
{
    if (g_pNetworkPacketPool && pPacket) {
#if defined(_WIN64)
        memcpy(pPacket, &g_pNetworkPacketAvailableList, sizeof(g_pNetworkPacketAvailableList));
#else
        *pPacket = (DWORD)g_pNetworkPacketAvailableList;
#endif
        g_pNetworkPacketAvailableList = pPacket;
    }
}

// ShutdownNetworkClient @ 0x00401bf0 -- __fastcall(ECX = client); initializes empty transport state.
// FUNCTION: ROADRASH 0x00401bf0
void __fastcall ShutdownNetworkClient(int nClient)
{
    InitializeNetworkBuffer();
    g_adwSendQueueTail[nClient] = 0;
    g_adwSendQueueHead[nClient] = 0;
    g_adwSendMsgCount[nClient] = 0;
    g_adwSendMsgDoneCount[nClient] = 0;
    g_adwRecvSeqNumBase[nClient] = 0;
    g_adwSendSeqNumBase[nClient] = 0;
    ClearPriorityTable(nClient);
    ResetPlayerNetworkState(nClient);
    ClearNetworkReceiveState(nClient);
    SetNetworkBuffer(nClient, 0, 0);
}

// InitializeNetworkBuffer @ 0x00401c50 -- __cdecl; 20 packet records of 0x80 bytes form the free list.
// FUNCTION: ROADRASH 0x00401c50
void InitializeNetworkBuffer(void)
{
    DWORD *pPacket;
    int nCount;

    if (!g_pNetworkPacketPool) {
        g_pNetworkPacketAvailableList = 0;
        g_pNetworkPacketPool = malloc(0xa00);
        if (g_pNetworkPacketPool) {
            pPacket = (DWORD *)g_pNetworkPacketPool;
            nCount = 20;
            do {
                ReturnNetworkPacketToPool(pPacket);
                pPacket += 0x20;
            } while (--nCount);
        }
    }
}

// ResetNetworkClient @ 0x00401ca0 -- __fastcall(ECX = client index).
// FUNCTION: ROADRASH 0x00401ca0
void __fastcall ResetNetworkClient(int nClient)
{
    ResetPlayerNetworkState(nClient);
    ClearNetworkReceiveState(nClient);
    ClearPriorityTable(nClient);
    ReleaseNetworkPackets(nClient);
}

// ReleaseNetworkPackets @ 0x00401cc0 -- __fastcall(ECX = client index).
// Walk the sixteen-slot ring and return every entry with nonzero flags to the pool, copied or not.
// FUNCTION: ROADRASH 0x00401cc0
void __fastcall ReleaseNetworkPackets(int nClient)
{
    if (g_adwSendQueueTail[nClient] != g_adwSendQueueHead[nClient]) {
        do {
            DWORD nIndex = g_adwSendQueueTail[nClient] + nClient * XMIT_RING_SIZE;
            if (g_adwSendQueueRings[nIndex].dwFlags) {
                ReturnNetworkPacketToPool(g_adwSendQueueRings[nIndex].pPacket);
            }
            ++g_adwSendMsgDoneCount[nClient];
            g_adwSendQueueTail[nClient] = (g_adwSendQueueTail[nClient] + 1) & 15;
        } while (g_adwSendQueueTail[nClient] != g_adwSendQueueHead[nClient]);
    }
}

// ResetPlayerNetworkState @ 0x00401d40 -- __fastcall(ECX = client index).
// FUNCTION: ROADRASH 0x00401d40
void __fastcall ResetPlayerNetworkState(int nClient)
{
    g_adwSendEpochPending[nClient] = 0;
    g_adwClientXmitSeqEpoch[nClient] = 0;
    g_adwSendLastFragmentOrdinal[nClient] = 0;
    g_adwSendWindowBase[nClient] = 0;
    g_adwSendNextFragment[nClient] = 0;
    memset(g_abSendFragmentAcked + nClient * XMIT_WINDOW_SIZE, 0, XMIT_WINDOW_SIZE * sizeof(DWORD));
    memset(g_abSendFragmentTries + nClient * XMIT_WINDOW_SIZE, 0, XMIT_WINDOW_SIZE);
    memset(g_abSendFragmentTick + nClient * XMIT_WINDOW_SIZE, 0, XMIT_WINDOW_SIZE);
    g_adwSendMsgActive[nClient] = 0;
}

// ClearNetworkReceiveState @ 0x00401db0 -- __fastcall(ECX = client index).
// FUNCTION: ROADRASH 0x00401db0
void __fastcall ClearNetworkReceiveState(int nClient)
{
    g_adwRecvEpochPending[nClient] = 0;
    g_adwRecvSeqEpoch[nClient] = 0;
    g_adwRecvLastFragment[nClient] = 0;
    g_adwRecvWindowBase[nClient] = 0;
    memset(g_abRecvFragmentDone[nClient], 0, sizeof(g_abRecvFragmentDone[nClient]));
    g_adwRecvAssemblyPhase[nClient] = 0;
}

// The transfer-progress accessors. EA's anniversary image keeps these two procedures among the twins of
// the functions above, with GetPacketDataOffset expanded in each. Its incremental link prunes nothing;
// retail's reference pass drops every procedure nothing calls, and all the data they use is still in
// retail. Addresses below belong to the anniversary image; see
// tools/filecheck/linkstate/README.md for verification and limits.

// GetReceivedDataSize @ 0x00475970 (anniversary) -- __fastcall(ECX = client); the payload bytes below the receive window.
int __fastcall GetReceivedDataSize(int nClient)
{
    return GetPacketDataOffset(g_adwRecvWindowBase[nClient]);
}

// GetUnconfirmedDataSize @ 0x00475f10 (anniversary) -- __fastcall(ECX = client); the active message's bytes from
// the send window on, or zero while no message is active.
int __fastcall GetUnconfirmedDataSize(int nClient)
{
    if (g_adwSendMsgActive[nClient] == 1) {
        return g_adwSendQueueRings[nClient * XMIT_RING_SIZE + g_adwSendQueueTail[nClient]].dwSize -
               GetPacketDataOffset(g_adwSendWindowBase[nClient]);
    }
    return 0;
}
