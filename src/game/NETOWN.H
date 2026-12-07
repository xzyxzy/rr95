#ifndef RR_NETOWN_H
#define RR_NETOWN_H

#include "RACEWIRE.H"

enum {
    NETWORK_OWNER_TAG = 11,
    NETWORK_SESSION_TAG = 15,
    NETWORK_OWNER_REQUEST = 0,
    NETWORK_OWNER_ASSIGN = 1,
    NETWORK_SESSION_IN_WORLD = 6,
    NETWORK_SESSION_OWNERS = 7,
    NETWORK_SESSION_CHALLENGE = 8
};
#define NETWORK_COP_RACER (RACER_SLOT_COUNT - 1) // RACERFLOW.H's RACER_COP_SLOT
#define NETWORK_COP_BIT 0x8000

#pragma pack(push, 1)
// NETWORK_OWNER_TAG, a RaceStatePacket whose sender asks for, or claims, a racer.
struct OwnerPacket {
    BYTE bRacer : 4;     /* 0x00, the sender's racer slot */
    BYTE bTag : 4;       /* 0x00, high nibble */
    DWORD dwFrame;       /* 0x01 */
    BYTE bKind;          /* 0x05, NETWORK_OWNER_REQUEST or NETWORK_OWNER_ASSIGN */
    BYTE bOwnedRacer;    /* 0x06, the racer asked for or claimed */
    BYTE abUnused07[17]; /* 0x07 */
};
// NETWORK_RACER_STATUS_TAG, a RaceStatePacket saying whether a client has a racer in its world.
struct RacerStatusPacket {
    BYTE bRacer : 4;     /* 0x00, the sender's racer slot */
    BYTE bTag : 4;       /* 0x00, high nibble */
    DWORD dwFrame;       /* 0x01 */
    BYTE bSubject;       /* 0x05, the racer this is about */
    BYTE bInWorld;       /* 0x06 */
    BYTE bSenderOwned;   /* 0x07, the sender owns this computer or cop racer */
    BYTE abUnused08[16]; /* 0x08 */
};
#pragma pack(pop)

extern RaceStatePacket g_aNetIncomingOwnerRequest[RACER_SLOT_COUNT], g_aNetworkReceivedRacerStatus[RACER_SLOT_COUNT];
extern RaceStatePacket g_aSendOwnerRequest[RACER_SLOT_COUNT];
extern RaceStatePacket g_aNetIncomingOwnerAssign[RACER_SLOT_COUNT], g_aNetRacerStateOut[RACER_SLOT_COUNT];
extern RaceStatePacket g_aNetSentOwnerAssign[RACER_SLOT_COUNT];
void __fastcall HandleOwnerRequest(const struct OwnerPacket *pPacket);
void __fastcall HandleOwnerAssign(const struct OwnerPacket *pPacket);
void __fastcall HandleRacerStatusRecord(const struct RacerStatusPacket *pPacket);
void __fastcall BuildOwnerAssignPacket(int nSource, int nRacer);
void __fastcall BuildOwnerRequestPacket(int nSource, int nRacer);
void __fastcall ReassignRacerOwner(int nRacer);
int __fastcall FindClientWithRacerBit(int nBit);
char CheckAllRacersRaceReady(void);
void __fastcall SendRacerRelease(int nRacer);
void __fastcall BuildRacerReleasePacket(int nRacer);
void __fastcall MarkNetworkDirtyExtended(int nClient, BYTE bTag, BYTE bKind, BYTE bRacer);
void __fastcall MarkNetworkDirtyPerRider(BYTE bTag, BYTE bKind, BYTE bRacer);

#endif
