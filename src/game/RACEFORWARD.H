#ifndef RR_RACEFORWARD_H
#define RR_RACEFORWARD_H

#include "RACEWIRE.H"

enum {
    // NETSTAGE.H's NETWORK_TRANSPORT_TAPI; that name here, in place of NETSTAGE.H's, moves TransmitNetworkStatus,
    // and so does one symbol more or fewer in this header: see RACEREPLICATION.C.
    RACE_FORWARD_TAPI = 388,
    RACE_FORWARD_OWNER_TAG = 11,
    RACE_FORWARD_FRAME = 10,
    RACE_FORWARD_FRAME_SIZE = 0x4c
};

extern int g_nNetworkTransport;
extern BYTE g_abPendingNetRelayFrames[NETWORK_CLIENT_COUNT * RACE_FORWARD_FRAME_SIZE];
extern RaceStatePacket g_abNetRelayRecentBikePos[RACER_SLOT_COUNT];
extern BYTE g_abNetRelayDirtyOwnerAssign[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetRelayDirtyCopState[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern BYTE g_abNetQueueDirtyTraffic[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern RaceStatePacket g_abNetRelayRacerStatusCopies[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern RaceStatePacket g_abNetRelayEjections[RACER_SLOT_COUNT * NETWORK_EJECTION_RECORDS];
extern RaceStatePacket g_abNetQueueHazard[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern RaceStatePacket g_abNetQueueTrafficSnapshots[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern RaceStatePacket g_abNetQueueLight[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern RaceStatePacket g_abNetSendInputRecords[RACER_SLOT_COUNT];
extern BYTE g_abNetRelayDirtyRiderPos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern RaceStatePacket g_abNetRelayRiderPos[RACER_SLOT_COUNT];
extern RaceStatePacket g_abNetRelayRemount[RACER_SLOT_COUNT];
extern BYTE g_abNetRelayDirtyRemountFlags[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetRelayDirtyEjection[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetRelayDirtyRacerStatus[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetRelayDirtyDamage[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern RaceStatePacket g_abNetRelayOwnerAssign[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern RaceStatePacket g_abNetRelayDamage[RACER_SLOT_COUNT];
extern BYTE g_abNetQueueDirtyHazards[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern BYTE g_abNetRelayDirtyInput[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern DWORD g_adwNetRelayRecordCounts[NETWORK_CLIENT_COUNT];

void __fastcall QueueNetworkUpdate(int nRacer, int nClient, BYTE bTag, const void *pRecord);
// PropagateNetworkUpdate @ 0x0043f170 -- __fastcall(CL = tag, DL = racer).
void __fastcall PropagateNetworkUpdate(BYTE, BYTE);
// MarkNetworkBufferDirty @ 0x0043f200 -- __fastcall(ECX = client, DL = tag), racer on stack.
void __fastcall MarkNetworkBufferDirty(int, BYTE, BYTE);
// PropagateNetworkToRider @ 0x0043f2e0 -- __fastcall(CL = tag, DL = racer), rider on stack.
void __fastcall PropagateNetworkToRider(BYTE, BYTE, int);
// SetNetworkDirtyByRider @ 0x0043f370 -- __fastcall(ECX = client, DL = tag), racer and rider on stack.
void __fastcall SetNetworkDirtyByRider(int, BYTE, BYTE, int);
void __fastcall PropagateNetworkByRider(BYTE bTag, BYTE bKind, BYTE bRacer, int nRider);
void __fastcall MarkNetworkDirtyByRider(int nClient, BYTE bTag, BYTE bKind, BYTE bRacer, int nRider);
void __fastcall FlushNetworkStatus(int nClient);
BYTE __fastcall TransmitNetworkStatus(int nClient);

#endif
