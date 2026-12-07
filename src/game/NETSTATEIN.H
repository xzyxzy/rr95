#ifndef RR_NETSTATEIN_H
#define RR_NETSTATEIN_H

#include "RACEWIRE.H"

enum {
    NETWORK_SAMPLE_PRESENT = 0x01,
    NETWORK_SAMPLE_FIRST_DELTA = 0x02,
    NETWORK_SAMPLE_SECOND_DELTA = 0x04,
    NETWORK_SAMPLE_MAX_GAP = 20,
    NETWORK_ACTOR_BIKE = 0x04,
    NETWORK_RECORD_DAMAGE = 0x50
};

#pragma pack(push, 1)
typedef struct NetworkInputSample {
    int anValues[12];           // 0x00..0x2f, copied payload and derived deltas
    BYTE bFlags;                // 0x30
    BYTE abPad31[3];            // 0x31..0x33, padding, copied without interpretation
    DWORD dwFrame;             // 0x34
} NetworkInputSample;
#pragma pack(pop)
STATIC_ASSERT(sizeof(NetworkInputSample) == 0x38, NetworkInputSampleSize);

extern DWORD g_dwNetworkSampleStage, g_dwLatencyProbeFrame;
extern signed char g_abNetPaceCorrections[RACER_SLOT_COUNT];
extern BYTE g_bLinkLatencyFrames;
extern RaceStatePacket g_abNetPaceRecords[NETWORK_CLIENT_COUNT];
extern RaceStatePacket g_abNetRecvDamagePackets[RACER_SLOT_COUNT];
extern BYTE g_abFloorLog2[257];

// Keep the unused ECX parameter unnamed here: MSVC 4.0 shares this declaration
// context with NITRO.C and NETQUEUEIN.C, whose allocation depends on it.
void __fastcall HandleCopReleaseRecord(const RaceStatePacket *);
#ifdef RR_DAMAGE_PACKET
// COPSTATE.C retains this declaration boundary.
#include "DAMAGEPACKET.H"
#endif
struct Racer *__fastcall HandleRacerIdByte(const RaceStatePacket *pRecord);
int __fastcall ApplyRacerDamage(struct Racer *pEntity);
void __fastcall ProcessNetworkInput(signed char bRacer, const NetworkInputSample *pSample);
void __fastcall SyncPaceRecord(int nClient);

#endif
