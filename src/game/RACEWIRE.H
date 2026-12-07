#ifndef RR_RACEWIRE_H
#define RR_RACEWIRE_H

#include <windows.h>
#include "SESSIONROSTER.H"

enum {
    // A RaceStatePacket's bTag: the kind of record it carries.
#ifdef RR_RECORDS_H
    // Declared on purpose, though no unit that takes this branch reads them: without any one, ResolveCollision moves.
    NETWORK_PACE_TAG = 0, NETWORK_BIKE_POS_TAG, NETWORK_RIDER_POS_TAG,
    NETWORK_EJECTION_TAG, NETWORK_REMOUNT_TAG, NETWORK_DAMAGE_TAG,
    NETWORK_TRAFFIC_TAG, NETWORK_LIGHT_TAG, NETWORK_HAZARD_TAG,
    NETWORK_RACER_STATUS_TAG = 10, NETWORK_COP_STATE_TAG = 13
};
#define NETWORK_INPUT_TAG 14
#else
    NETWORK_PACE_TAG = 0
};
#define NETWORK_BIKE_POS_TAG 1
#endif

// One RaceStatePacket: every per-racer and per-client network table holds records of this size, and an
// ejection takes two of them.
#define NETWORK_RECORD_SIZE 0x18
#define NETWORK_EJECTION_RECORDS 2
// The input history keeps each racer's last three NetworkInputSample records (NETSTATEIN.H), oldest first.
#define NETWORK_INPUT_HISTORY 3
#define NETWORK_INPUT_SAMPLE_SIZE 0x38

// Six network tables that retail lays out back to back from 0x00498118, held as one object.
struct NetworkTables {
    BYTE abStageDirtyEjection[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];                     /* 0x000, [client][racer] */
    BYTE abInputHistory[RACER_SLOT_COUNT][NETWORK_INPUT_HISTORY][NETWORK_INPUT_SAMPLE_SIZE]; /* 0x080, [racer][sample] */
    BYTE abQueueDirtyLight[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];                    /* 0xb00, [destination][source] */
    BYTE abRelayDirtyBikePos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];                      /* 0xb40, [client][racer] */
    BYTE abWeaponHandoverPending[RACER_SLOT_COUNT];                                         /* 0xbc0 */
    BYTE abRelayCopState[NETWORK_CLIENT_COUNT * NETWORK_RECORD_SIZE];                       /* 0xbd0, relayed records */
};

#ifndef RR_RECORDS_H
#include "RECORDS.H"

#define NETWORK_RIDER_POS_TAG 2
#define NETWORK_EJECTION_TAG 3
#define NETWORK_REMOUNT_TAG 4
#define NETWORK_DAMAGE_TAG 5
#define NETWORK_TRAFFIC_TAG 6
#define NETWORK_LIGHT_TAG 7
#define NETWORK_HAZARD_TAG 8
#define NETWORK_RACER_STATUS_TAG 10
#define NETWORK_COP_STATE_TAG 13
#define NETWORK_INPUT_TAG 14
#endif

// The racer roster, g_apRacers, RACER_SLOT_COUNT (SESSIONROSTER.H) long. Slot 0 is the player and slot 15
// the cop; each bike's rider sits at the bike's index in apRiders.
struct RacerTable {
    struct Racer *apBikes[RACER_SLOT_COUNT];   /* 0x00 */
    struct Rider *apRiders[RACER_SLOT_COUNT];  /* 0x40 */
};

#pragma pack(push, 1)
typedef struct RaceStatePacket {
    BYTE bRacer : 4;                            // 0x00, low nibble
    BYTE bTag : 4;                              // 0x00, high nibble, one of the NETWORK_*_TAG values
    DWORD dwFrame;                              // 0x01
    BYTE abPayload[NETWORK_RECORD_SIZE - 0x05]; // 0x05..0x17
} RaceStatePacket;
#pragma pack(pop)
STATIC_ASSERT(sizeof(RaceStatePacket) == NETWORK_RECORD_SIZE, RaceStatePacketSize);

extern struct Racer *g_pPlayerRacer, *g_pCopRacer;
extern struct RacerTable g_apRacers;
extern int g_nMaxRacerCount;
extern DWORD g_dwFrameCounter;
extern BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
extern BYTE g_abSessionRoster[SESSION_ROSTER_SIZE], g_abClientRaceFinished[NETWORK_CLIENT_COUNT];
extern BYTE g_bCopReleasePending, g_bCopAnnouncementPending, g_bRacerTableReady;
extern WORD g_awClientInWorldMasks[NETWORK_CLIENT_COUNT];
extern signed char g_abNetworkRacerOwner[RACER_SLOT_COUNT];
extern RaceStatePacket g_abNetSendCopStateBuf[NETWORK_CLIENT_COUNT];
extern struct NetworkTables g_NetworkTables;

char __fastcall IsNetworkClientRacing(int nClient);
int GetNetworkClientCount(void);
void PublishCopState(void);
void BuildCopStatePacket(void);
void __fastcall ReleaseClientRacerAssignments(int nClient);
void __fastcall ReleaseRacerOwnership(struct Racer *pRacer, int nClient);
void __fastcall ReleaseCopOwnership(int nClient);
void __fastcall DeactivateNetworkRacer(int nClient);
void __fastcall SetCopReleasePending(BYTE bMode);
BYTE IsCopAnnouncementPending(void);
BYTE IsRacerTableReady(void);
void __fastcall SetNetworkDirtyFlag(int nClient, BYTE bTag, BYTE bRacer);
void __fastcall BroadcastNetworkDirty(BYTE bTag, BYTE bRacer);
struct Racer *__fastcall FindRacerById(int nRacer);

#endif
