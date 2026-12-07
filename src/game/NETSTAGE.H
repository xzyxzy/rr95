#ifndef RR_NETSTAGE_H
#define RR_NETSTAGE_H

#include "RACEFORWARD.H"
#include <string.h>

// NETWORK_TRANSPORT_TAPI is NETXMIT.H's too (one definition in RACEFORWARD.H moves TransmitNetworkStatus),
// so whichever header comes first declares it. NET_STAGE_COP is RACERFLOW.H's RACER_COP_SLOT.
enum {
    NET_STAGE_RECORDS = 3,
#ifndef RR_NETWORK_TRANSPORT_TAPI_DEFINED
    NETWORK_TRANSPORT_TAPI = 388,
#define RR_NETWORK_TRANSPORT_TAPI_DEFINED
#endif
    NET_STAGE_COP = RACER_SLOT_COUNT - 1
};
#pragma pack(push, 1)
typedef struct NetworkStageFrame {
    BYTE bTag;                       // 0x00
    BYTE bRecords;                   // 0x01, record-start bitmask
    RaceStatePacket aRecords[3];     // 0x02..0x49
    BYTE abChecksum[0x4c - 0x4a];    // 0x4a..0x4b, the CRC-16 trailer AppendChecksum stores on TAPI
} NetworkStageFrame;
#pragma pack(pop)
STATIC_ASSERT(sizeof(NetworkStageFrame) == 0x4c, NetworkStageFrameSize);

#define NET_STAGE_FRAMES ((NetworkStageFrame *)g_abNetStageFrames)
#define NET_STAGE_COUNTS g_adwNetStageRecordCounts

extern RaceStatePacket g_abNetHazardRecords[NETWORK_CLIENT_COUNT];
extern RaceStatePacket g_abNetTrafficRecords[NETWORK_CLIENT_COUNT];
extern RaceStatePacket g_abNetPaceRecords[NETWORK_CLIENT_COUNT];
extern RaceStatePacket g_abNetLightRecords[NETWORK_CLIENT_COUNT];
extern RaceStatePacket g_abNetSendDamage[RACER_SLOT_COUNT];
extern RaceStatePacket g_abNetSendRiderPos[RACER_SLOT_COUNT];
extern RaceStatePacket g_abNetSendEjection[RACER_SLOT_COUNT * NETWORK_EJECTION_RECORDS];
extern RaceStatePacket g_abNetSendRemount[RACER_SLOT_COUNT];
extern RaceStatePacket g_abNetSendBikePos[RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyStateUpdate[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern RaceStatePacket g_abNetSessionOwnerBuffer, g_abNetSessionInWorldBuf;
extern RaceStatePacket g_abChallengeRecord;
extern RaceStatePacket g_aNetRacerStateOut[RACER_SLOT_COUNT], g_aSendOwnerRequest[RACER_SLOT_COUNT], g_aNetSentOwnerAssign[RACER_SLOT_COUNT];
extern DWORD g_dwNetTrafficPending;
extern BYTE g_abNetStageFrames[NETWORK_CLIENT_COUNT * sizeof(NetworkStageFrame)];
extern DWORD g_adwNetStageRecordCounts[NETWORK_CLIENT_COUNT];

void __fastcall FlushNetworkStageFrame(int nClient);
char __fastcall FlushNetworkQueue(int nClient);
char __fastcall FlushRacerNetworkData(int nClient);
char __fastcall ProcessNetworkQueueSlot(int nClient);
char __fastcall ProcessNetworkQueueRider(int nClient);
int __fastcall FlushRacerQueueByIndex(int nClient, int nSlot);
void __fastcall SendMessageToRider(int nClient, BYTE *pPacket, DWORD dwSize);
void ClearNetworkBuffers(void);
void SendRacerOwnerSnapshot(void);
void SendInWorldMaskSnapshot(void);
void SendRaceChallenge(void);

#endif
