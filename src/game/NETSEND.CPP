// NETSEND.CPP -- the network transport: timer lifetime and timeout, client resets, serial and socket
// receive, transmit and packet dispatch. The first part was C and keeps C linkage.

#include <windows.h>

extern "C" {

extern DWORD g_dwNetworkIdleTimeoutTicks;

extern UINT g_uNetworkTimer;


// ProcessNetworkPlayers @ 0x00430e90, in NETTICK.C -- five-argument WinMM callback, RET 0x14 at 0x00430f61.
#if defined(_WIN64)
void CALLBACK ProcessNetworkPlayers(UINT nTimerId, UINT nMessage, DWORD_PTR dwUser,
                                    DWORD_PTR dwReserved1, DWORD_PTR dwReserved2);
#else
void CALLBACK ProcessNetworkPlayers(UINT nTimerId, UINT nMessage, DWORD dwUser,
                                    DWORD dwReserved1, DWORD dwReserved2);
#endif

enum { TIMER_PERIOD_MS = 33, TIMER_RESOLUTION_MS = 1 };

// StartTimerEvent @ 0x0043b210 -- no arguments; caller declares __cdecl.
// WinMain is the sole caller. Register a periodic callback only when no timer
// id is stored. A zero timeSetEvent result is stored without retry or fallback.
// FUNCTION: ROADRASH 0x0043b210
void StartTimerEvent(void)
{
    if (!g_uNetworkTimer) {
        g_uNetworkTimer = timeSetEvent(TIMER_PERIOD_MS, TIMER_RESOLUTION_MS,
                                   ProcessNetworkPlayers, 0, TIME_PERIODIC);
    }
}

// StopTimerEvent @ 0x0043b240 -- no arguments; caller declares __cdecl.
// WinMain is the sole caller. The binary calls timeKillEvent even when the id
// is zero, ignores its result, then unconditionally clears the stored id.
// FUNCTION: ROADRASH 0x0043b240
void StopTimerEvent(void)
{
    timeKillEvent(g_uNetworkTimer);
    g_uNetworkTimer = 0;
}

// GetNetworkTimeout @ 0x0043b260 -- no arguments, unsigned result in EAX.
// StartRaceFromCourseSelect is the sole caller. Recover the timeout in seconds
// with unsigned division; the retail emits DIV, not signed IDIV.
// FUNCTION: ROADRASH 0x0043b260
DWORD GetNetworkTimeout(void)
{
    return g_dwNetworkIdleTimeoutTicks / 30;
}

// SetNetworkTimeout @ 0x0043b270 -- __fastcall(ECX = seconds).
// Called from WinMain, StartRaceFromCourseSelect and RunGameLoop. The original
// multiplies by 30 using ADD/LEA/LEA, then stores the low dword without checks.
// FUNCTION: ROADRASH 0x0043b270
void __fastcall SetNetworkTimeout(DWORD dwSeconds)
{
    g_dwNetworkIdleTimeoutTicks = dwSeconds * 30;
}

#include "NETSESSION.H"

// ResetClientConnection @ 0x0043b280 -- __fastcall(ECX = client).
// FUNCTION: ROADRASH 0x0043b280
void __fastcall ResetClientConnection(int nClient)
{
    g_adwLinkState[nClient] = 1;
    ShutdownNetworkClient(nClient);
    ClearNetworkFlag(nClient);
    g_adwRxIdleTicks[nClient] = 0;
    g_abResendTicks[nClient] = 7;
}

#include "PHONEFMT.H"

void __fastcall InitializeNetworkInfo(const DWORD *pId, int nServer);

enum { NETWORK_FRAME_HELLO = 1, NETWORK_FIRST_PRIORITY = 7 };

// ResetAllNetworkClients @ 0x0043b2b0 -- __fastcall(ECX = four-byte id, EDX = server flag).
// Resets all eight clients and seeds the outgoing hello frame.
// FUNCTION: ROADRASH 0x0043b2b0
int __fastcall ResetAllNetworkClients(const DWORD *pId, int nServer)
{
    int nClient;

    for (nClient = 0; nClient < NETWORK_CLIENT_COUNT; ++nClient) {
        ShutdownNetworkClient(nClient);
        g_adwRxFrameCounts[nClient] = 0;
        g_adwRxIdleTicks[nClient] = 0;
        g_adwSerialReceiveStage[nClient] = 1;
        g_abResendTicks[nClient] = NETWORK_FIRST_PRIORITY;
    }
    InitializeNetworkInfo(pId, nServer);
    g_bNetTick = 0;
    return 1;
}

// NETHANDSHAKE.C owns InitializeNetworkInfo @ 0x0043c380 and ClearNetworkFlag @ 0x0043c3e0.
// Their 0x70-byte span follows the road emitter, not ResetAllNetworkClients @ 0x0043b2b0.

// RXCLOSE.C, RXRESEND.C and RXCOUNTERS.C preserve 0x00497830..0x0049787f in
// native common storage. ResetAllNetworkClients @ 0x0043b2b0 increments its
// cursors before storing, so its folded bases fall in the preceding arrays.


// TAPISESSION.C owns the modem mode at the head of retail's telephony block.
extern DWORD g_dwModemMode;

// CheckNetworkTimeout @ 0x0043b320 -- __fastcall(ECX = client index); unsigned threshold, full EAX result.
// FUNCTION: ROADRASH 0x0043b320
int __fastcall CheckNetworkTimeout(int nClient)
{
    if (!g_dwModemMode) return 0;
    if (g_dwNetworkIdleTimeoutTicks) return g_dwNetworkIdleTimeoutTicks < g_adwRxIdleTicks[nClient];
    return 0;
}

void FreeNetworkPacketPool(void);

// ResetGlobalNetworkState @ 0x0043b350 -- __cdecl; all eight client slots, then arena free.
// FUNCTION: ROADRASH 0x0043b350
void ResetGlobalNetworkState(void)
{
    // Client-before-offset declaration preserves ESI/EDI allocation in VC4.
    int nClient = 0;
    int nOffset = 0;
    do {
        *(DWORD *)((BYTE *)g_adwSerialReceiveStage + nOffset) = 0;
        *(DWORD *)((BYTE *)g_adwLinkState + nOffset) = 2;
        ResetNetworkClient(nClient++);
        nOffset += 4;
    } while (nOffset < NETWORK_CLIENT_COUNT * 4);
    FreeNetworkPacketPool();
}

}


// ProcessSerialNetwork @ 0x0043b390 -- __cdecl; 0x0043b3a1 is a fall-through prologue fragment, not a separate function.
// FUNCTION: ROADRASH 0x0043b390
void ProcessSerialNetwork(void)
{
    DWORD dwClient;
    BYTE abFrame[256];
    int nRead;
    int nSize;

    if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
        if (g_adwSerialReceiveStage[g_bIsNetworkHost]) {
            ++g_bNetTick;
            ++g_adwRxIdleTicks[g_bIsNetworkHost];
            while (CheckSerialData((SerialPort *)g_pSerialPort) > 0) {
                switch (g_adwSerialReceiveStage[g_bIsNetworkHost]) {
                case SERIAL_RX_INITIAL:
                case SERIAL_RX_RESET:
                    g_nSerialRxMarkerCount = 0;
                    g_adwSerialReceiveStage[g_bIsNetworkHost] = SERIAL_RX_SYNC;
                case SERIAL_RX_SYNC:
                    while (((SerialPort *)g_pSerialPort)->ReadSerialBuffer(abFrame, 1) == 1) {
                        if (abFrame[0] == SERIAL_RX_MARKER) {
                            if (++g_nSerialRxMarkerCount >= 2) {
                                g_adwSerialReceiveStage[g_bIsNetworkHost] = SERIAL_RX_TYPE;
                                break;
                            }
                        } else g_nSerialRxMarkerCount = 0;
                    }
                    break;
                case SERIAL_RX_TYPE:
                    if (((SerialPort *)g_pSerialPort)->ReadSerialBuffer(abFrame, 1) == 1) {
                        g_bTapiRxPacketType = abFrame[0];
                        switch ((char)abFrame[0]) {
                        case RX_HANDSHAKE:
                            g_nActiveSerialRxFrameBytes = 76;
                            g_adwSerialReceiveStage[g_bIsNetworkHost] = SERIAL_RX_BODY;
                            break;
                        case XMIT_FIRST:
                        case XMIT_CONTINUATION:
                            g_nActiveSerialRxFrameBytes = 76;
                            g_adwSerialReceiveStage[g_bIsNetworkHost] = SERIAL_RX_BODY;
                            break;
                        case XMIT_PRIORITY:
                            g_nActiveSerialRxFrameBytes = 6;
                            g_adwSerialReceiveStage[g_bIsNetworkHost] = SERIAL_RX_BODY;
                            break;
                        case RX_AGGREGATE:
                            g_nActiveSerialRxFrameBytes = 218;
                            g_adwSerialReceiveStage[g_bIsNetworkHost] = SERIAL_RX_BODY;
                            break;
                        case RX_GAMEPLAY:
                            g_nActiveSerialRxFrameBytes = 76;
                            g_adwSerialReceiveStage[g_bIsNetworkHost] = SERIAL_RX_BODY;
                            break;
                        case SERIAL_RX_MARKER: break;
                        default: g_adwSerialReceiveStage[g_bIsNetworkHost] = SERIAL_RX_RESET; break;
                        }
                    }
                    break;
                case SERIAL_RX_BODY:
                    if (CheckSerialData((SerialPort *)g_pSerialPort) < g_nActiveSerialRxFrameBytes - 1) return;
                    abFrame[0] = g_bTapiRxPacketType;
                    nRead = ((SerialPort *)g_pSerialPort)->ReadSerialBuffer(abFrame + 1, g_nActiveSerialRxFrameBytes - 1);
                    if (g_nActiveSerialRxFrameBytes - nRead != 1) {
                        g_adwSerialReceiveStage[g_bIsNetworkHost] = SERIAL_RX_RESET;
                    } else if (VerifyChecksum(abFrame, g_nActiveSerialRxFrameBytes)) {
                        DispatchNetworkPacket(g_bIsNetworkHost, abFrame);
                        g_adwSerialReceiveStage[g_bIsNetworkHost] = SERIAL_RX_RESET;
                    } else {
                        g_adwSerialReceiveStage[g_bIsNetworkHost] = SERIAL_RX_RESET;
                        if (abFrame[g_nActiveSerialRxFrameBytes - 1] == SERIAL_RX_MARKER) {
                            g_nSerialRxMarkerCount = 1;
                            g_adwSerialReceiveStage[g_bIsNetworkHost] = SERIAL_RX_SYNC;
                        }
                    }
                    break;
                }
            }
        }
    } else {
        ++g_bNetTick;
        while ((nSize = ReadNetworkSocket((char *)abFrame, sizeof(abFrame), &dwClient)) != 0) {
            abFrame[nSize] = 0;
            DispatchNetworkPacket(dwClient, abFrame);
        }
    }
}

// RXTYPE.CPP and RXSTATE.CPP keep this unit's receive type/state/frame-size
// group in native .bss. ResetAllNetworkClients @ 0x0043b2b0 folds an incremented
// state index into the seven-byte gap after the receive type.


// ScheduleClientClose @ 0x0043b6e0 -- __fastcall(ECX = client); schedules deferred transmit cleanup.
// This late helper links before ProcessNetworkTransmit @ 0x0043b6f0, not with
// the early roster callbacks. Its aligned slot is 0x10 bytes.
// FUNCTION: ROADRASH 0x0043b6e0
void __fastcall ScheduleClientClose(int nClient)
{
    g_abClientCloseScheduled[nClient] = 1;
}


// ProcessNetworkTransmit @ 0x0043b6f0 -- __cdecl; serial uses a 24-tick threshold, sockets use strictly more than 24.
// FUNCTION: ROADRASH 0x0043b6f0
void ProcessNetworkTransmit(void)
{
    int nOffset, nClient; // Declaration order preserves the retail ESI/EDI allocation in VC4.

    if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
        if (g_adwSerialReceiveStage[g_bIsNetworkHost]) {
            ++g_adwTxIdleTicks[g_bIsNetworkHost];
            while (SendPriorityPacket(g_bIsNetworkHost)) {}
            nClient = g_bIsNetworkHost;
            if (!g_adwLinkState[nClient] || (int)g_adwTxIdleTicks[nClient] >= 24) {
                SendNetworkStatus(nClient);
                return;
            }
            if (g_adwSendMsgActive[nClient] && g_adwLinkState[nClient] == 1) {
                DAT_004977cc = 0;
                BuildNetworkPacket(nClient);
                return;
            }
        }
    } else {
        nClient = 0;
        nOffset = 0;
        do {
            ++*(DWORD *)((BYTE *)g_adwRxIdleTicks + nOffset);
            ++*(DWORD *)((BYTE *)g_adwTxIdleTicks + nOffset);
            while (SendPriorityPacket(nClient)) {}
            if (!*(DWORD *)((BYTE *)g_adwLinkState + nOffset) || (int)*(DWORD *)((BYTE *)g_adwTxIdleTicks + nOffset) > 24) {
                SendNetworkStatus(nClient);
            } else if (*(DWORD *)((BYTE *)g_adwSendMsgActive + nOffset) && *(DWORD *)((BYTE *)g_adwLinkState + nOffset) == 1) {
                BuildNetworkPacket(nClient);
            }
            if (g_abClientCloseScheduled[nClient] && !*(DWORD *)((BYTE *)g_adwSendMsgActive + nOffset) && !SendPriorityPacket(nClient)) {
                CloseNetworkSocket(nClient);
                ResetNetworkClient(nClient);
                g_abClientCloseScheduled[nClient] = 0;
            }
            nOffset += 4;
            ++nClient;
        } while (nOffset < NETWORK_CLIENT_COUNT * 4);
    }
}


// SendNetworkPacket @ 0x0043b830 -- __fastcall(ECX = client, EDX = frame), size on stack, RET 4.
// FUNCTION: ROADRASH 0x0043b830
DWORD __fastcall SendNetworkPacket(int nClient, BYTE *pPacket, DWORD dwSize)
{
    BYTE abSerial[512];

    g_adwTxIdleTicks[nClient] = 0;
    if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
        AppendChecksum(pPacket, dwSize);
        abSerial[1] = abSerial[0] = 0x10;
        memcpy(abSerial + 2, pPacket, dwSize);
        ((SerialPort *)g_pSerialPort)->WriteSerialData(abSerial, (short)((int)dwSize + 2));
    } else {
        SendNetworkData(nClient, (const char *)pPacket, dwSize);
    }
    return 1;
}


// DispatchNetworkPacket @ 0x0043b8c0 -- __fastcall(ECX = client, EDX = frame); even unknown types reset the timeout.
// FUNCTION: ROADRASH 0x0043b8c0
void __fastcall DispatchNetworkPacket(int nClient, const BYTE *pFrame)
{
    ++g_adwRxFrameCounts[nClient];
    switch (pFrame[0]) {
    case RX_HANDSHAKE: HandlePacketHandshake(nClient, pFrame); break;
    case XMIT_FIRST:
    case XMIT_CONTINUATION:
    case RX_AGGREGATE: ProcessNetworkPacket(nClient, (const NetworkTransmitFrame *)pFrame); break;
    case XMIT_PRIORITY: ConfirmPacketReceive(nClient, (const NetworkTransmitFrame *)pFrame); break;
    case RX_GAMEPLAY: HandleGameplayFrame(nClient, pFrame); break;
    }
    g_adwRxIdleTicks[nClient] = 0;
}
