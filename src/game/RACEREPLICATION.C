#include <windows.h>

extern BYTE g_bRacerTableReady; // 0x0046ddd4, defined below

// SetRacerTableReady @ 0x0043c480 -- __fastcall(CL = ready flag).
// DestroyRacers clears it with ECX = 0 before releasing the racer tables.
// FUNCTION: ROADRASH 0x0043c480
void __fastcall SetRacerTableReady(BYTE bMode)
{
    g_bRacerTableReady = bMode;
}

// LocalRiderDistanceStub @ 0x0043ca90 lives further down, after the damage sender.
// Its retail 0x10-byte slot must not displace the ready-table and position helpers.

#include "RACEWIRE.H"

// RACERFLOW.H's value; including that header moves FindRacerById.
#define RACER_KIND_REMOTE (-1)

// IsRacerTableReady reads and SetRacerTableReady (above) writes this byte; retail keeps it
// directly before the two network race globals defined further down.
// GLOBAL: ROADRASH 0x0046ddd4
BYTE g_bRacerTableReady = 0;
extern BYTE g_abNetStageDirtyChallenge[NETWORK_CLIENT_COUNT];
extern BYTE g_abNetStageDirtySessionInWorld[NETWORK_CLIENT_COUNT];
extern BYTE g_abNetStageDirtyRemount[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyTraffic[NETWORK_CLIENT_COUNT];
extern BYTE g_abNetStageDirtyPace[NETWORK_CLIENT_COUNT];
extern BYTE g_abNetStageDirtyHazard[NETWORK_CLIENT_COUNT];
extern BYTE g_abNetStageDirtyDamage[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtySessionOwners[NETWORK_CLIENT_COUNT];
extern BYTE g_abNetStageDirtyOwnerAssign[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyRacerStatus[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyOwnerRequest[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyCopState[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT]; // COPDIRTY.C, followed by LIGHTDIRTY.C
extern BYTE g_abNetStageDirtyLight[NETWORK_CLIENT_COUNT];
extern BYTE g_abNetStageDirtyBikePos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyInput[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyRiderPos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];

// IsRacerTableReady @ 0x0043c490 -- __cdecl, result in AL; distinct from IsCopAnnouncementPending's byte.
// FUNCTION: ROADRASH 0x0043c490
BYTE IsRacerTableReady(void)
{
    return g_bRacerTableReady;
}

// SetNetworkDirtyFlag @ 0x0043c4a0 -- __fastcall(ECX = client, DL = tag), racer byte on stack.
// FUNCTION: ROADRASH 0x0043c4a0
void __fastcall SetNetworkDirtyFlag(int nClient, BYTE bTag, BYTE bRacer)
{
    switch (bTag) {
    case NETWORK_PACE_TAG: g_abNetStageDirtyPace[nClient] = 1; return;
    case NETWORK_BIKE_POS_TAG: g_abNetStageDirtyBikePos[nClient * RACER_SLOT_COUNT + bRacer] = 1; return;
    case NETWORK_RIDER_POS_TAG: g_abNetStageDirtyRiderPos[nClient * RACER_SLOT_COUNT + bRacer] = 1; return;
    case NETWORK_EJECTION_TAG: g_NetworkTables.abStageDirtyEjection[nClient * RACER_SLOT_COUNT + bRacer] = 1; return;
    case NETWORK_REMOUNT_TAG: g_abNetStageDirtyRemount[nClient * RACER_SLOT_COUNT + bRacer] = 1; return;
    case NETWORK_DAMAGE_TAG: g_abNetStageDirtyDamage[nClient * RACER_SLOT_COUNT + bRacer] = 1; return;
    case NETWORK_TRAFFIC_TAG: g_abNetStageDirtyTraffic[nClient] = 1; return;
    case NETWORK_LIGHT_TAG: g_abNetStageDirtyLight[nClient] = 1; return;
    case NETWORK_HAZARD_TAG: g_abNetStageDirtyHazard[nClient] = 1; return;
    case NETWORK_RACER_STATUS_TAG: g_abNetStageDirtyRacerStatus[nClient * RACER_SLOT_COUNT + bRacer] = 1; return;
    case NETWORK_COP_STATE_TAG: g_abNetStageDirtyCopState[nClient * NETWORK_CLIENT_COUNT + bRacer] = 1; return;
    case NETWORK_INPUT_TAG: g_abNetStageDirtyInput[nClient * RACER_SLOT_COUNT + bRacer] = 1;
    }
}

#include "NETOWN.H"

extern BYTE g_abNetStageDirtyOwnerAssign[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyOwnerRequest[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];

// MarkNetworkDirtyExtended @ 0x0043c5c0 -- __fastcall(ECX = client, DL = tag), kind/racer bytes on stack.
// Unsupported tag/subtype pairs do not publish a dirty byte.
// FUNCTION: ROADRASH 0x0043c5c0
void __fastcall MarkNetworkDirtyExtended(int nClient, BYTE bTag, BYTE bKind, BYTE bRacer)
{
    switch (bTag) {
    case NETWORK_OWNER_TAG:
        if (bKind == NETWORK_OWNER_REQUEST) {
            g_abNetStageDirtyOwnerRequest[nClient * RACER_SLOT_COUNT + bRacer] = 1;
            return;
        }
        if (bKind == NETWORK_OWNER_ASSIGN) {
            g_abNetStageDirtyOwnerAssign[nClient * RACER_SLOT_COUNT + bRacer] = 1;
            return;
        }
        break;
    case NETWORK_SESSION_TAG:
        if (bKind == NETWORK_SESSION_OWNERS) {
            g_abNetStageDirtySessionOwners[nClient] = 1;
            return;
        }
        if (bKind == NETWORK_SESSION_IN_WORLD) {
            g_abNetStageDirtySessionInWorld[nClient] = 1;
            return;
        }
        if (bKind == NETWORK_SESSION_CHALLENGE) {
            g_abNetStageDirtyChallenge[nClient] = 1;
        }
    }
}

// BroadcastNetworkDirty @ 0x0043c640 -- __fastcall(CL = tag, DL = racer id).
// FUNCTION: ROADRASH 0x0043c640
void __fastcall BroadcastNetworkDirty(BYTE bTag, BYTE bRacer)
{
    int nClient;

    if (g_bIsNetworkHost) {
        for (nClient = 1; nClient < GetNetworkClientCount(); ++nClient) {
            if (g_apRacers.apBikes[nClient] && IsNetworkClientRacing(g_apRacers.apBikes[nClient]->bSlot) &&
                g_apRacers.apBikes[nClient]->nRacerKind == RACER_KIND_REMOTE) {
                SetNetworkDirtyFlag(nClient, bTag, bRacer);
            }
        }
    } else {
        SetNetworkDirtyFlag(0, bTag, bRacer);
    }
}

// MarkNetworkDirtyPerRider @ 0x0043c6d0 -- __fastcall(CL = tag, DL = kind), racer byte on stack.
// A joined client marks client zero; the host walks the racing remote slots.
// FUNCTION: ROADRASH 0x0043c6d0
void __fastcall MarkNetworkDirtyPerRider(BYTE bTag, BYTE bKind, BYTE bRacer)
{
    int nClient;

    if (g_bIsNetworkHost) {
        for (nClient = 1; nClient < GetNetworkClientCount(); ++nClient) {
            if (g_apRacers.apBikes[nClient] && IsNetworkClientRacing(g_apRacers.apBikes[nClient]->bSlot) &&
                RACER_IS_REMOTE(g_apRacers.apBikes[nClient])) {
                MarkNetworkDirtyExtended(nClient, bTag, bKind, bRacer);
            }
        }
    } else {
        MarkNetworkDirtyExtended(0, bTag, bKind, bRacer);
    }
}

// FindRacerById @ 0x0043c770 -- __fastcall(ECX = signed racer id), excludes player and final regular slot.
// FUNCTION: ROADRASH 0x0043c770
struct Racer *__fastcall FindRacerById(int nRacer)
{
    int nIndex;
    int nLast;
    struct Racer **ppRacer;

    if (IsRacerTableReady()) {
        nIndex = 1;
        nLast = g_nMaxRacerCount - 1;
        if (nIndex < nLast) {
            ppRacer = g_apRacers.apBikes + 1;
            do {
                if (*ppRacer && (*ppRacer)->bSlot == nRacer) return g_apRacers.apBikes[nIndex];
                ++ppRacer;
                ++nIndex;
            } while (nIndex < nLast);
        }
        if (g_pCopRacer && nRacer == RACER_SLOT_COUNT - 1) return g_pCopRacer;
    }
    return 0;
}

// COPDIRTY.C and LIGHTDIRTY.C preserve this boundary in native common storage:
// SetNetworkDirtyFlag @ 0x0043c4e0's tag-13 stride reaches into the tag-7 flags.

// HandleRacerIdByte @ 0x0043c7d0 -- __fastcall(ECX = packet); returns the racer pointer in EAX.
// Retail is a nibble extraction followed by a tail JMP to FindRacerById.
// FUNCTION: ROADRASH 0x0043c7d0
struct Racer *__fastcall HandleRacerIdByte(const RaceStatePacket *pRecord)
{
    return FindRacerById(pRecord->bRacer);
}

#undef RACER_KIND_REMOTE
#include "RACERFLOW.H"

#include "NETPUBLISH.H"
#include "NETSTAGE.H"

STATIC_ASSERT(sizeof(struct RacerPositionPacket) == NETWORK_RECORD_SIZE, RacerPositionPacketSize);

#include "TILENODE.H"
#include "RENDERREC.H"

extern BYTE g_abNetBikeMountState[RACER_SLOT_COUNT];
void __fastcall SetWeaponHandoverPending(int nRacer, BYTE bFlag);

// SyncRacerPosition @ 0x0043c7e0 -- __fastcall(ECX = bike or rider).
// Publishes tag 1/2 into the existing 24-byte banks. The high segment-id byte is stored
// before the low 24-bit offset; pending weapon handover is consumed only after the snapshot.
// FUNCTION: ROADRASH 0x0043c7e0
void __fastcall SyncRacerPosition(struct Entity *pEntity)
{
    struct Racer *pBike;
    struct RacerPositionPacket *pPacket;
    int nKind, nAngle;
    int nTag;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        nKind = pEntity->dwKind;
        pBike = nKind == ENTITY_KIND_BIKE ? (struct Racer *)pEntity : ((struct Rider *)pEntity)->pBike;
        if (nKind == ENTITY_KIND_BIKE) pPacket = (struct RacerPositionPacket *)g_abNetSendBikePos + pBike->bSlot;
        else pPacket = (struct RacerPositionPacket *)g_abNetSendRiderPos + pBike->bSlot;
        pPacket->bRacer = (BYTE)pBike->bSlot;
        *(BYTE *)&nTag = (nKind != ENTITY_KIND_BIKE) + NETWORK_BIKE_POS_TAG;
        pPacket->bTag = *(BYTE *)&nTag;
        pPacket->dwFrame = g_dwFrameCounter;
        g_abNetBikeMountState[pBike->bSlot] = (BYTE)pBike->nMountState;
        pPacket->nPosition = pEntity->nZ;
        pPacket->nLane = pEntity->nLane;
        pPacket->nRise = pEntity->nRise;
        nAngle = pEntity->nHeading;
        pPacket->bHeading = nAngle > ANGLE_FULL_TURN - ANGLE_BYTE_STEP ? 0x7f : (BYTE)(nAngle >> ANGLE_BYTE_SHIFT);
        nAngle = pEntity->nLean;
        pPacket->bLean = nAngle > ANGLE_FULL_TURN - ANGLE_BYTE_STEP ? 0x7f : (BYTE)(nAngle >> ANGLE_BYTE_SHIFT);
        if (pBike->pTile) {
            pPacket->dwSegment = ((struct TileNode *)((struct RoadTile *)pBike->pTile)->pNode)->pSegment->nId - 1;
            pPacket->dwOffset = ((struct RoadTile *)pBike->pTile)->nNodePosition;
        } else {
            pPacket->dwSegment = ((struct TileNode *)pBike->pCourseNode)->pSegment->nId - 1;
            pPacket->dwOffset = pBike->nCourseOffset;
        }
        if (GetWeaponHandoverPending(pBike->bSlot)) {
            pPacket->bHandoverPending = 1;
            SetWeaponHandoverPending(pBike->bSlot, 0);
        } else pPacket->bHandoverPending = 0;
        BroadcastNetworkDirty(*(BYTE *)&nTag, (BYTE)pBike->bSlot);
    }
}

// GetWeaponHandoverPending @ 0x0043c970 lives between the setter and publisher below.

// The position publisher without the frame stamp or the handover bit. EA's anniversary image keeps it at
// 0x00452420, directly before its copy of SyncRacerPosition, and nothing in that image calls it. Its
// incremental link prunes nothing; retail's reference pass drops every procedure nothing calls. See
// tools/filecheck/racervariants/README.md for verification and limits.

// SyncRacerPositionBasic @ 0x00452420 (anniversary) -- __fastcall(ECX = bike or rider).
// SyncRacerPosition's own text without its frame-stamp line and its handover block: the same tag 1/2 record
// and mount state, with bytes 1..4 and 7 left alone.
void __fastcall SyncRacerPositionBasic(struct Entity *pEntity)
{
    struct Racer *pBike;
    struct RacerPositionPacket *pPacket;
    int nKind, nAngle;
    int nTag;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        nKind = pEntity->dwKind;
        pBike = nKind == ENTITY_KIND_BIKE ? (struct Racer *)pEntity : ((struct Rider *)pEntity)->pBike;
        if (nKind == ENTITY_KIND_BIKE) pPacket = (struct RacerPositionPacket *)g_abNetSendBikePos + pBike->bSlot;
        else pPacket = (struct RacerPositionPacket *)g_abNetSendRiderPos + pBike->bSlot;
        pPacket->bRacer = (BYTE)pBike->bSlot;
        *(BYTE *)&nTag = (nKind != ENTITY_KIND_BIKE) + NETWORK_BIKE_POS_TAG;
        pPacket->bTag = *(BYTE *)&nTag;
        g_abNetBikeMountState[pBike->bSlot] = (BYTE)pBike->nMountState;
        pPacket->nPosition = pEntity->nZ;
        pPacket->nLane = pEntity->nLane;
        pPacket->nRise = pEntity->nRise;
        nAngle = pEntity->nHeading;
        pPacket->bHeading = nAngle > ANGLE_FULL_TURN - ANGLE_BYTE_STEP ? 0x7f : (BYTE)(nAngle >> ANGLE_BYTE_SHIFT);
        nAngle = pEntity->nLean;
        pPacket->bLean = nAngle > ANGLE_FULL_TURN - ANGLE_BYTE_STEP ? 0x7f : (BYTE)(nAngle >> ANGLE_BYTE_SHIFT);
        if (pBike->pTile) {
            pPacket->dwSegment = ((struct TileNode *)((struct RoadTile *)pBike->pTile)->pNode)->pSegment->nId - 1;
            pPacket->dwOffset = ((struct RoadTile *)pBike->pTile)->nNodePosition;
        } else {
            pPacket->dwSegment = ((struct TileNode *)pBike->pCourseNode)->pSegment->nId - 1;
            pPacket->dwOffset = pBike->nCourseOffset;
        }
        BroadcastNetworkDirty(*(BYTE *)&nTag, (BYTE)pBike->bSlot);
    }
}

// SetWeaponHandoverPending @ 0x0043c960 -- __fastcall(ECX = racer index, DL = flag).
// FUNCTION: ROADRASH 0x0043c960
void __fastcall SetWeaponHandoverPending(int nRacer, BYTE bFlag)
{
    g_NetworkTables.abWeaponHandoverPending[nRacer] = bFlag;
}

// GetWeaponHandoverPending @ 0x0043c970 -- __fastcall(ECX = signed racer slot), result in AL.
// FUNCTION: ROADRASH 0x0043c970
BYTE __fastcall GetWeaponHandoverPending(int nRacer)
{
    return g_NetworkTables.abWeaponHandoverPending[nRacer];
}

// PublishWeaponHandover @ 0x0043c980 -- __fastcall(ECX = recipient bike, EDX = donor bike).
// The slot is selected before the pending flag is set; weapon/donor reads follow the stores and may alias them.
// FUNCTION: ROADRASH 0x0043c980
void __fastcall PublishWeaponHandover(struct Racer *pBike, struct Racer *pDonor)
{
    struct RacerPositionPacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = (struct RacerPositionPacket *)g_abNetSendBikePos + pBike->bSlot;
        SetWeaponHandoverPending(pBike->bSlot, 1);
        pPacket->bWeapon = (BYTE)(DWORD)pBike->pRider->nWeapon;
        pPacket->bDonor = (BYTE)pDonor->bSlot;
    }
}

#include "BIKEIMPACT.H"

// The 24-byte tag 5 packet: a bike's health and its rider's health cap and health, written by
// SendRacerDamage and applied by ApplyRacerDamage.
#pragma pack(push, 1)
struct RacerDamagePacket {
    BYTE bRacer : 4;      /* 0x00, low nibble */
    BYTE bTag : 4;        /* 0x00, high nibble */
    DWORD dwFrame;        /* 0x01 */
    WORD wBikeHealth;     /* 0x05, bike nBikeHealth */
    WORD wHealthCap;      /* 0x07, rider stats nHealthCap */
    WORD wHealth;         /* 0x09, rider stats nHealth */
    BYTE abUnused0B[13];  /* 0x0b..0x17 */
};
#pragma pack(pop)

// SendRacerDamage @ 0x0043c9f0 -- __fastcall(ECX = bike or rider); publishes the tag-5 record:
// the bike's health and its rider's health cap and health.
// FUNCTION: ROADRASH 0x0043c9f0
void __fastcall SendRacerDamage(struct Racer *pBike)
{
    struct RacerDamagePacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        if ((int)pBike->dwKind != 4) pBike = ((struct Rider *)pBike)->pBike;
        pPacket = (struct RacerDamagePacket *)(g_abNetSendDamage + pBike->bSlot);
        pPacket->bRacer = (BYTE)pBike->bSlot;
        pPacket->bTag = NETWORK_DAMAGE_TAG;
        pPacket->dwFrame = g_dwFrameCounter;
        pPacket->wBikeHealth = (WORD)pBike->nBikeHealth;
        pPacket->wHealthCap = (WORD)pBike->pRider->pStats->nHealthCap;
        pPacket->wHealth = (WORD)pBike->pRider->pStats->nHealth;
        BroadcastNetworkDirty(NETWORK_DAMAGE_TAG, (BYTE)pBike->bSlot);
    }
}

// LocalRiderDistanceStub @ 0x0043ca90 -- __fastcall(ECX = rider); empty in retail.
// CalculateRacerFinishDistance @ 0x00407410 calls it after storing the finish distance
// of a rider this client simulates: the player, or an opponent or the cop this client owns.
// FUNCTION: ROADRASH 0x0043ca90
void __fastcall LocalRiderDistanceStub(BYTE *pRider)
{
    (void)pRider;
}

#include "BIKECONTROL.H"

// LoadRacerPositionData @ 0x0043caa0 -- __fastcall(ECX = entity, EDX = state record).
// On the host, a weapon handover in bit zero is cleared and applied, then the weapon snapshot is published.
// FUNCTION: ROADRASH 0x0043caa0
int __fastcall LoadRacerPositionData(struct Entity *pEntity, struct RacerSpec *pState)
{
    struct Racer *pBike;
    struct RacerPositionPacket *pPacket;
    int nKind, nResult = -1;
    BYTE bCommand;
    int *pHeading;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        nKind = pEntity->dwKind;
        pBike = nKind == NETWORK_ACTOR_BIKE ? (struct Racer *)pEntity : ((struct Rider *)pEntity)->pBike;
        if (nKind == NETWORK_ACTOR_BIKE)
            pPacket = (struct RacerPositionPacket *)g_abNetRecvBikePos + pBike->bSlot;
        else
            pPacket = (struct RacerPositionPacket *)g_abNetRecvRiderPos + pBike->bSlot;
        if (pPacket->bTag == (nKind == NETWORK_ACTOR_BIKE ? 1 : 2)) {
            nResult = 0;
            pState->nSnapForward = pPacket->nPosition;
            pState->nSnapLateral = pPacket->nLane;
            pState->nSnapRise = pPacket->nRise;
            pHeading = &pEntity->nHeading;
            pHeading[0] = pPacket->bHeading * ANGLE_BYTE_STEP;
            pHeading[1] = pPacket->bLean * ANGLE_BYTE_STEP;
            pState->nSnapHeading = pEntity->nHeading;
            pState->nSnapLean = pEntity->nLean;
            pState->nSnapSegmentId = pPacket->dwSegment;
            pState->nSnapTrackPos = pPacket->dwOffset;
            if (g_bIsNetworkHost) {
                bCommand = ((BYTE *)pPacket)[7];
                if (bCommand & 1) {
                    bCommand &= 0xfe;
                    ((BYTE *)pPacket)[7] = bCommand;
                    SetChallengePair(pPacket->bRacer, (signed char)((bCommand & 14) >> 1), bCommand >> 4);
                    SendRaceChallenge();
                }
            }
        }
    }
    return nResult;
}

// ApplyRacerDamage @ 0x0043cbb0 -- __fastcall(ECX = bike or rider), 0 on tag-5 application and -1 otherwise.
// Copies the tag-5 packet's three unaligned words, the bike's health and its rider's health cap and
// health, into the bike and rider stats.
// FUNCTION: ROADRASH 0x0043cbb0
int __fastcall ApplyRacerDamage(struct Racer *pEntity)
{
    struct RacerDamagePacket *pRecord;
    int nResult;

    nResult = -1;
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        if ((int)pEntity->dwKind != NETWORK_ACTOR_BIKE) pEntity = ((struct Rider *)pEntity)->pBike;
        pRecord = (struct RacerDamagePacket *)(g_abNetRecvDamagePackets + pEntity->bSlot);
        if ((*(BYTE *)pRecord & 0xf0) == NETWORK_RECORD_DAMAGE) {
            nResult = 0;
            pEntity->nBikeHealth = pRecord->wBikeHealth;
            pEntity->pRider->pStats->nHealthCap = pRecord->wHealthCap;
            pEntity->pRider->pStats->nHealth = pRecord->wHealth;
        }
    }
    return nResult;
}

// SetRacerStartPosition @ 0x0043cc40 -- __fastcall(ECX = bike, EDX = state record); reads the queued ejection coordinates.
// FUNCTION: ROADRASH 0x0043cc40
void __fastcall SetRacerStartPosition(struct Racer *pBike, struct RacerSpec *pState)
{
    struct RiderEjectionPacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = (struct RiderEjectionPacket *)g_abNetRecvEjection + pBike->bSlot;
        pState->nSnapForward = pPacket->nPosition;
        pState->nSnapLateral = pPacket->nLane;
    }
}

// SendRiderEjection @ 0x0043cc80 -- __fastcall(ECX = bike, EDX = rider impulse), stack = bike impulse and reason.
// Both vectors must exist; their dwords are copied in Y/Z/X order before the tag-3 dirty broadcast.
// FUNCTION: ROADRASH 0x0043cc80
void __fastcall SendRiderEjection(struct Racer *pBike, const int *pRiderImpulse, const int *pBikeImpulse, int nReason)
{
    RiderEjectionPacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = (RiderEjectionPacket *)(g_abNetSendEjection + pBike->bSlot * NETWORK_EJECTION_RECORDS);
        pPacket->bTag = NETWORK_EJECTION_TAG;
        pPacket->bRacer = (BYTE)pBike->bSlot;
        pPacket->dwFrame = g_dwFrameCounter;
        pPacket->bPresent = 1;
        if (pRiderImpulse && pBikeImpulse) pPacket->bHasImpulse = 1;
        else pPacket->bHasImpulse = 0;
        if (pPacket->bHasImpulse) {
            pPacket->anRiderImpulse[1] = pRiderImpulse[1];
            pPacket->anRiderImpulse[2] = pRiderImpulse[2];
            pPacket->anRiderImpulse[0] = pRiderImpulse[0];
            pPacket->anBikeImpulse[1] = pBikeImpulse[1];
            pPacket->anBikeImpulse[2] = pBikeImpulse[2];
            pPacket->anBikeImpulse[0] = pBikeImpulse[0];
        }
        pPacket->bReason = (BYTE)nReason;
        pPacket->nPosition = pBike->nZ;
        pPacket->nLane = pBike->nLane;
        BroadcastNetworkDirty(NETWORK_EJECTION_TAG, (BYTE)pBike->bSlot);
    }
}

#include "RACERCONTROL.H"

extern CRITICAL_SECTION g_NetSendLock;
void UpdateNetworkCounters(void);

// SendRacerUpdate @ 0x0043cd50 -- __fastcall(ECX = bike); tag 4 publishes a completed remount to every recipient.
// FUNCTION: ROADRASH 0x0043cd50
void __fastcall SendRacerUpdate(struct Racer *pBike)
{
    RaceStatePacket *pPacket;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pPacket = g_abNetSendRemount + pBike->bSlot;
        pPacket->bTag = NETWORK_REMOUNT_TAG;
        pPacket->bRacer = (BYTE)pBike->bSlot;
        pPacket->dwFrame = g_dwFrameCounter;
        pPacket->abPayload[0] = 1;
        BroadcastNetworkDirty(NETWORK_REMOUNT_TAG, (BYTE)pBike->bSlot);
    }
}

// BroadcastPositionUpdates @ 0x0043cdb0 -- __cdecl; frame and race-exit publisher.
// Ownership gates select which riders can write position snapshots. The
// host stages per-client frames under its lock; the peer path stages client zero.
// UpdateNetworkCounters runs only after the lock has been released.
// FUNCTION: ROADRASH 0x0043cdb0
void BroadcastPositionUpdates(void)
{
    struct Racer *pBike;
    int nSlot, nClient;

    if (g_abNetBikeMountState[g_pPlayerRacer->bSlot]) SyncRacerPosition((struct Entity *)g_pPlayerRacer->pRider);
    for (nSlot = 1; nSlot < RACERS_BELOW_COP; ++nSlot) {
        pBike = g_apRacers.apBikes[nSlot];
        if ((!pBike->nRacerKind ||
            ((pBike->nRacerKind == 1 || (g_pCopRacer && pBike == g_pCopRacer)) &&
             g_abNetworkRacerOwner[pBike->bSlot] == g_pPlayerRacer->bSlot)) &&
            g_abNetBikeMountState[pBike->bSlot])
            SyncRacerPosition((struct Entity *)pBike->pRider);
    }
    if (IsRacerTableReady() && g_pCopRacer &&
        (!g_apRacers.apBikes[NET_STAGE_COP]->nRacerKind ||
         ((g_apRacers.apBikes[NET_STAGE_COP]->nRacerKind == 1
           || (g_pCopRacer && g_apRacers.apBikes[NET_STAGE_COP] == g_pCopRacer)) &&
          g_abNetworkRacerOwner[g_apRacers.apBikes[NET_STAGE_COP]->bSlot] == g_pPlayerRacer->bSlot)) &&
        g_abNetBikeMountState[g_apRacers.apBikes[NET_STAGE_COP]->bSlot])
        SyncRacerPosition((struct Entity *)g_apRacers.apBikes[NET_STAGE_COP]->pRider);

    if (g_bIsNetworkHost) {
        EnterCriticalSection(&g_NetSendLock);
        for (nClient = 1; nClient < GetNetworkClientCount(); ++nClient) {
            if (g_apRacers.apBikes[nClient] && IsNetworkClientRacing(g_apRacers.apBikes[nClient]->bSlot)
                && RACER_IS_REMOTE(g_apRacers.apBikes[nClient])) {
                NET_STAGE_FRAMES[nClient].bRecords = 0;
                NET_STAGE_COUNTS[nClient] = 0;
                if (g_nNetworkTransport != NETWORK_TRANSPORT_TAPI && (g_dwFrameCounter & 3) == 1)
                    ProcessNetworkQueueSlot(nClient);
                if (FlushNetworkQueue(nClient)) ProcessNetworkQueueRider(nClient);
                if (NET_STAGE_FRAMES[nClient].bRecords) FlushNetworkStageFrame(nClient);
            }
        }
        LeaveCriticalSection(&g_NetSendLock);
        UpdateNetworkCounters();
        return;
    }
    EnterCriticalSection(&g_NetSendLock);
    NET_STAGE_FRAMES[0].bRecords = 0;
    NET_STAGE_COUNTS[0] = 0;
    if (FlushNetworkQueue(0)) ProcessNetworkQueueRider(0);
    if (NET_STAGE_FRAMES[0].bRecords) FlushNetworkStageFrame(0);
    LeaveCriticalSection(&g_NetSendLock);
    UpdateNetworkCounters();
}

// FlushNetworkStageFrame @ 0x0043cff0 -- __fastcall(ECX = destination client).
// Sends a 76-byte tag-10 frame, then resets its cursor and start-bit mask even when
// the destination is no longer racing.
// FUNCTION: ROADRASH 0x0043cff0
void __fastcall FlushNetworkStageFrame(int nClient)
{
    if (!nClient || IsNetworkClientRacing(nClient)) {
        NET_STAGE_FRAMES[nClient].bTag = RACE_FORWARD_FRAME;
        SendMessageToRider(nClient, (BYTE *)&NET_STAGE_FRAMES[nClient], sizeof(NetworkStageFrame));
    }
    NET_STAGE_FRAMES[nClient].bRecords = 0;
    NET_STAGE_COUNTS[nClient] = 0;
}

// FlushNetworkQueue @ 0x0043d040 -- __fastcall(ECX = destination), result in AL.
// The priority order is pace, traffic, paired lights, then hazards. A full frame
// in TAPI mode clears all dirty queues and stops this pass, not only this client.
// FUNCTION: ROADRASH 0x0043d040
char __fastcall FlushNetworkQueue(int nClient)
{
    DWORD dwRecord;
    BYTE bBit;

    if (g_abNetStageDirtyPace[nClient]) {
        dwRecord = NET_STAGE_COUNTS[nClient];
        NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetPaceRecords[nClient];
        NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
        NET_STAGE_COUNTS[nClient] = ++dwRecord;
        g_abNetStageDirtyPace[nClient] = 0;
        if (dwRecord == NET_STAGE_RECORDS) {
            FlushNetworkStageFrame(nClient);
            if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
        }
    }
    if (g_abNetStageDirtyTraffic[nClient]) {
        dwRecord = NET_STAGE_COUNTS[nClient];
        NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetTrafficRecords[nClient];
        g_abNetStageDirtyTraffic[nClient] = 0;
        g_dwNetTrafficPending = 0;
        bBit = 1 << dwRecord;
        NET_STAGE_COUNTS[nClient] = ++dwRecord;
        NET_STAGE_FRAMES[nClient].bRecords |= bBit;
        if (dwRecord == NET_STAGE_RECORDS) {
            FlushNetworkStageFrame(nClient);
            if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
        }
    }
    if (g_abNetStageDirtyLight[nClient]) {
        dwRecord = NET_STAGE_COUNTS[nClient];
        NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetLightRecords[nClient];
        g_abNetStageDirtyLight[nClient] = 0;
        bBit = 1 << dwRecord;
        NET_STAGE_COUNTS[nClient] = ++dwRecord;
        NET_STAGE_FRAMES[nClient].bRecords |= bBit;
        if (dwRecord == NET_STAGE_RECORDS) {
            FlushNetworkStageFrame(nClient);
            if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
        }
    }
    if (g_abNetStageDirtyHazard[nClient]) {
        dwRecord = NET_STAGE_COUNTS[nClient];
        NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetHazardRecords[nClient];
        g_abNetStageDirtyHazard[nClient] = 0;
        bBit = 1 << dwRecord;
        NET_STAGE_COUNTS[nClient] = ++dwRecord;
        NET_STAGE_FRAMES[nClient].bRecords |= bBit;
        if (dwRecord == NET_STAGE_RECORDS) {
            FlushNetworkStageFrame(nClient);
            if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
        }
    }
    FlushRacerNetworkData(nClient);
    return 1;
}

extern BYTE g_abNetRelayDirtyOwnerAssign[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyStateUpdate[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern BYTE g_abNetRelayDirtyCopState[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern BYTE g_abNetQueueDirtyTraffic[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern BYTE g_abNetRelayDirtyRiderPos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyUnusedTable[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetRelayDirtyRemountFlags[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyTransitions[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern BYTE g_abNetRelayDirtyEjection[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetRelayDirtyRacerStatus[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetRelayDirtyUnusedFlags[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetRelayDirtyDamage[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetQueueDirtyHazards[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern BYTE g_abNetRelayDirtyInput[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];

extern BYTE g_abNetStageDirtyRemount[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT], g_abNetStageDirtyTraffic[NETWORK_CLIENT_COUNT];
extern BYTE g_abNetStageDirtyDamage[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT], g_abNetStageDirtySessionOwners[NETWORK_CLIENT_COUNT];
extern BYTE g_abNetStageDirtyOwnerAssign[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT], g_abNetStageDirtyRacerStatus[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyOwnerRequest[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT], g_abNetStageDirtyCopState[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern BYTE g_abNetStageDirtyLight[NETWORK_CLIENT_COUNT], g_abNetStageDirtyBikePos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyInput[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT], g_abNetStageDirtyRiderPos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];

// ClearNetworkBuffers @ 0x0043d280 -- no arguments, declared __cdecl.
// Called from ResetNetworkGlobals, and by the staging and relay senders when a full TAPI frame ends
// their pass; clears every dirty-flag table that SetNetworkDirtyFlag and MarkNetworkBufferDirty write,
// plus the per-client queues beside them.
// FUNCTION: ROADRASH 0x0043d280
void ClearNetworkBuffers(void)
{
    memset(g_abNetStageDirtyBikePos, 0, sizeof(g_abNetStageDirtyBikePos));
    memset(g_abNetStageDirtyRiderPos, 0, sizeof(g_abNetStageDirtyRiderPos));
    memset(g_NetworkTables.abStageDirtyEjection, 0, sizeof(g_NetworkTables.abStageDirtyEjection));
    memset(g_abNetStageDirtyRemount, 0, sizeof(g_abNetStageDirtyRemount));
    memset(g_abNetStageDirtyDamage, 0, sizeof(g_abNetStageDirtyDamage));
    memset(g_abNetStageDirtyTraffic, 0, sizeof(g_abNetStageDirtyTraffic));
    memset(g_abNetStageDirtyLight, 0, sizeof(g_abNetStageDirtyLight));
    memset(g_abNetStageDirtyHazard, 0, sizeof(g_abNetStageDirtyHazard));
    memset(g_abNetQueueDirtyTraffic, 0, sizeof(g_abNetQueueDirtyTraffic));
    memset(g_NetworkTables.abQueueDirtyLight, 0, sizeof(g_NetworkTables.abQueueDirtyLight));
    memset(g_abNetQueueDirtyHazards, 0, sizeof(g_abNetQueueDirtyHazards));
    memset(g_abNetStageDirtyPace, 0, sizeof(g_abNetStageDirtyPace));
    memset(g_abNetStageDirtyInput, 0, sizeof(g_abNetStageDirtyInput));
    memset(g_abNetStageDirtyUnusedTable, 0, sizeof(g_abNetStageDirtyUnusedTable));
    memset(g_abNetStageDirtyRacerStatus, 0, sizeof(g_abNetStageDirtyRacerStatus));
    memset(g_abNetStageDirtyOwnerRequest, 0, sizeof(g_abNetStageDirtyOwnerRequest));
    memset(g_abNetStageDirtyOwnerAssign, 0, sizeof(g_abNetStageDirtyOwnerAssign));
    memset(g_abNetStageDirtyStateUpdate, 0, sizeof(g_abNetStageDirtyStateUpdate));
    memset(g_abNetStageDirtyTransitions, 0, sizeof(g_abNetStageDirtyTransitions));
    memset(g_abNetStageDirtyCopState, 0, sizeof(g_abNetStageDirtyCopState));
    memset(g_abNetStageDirtySessionOwners, 0, sizeof(g_abNetStageDirtySessionOwners));
    memset(g_abNetStageDirtySessionInWorld, 0, sizeof(g_abNetStageDirtySessionInWorld));
    memset(g_abNetStageDirtyChallenge, 0, sizeof(g_abNetStageDirtyChallenge));
    memset(g_NetworkTables.abRelayDirtyBikePos, 0, sizeof(g_NetworkTables.abRelayDirtyBikePos));
    memset(g_abNetRelayDirtyRiderPos, 0, sizeof(g_abNetRelayDirtyRiderPos));
    memset(g_abNetRelayDirtyEjection, 0, sizeof(g_abNetRelayDirtyEjection));
    memset(g_abNetRelayDirtyRemountFlags, 0, sizeof(g_abNetRelayDirtyRemountFlags));
    memset(g_abNetRelayDirtyDamage, 0, sizeof(g_abNetRelayDirtyDamage));
    memset(g_abNetRelayDirtyUnusedFlags, 0, sizeof(g_abNetRelayDirtyUnusedFlags));
    memset(g_abNetRelayDirtyRacerStatus, 0, sizeof(g_abNetRelayDirtyRacerStatus));
    memset(g_abNetRelayDirtyOwnerAssign, 0, sizeof(g_abNetRelayDirtyOwnerAssign));
    memset(g_abNetRelayDirtyCopState, 0, sizeof(g_abNetRelayDirtyCopState));
    memset(g_abNetRelayDirtyInput, 0, sizeof(g_abNetRelayDirtyInput));
}

// FlushRacerNetworkData @ 0x0043d430 -- __fastcall(ECX = destination), result in AL.
// Each of eight source slots has three 24-byte queues. TAPI's first full frame
// clears the remaining dirty records; other transports continue through all slots.
// FUNCTION: ROADRASH 0x0043d430
char __fastcall FlushRacerNetworkData(int nClient)
{
    int nSource = 0;
    DWORD dwRecord;
    BYTE bBit;

    do {
        if (g_abNetQueueDirtyTraffic[nClient * NETWORK_CLIENT_COUNT + nSource]) {
            dwRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetQueueTrafficSnapshots[nClient * NETWORK_CLIENT_COUNT + nSource];
            g_abNetQueueDirtyTraffic[nClient * NETWORK_CLIENT_COUNT + nSource] = 0;
            bBit = 1 << dwRecord;
            NET_STAGE_COUNTS[nClient] = ++dwRecord;
            NET_STAGE_FRAMES[nClient].bRecords |= bBit;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
        if (g_NetworkTables.abQueueDirtyLight[nClient * NETWORK_CLIENT_COUNT + nSource]) {
            dwRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetQueueLight[nClient * NETWORK_CLIENT_COUNT + nSource];
            g_NetworkTables.abQueueDirtyLight[nClient * NETWORK_CLIENT_COUNT + nSource] = 0;
            bBit = 1 << dwRecord;
            NET_STAGE_FRAMES[nClient].bRecords |= bBit;
            NET_STAGE_COUNTS[nClient] = ++dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
        if (g_abNetQueueDirtyHazards[nClient * NETWORK_CLIENT_COUNT + nSource]) {
            dwRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetQueueHazard[nClient * NETWORK_CLIENT_COUNT + nSource];
            g_abNetQueueDirtyHazards[nClient * NETWORK_CLIENT_COUNT + nSource] = 0;
            bBit = 1 << dwRecord;
            NET_STAGE_FRAMES[nClient].bRecords |= bBit;
            NET_STAGE_COUNTS[nClient] = ++dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
        ++nSource;
    } while (nSource < NETWORK_CLIENT_COUNT);
    return 1;
}

extern BYTE g_abNetStageDirtyOwnerAssign[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyRacerStatus[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyOwnerRequest[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];

// ProcessNetworkQueueSlot @ 0x0043d610 -- __fastcall(ECX = destination), zero in AL on TAPI exits.
// Only the host publishes ownership, in-world and weapon snapshots. Retail sets AL
// only where TAPI clears the queues and leaves it unset on the other exits, which
// BroadcastPositionUpdates ignores.
// FUNCTION: ROADRASH 0x0043d610
char __fastcall ProcessNetworkQueueSlot(int nClient)
{
    DWORD nRecord;
    BYTE bBit;

    if (IsRacerTableReady() && g_bIsNetworkHost) {
        SendRacerOwnerSnapshot();
        SendInWorldMaskSnapshot();
        if (!(g_dwFrameCounter & 63)) SendRaceChallenge();
        if (g_abNetStageDirtySessionOwners[nClient]) {
            nRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[nRecord] = g_abNetSessionOwnerBuffer;
            NET_STAGE_FRAMES[nClient].bRecords |= 1 << nRecord;
            NET_STAGE_COUNTS[nClient] = ++nRecord;
            g_abNetStageDirtySessionOwners[nClient] = 0;
            if (nRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
        if (g_abNetStageDirtySessionInWorld[nClient]) {
            nRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[nRecord] = g_abNetSessionInWorldBuf;
            g_abNetStageDirtySessionInWorld[nClient] = 0;
            bBit = 1 << nRecord;
            NET_STAGE_COUNTS[nClient] = ++nRecord;
            NET_STAGE_FRAMES[nClient].bRecords |= bBit;
            if (nRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
        if (g_abNetStageDirtyChallenge[nClient]) {
            nRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[nRecord] = g_abChallengeRecord;
            g_abNetStageDirtyChallenge[nClient] = 0;
            bBit = 1 << nRecord;
            NET_STAGE_COUNTS[nClient] = ++nRecord;
            NET_STAGE_FRAMES[nClient].bRecords |= bBit;
            if (nRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
    }
}

// Keep this named declaration at the old definition boundary. It preserves
// VC4's compiled FlushRacerQueueByIndex @ 0x0043e0e0 body after the reorder.

#include "RACESYNC.H"

extern BYTE g_abNetStageDirtyRemount[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT], g_abNetStageDirtyDamage[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyTransitions[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT], g_abNetStageDirtyCopState[NETWORK_CLIENT_COUNT * NETWORK_CLIENT_COUNT];
extern BYTE g_abNetStageDirtyBikePos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT], g_abNetStageDirtyInput[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];
extern BYTE g_abNetStageDirtyRiderPos[NETWORK_CLIENT_COUNT * RACER_SLOT_COUNT];

extern RaceSyncPacket g_aRaceSyncStateOutBuf[NETWORK_CLIENT_COUNT], g_aRaceSyncOutList[NETWORK_CLIENT_COUNT];

// ProcessNetworkQueueRider @ 0x0043d7d0 -- __fastcall(ECX = destination), result in AL.
// Ejection records occupy two record slots but set only their start bit. When
// TAPI has just one slot left, defer only that pair and continue with single-slot
// records. Other transports send the partial frame before copying the pair.
// FUNCTION: ROADRASH 0x0043d7d0
char __fastcall ProcessNetworkQueueRider(int nClient)
{
    int nRacer, nSlot, nIndex;
    signed char *pBikeSlot;
    DWORD dwRecord;

    if (g_pCopRacer) {
        if (g_NetworkTables.abStageDirtyEjection[nClient * RACER_SLOT_COUNT + NET_STAGE_COP]) {
            if (NET_STAGE_COUNTS[nClient] >= NETWORK_EJECTION_RECORDS) {
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) goto racers;
                FlushNetworkStageFrame(nClient);
            }
            dwRecord = NET_STAGE_COUNTS[nClient];
            memcpy(&NET_STAGE_FRAMES[nClient].aRecords[dwRecord],
                   g_abNetSendEjection + NET_STAGE_COP * NETWORK_EJECTION_RECORDS,
                   NETWORK_EJECTION_RECORDS * sizeof(RaceStatePacket));
            g_NetworkTables.abStageDirtyEjection[nClient * RACER_SLOT_COUNT + NET_STAGE_COP] = 0;
            NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
            NET_STAGE_COUNTS[nClient] = dwRecord += NETWORK_EJECTION_RECORDS;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
    }
racers:
    for (nSlot = 0; nSlot < RACERS_BELOW_COP; ++nSlot) {
        if (g_NetworkTables.abStageDirtyEjection[nClient * RACER_SLOT_COUNT + nSlot]) {
            if (NET_STAGE_COUNTS[nClient] >= NETWORK_EJECTION_RECORDS) {
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) goto singles;
                FlushNetworkStageFrame(nClient);
            }
            dwRecord = NET_STAGE_COUNTS[nClient];
            memcpy(&NET_STAGE_FRAMES[nClient].aRecords[dwRecord],
                   g_abNetSendEjection + nSlot * NETWORK_EJECTION_RECORDS,
                   NETWORK_EJECTION_RECORDS * sizeof(RaceStatePacket));
            g_NetworkTables.abStageDirtyEjection[nClient * RACER_SLOT_COUNT + nSlot] = 0;
            NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
            NET_STAGE_COUNTS[nClient] = dwRecord += NETWORK_EJECTION_RECORDS;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
singles:
        if (g_abNetStageDirtyInput[nClient * RACER_SLOT_COUNT + nSlot]) {
            dwRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetSendInputRecords[nSlot];
            g_abNetStageDirtyInput[nClient * RACER_SLOT_COUNT + nSlot] = 0;
            NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
            NET_STAGE_COUNTS[nClient] = ++dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
        if (g_abNetStageDirtyDamage[nClient * RACER_SLOT_COUNT + nSlot]) {
            dwRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetSendDamage[nSlot];
            g_abNetStageDirtyDamage[nClient * RACER_SLOT_COUNT + nSlot] = 0;
            NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
            NET_STAGE_COUNTS[nClient] = ++dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
        if (g_abNetStageDirtyRiderPos[nClient * RACER_SLOT_COUNT + nSlot]) {
            dwRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetSendRiderPos[nSlot];
            g_abNetStageDirtyRiderPos[nClient * RACER_SLOT_COUNT + nSlot] = 0;
            NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
            NET_STAGE_COUNTS[nClient] = ++dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
        if (g_abNetStageDirtyRemount[nClient * RACER_SLOT_COUNT + nSlot]) {
            dwRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetSendRemount[nSlot];
            g_abNetStageDirtyRemount[nClient * RACER_SLOT_COUNT + nSlot] = 0;
            NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
            NET_STAGE_COUNTS[nClient] = ++dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
        if (g_abNetStageDirtyBikePos[nClient * RACER_SLOT_COUNT + nSlot]) {
            dwRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetSendBikePos[nSlot];
            g_abNetStageDirtyBikePos[nClient * RACER_SLOT_COUNT + nSlot] = 0;
            NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
            NET_STAGE_COUNTS[nClient] = ++dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
    }
    if (IsRacerTableReady() && g_pCopRacer) {
        if (g_abNetStageDirtyRiderPos[nClient * RACER_SLOT_COUNT + NET_STAGE_COP]) {
            dwRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetSendRiderPos[NET_STAGE_COP];
            g_abNetStageDirtyRiderPos[nClient * RACER_SLOT_COUNT + NET_STAGE_COP] = 0;
            NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
            NET_STAGE_COUNTS[nClient] = ++dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
        if (g_abNetStageDirtyBikePos[nClient * RACER_SLOT_COUNT + NET_STAGE_COP]) {
            dwRecord = NET_STAGE_COUNTS[nClient];
            NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetSendBikePos[NET_STAGE_COP];
            g_abNetStageDirtyBikePos[nClient * RACER_SLOT_COUNT + NET_STAGE_COP] = 0;
            NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
            NET_STAGE_COUNTS[nClient] = ++dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStageFrame(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
            }
        }
    }
    for (nIndex = 0; nIndex < RACERS_BELOW_COP; ++nIndex) FlushRacerQueueByIndex(nClient, nIndex);
    if (IsRacerTableReady()) FlushRacerQueueByIndex(nClient, NET_STAGE_COP);
    if (IsRacerTableReady()) {
        for (nSlot = 0; nSlot < GetNetworkClientCount(); ++nSlot) {
            pBikeSlot = &g_apRacers.apBikes[nSlot]->bSlot;
            nRacer = *pBikeSlot;
            if (g_abNetStageDirtyStateUpdate[nClient * NETWORK_CLIENT_COUNT + nRacer]) {
                dwRecord = NET_STAGE_COUNTS[nClient];
                memcpy(&NET_STAGE_FRAMES[nClient].aRecords[dwRecord],
                       &g_aRaceSyncStateOutBuf[nRacer], sizeof(RaceSyncPacket));
                g_abNetStageDirtyStateUpdate[nClient * NETWORK_CLIENT_COUNT + *pBikeSlot] = 0;
                NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
                NET_STAGE_COUNTS[nClient] = ++dwRecord;
                if (dwRecord == NET_STAGE_RECORDS) {
                    FlushNetworkStageFrame(nClient);
                    if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
                }
            }
            pBikeSlot = &g_apRacers.apBikes[nSlot]->bSlot;
            nRacer = *pBikeSlot;
            if (g_abNetStageDirtyTransitions[nClient * NETWORK_CLIENT_COUNT + nRacer]) {
                dwRecord = NET_STAGE_COUNTS[nClient];
                memcpy(&NET_STAGE_FRAMES[nClient].aRecords[dwRecord],
                       &g_aRaceSyncOutList[nRacer], sizeof(RaceSyncPacket));
                g_abNetStageDirtyTransitions[nClient * NETWORK_CLIENT_COUNT + *pBikeSlot] = 0;
                NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
                NET_STAGE_COUNTS[nClient] = ++dwRecord;
                if (dwRecord == NET_STAGE_RECORDS) {
                    FlushNetworkStageFrame(nClient);
                    if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
                }
            }
            pBikeSlot = &g_apRacers.apBikes[nSlot]->bSlot;
            nRacer = *pBikeSlot;
            if (g_abNetStageDirtyCopState[nClient * NETWORK_CLIENT_COUNT + nRacer]) {
                dwRecord = NET_STAGE_COUNTS[nClient];
                NET_STAGE_FRAMES[nClient].aRecords[dwRecord] = g_abNetSendCopStateBuf[nRacer];
                g_abNetStageDirtyCopState[nClient * NETWORK_CLIENT_COUNT + *pBikeSlot] = 0;
                NET_STAGE_FRAMES[nClient].bRecords |= 1 << dwRecord;
                NET_STAGE_COUNTS[nClient] = ++dwRecord;
                if (dwRecord == NET_STAGE_RECORDS) {
                    FlushNetworkStageFrame(nClient);
                    if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
                }
            }
        }
    }
    return 1;
}

// FlushRacerQueueByIndex @ 0x0043e0e0 -- __fastcall(ECX = destination, EDX = roster slot).
// Slot 15 directly identifies the cop; other slots map through the bike's signed
// racer byte. All paths return zero, including successful queue emission.
// FUNCTION: ROADRASH 0x0043e0e0
int __fastcall FlushRacerQueueByIndex(int nClient, int nSlot)
{
    int nRacer;
    int nFlag;
    DWORD nRecord;

    nRacer = nSlot == NET_STAGE_COP ? NET_STAGE_COP : g_apRacers.apBikes[nSlot]->bSlot;
    nFlag = nClient * RACER_SLOT_COUNT + nRacer;
    if (g_abNetStageDirtyRacerStatus[nFlag]) {
        nRecord = NET_STAGE_COUNTS[nClient];
        NET_STAGE_FRAMES[nClient].aRecords[nRecord] = g_aNetRacerStateOut[nRacer];
        g_abNetStageDirtyRacerStatus[nFlag] = 0;
        NET_STAGE_FRAMES[nClient].bRecords |= 1 << nRecord;
        NET_STAGE_COUNTS[nClient] = ++nRecord;
        if (nRecord == NET_STAGE_RECORDS) {
            FlushNetworkStageFrame(nClient);
            if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
        }
    }
    if (g_abNetStageDirtyOwnerRequest[nFlag]) {
        nRecord = NET_STAGE_COUNTS[nClient];
        NET_STAGE_FRAMES[nClient].aRecords[nRecord] = g_aSendOwnerRequest[nRacer];
        g_abNetStageDirtyOwnerRequest[nFlag] = 0;
        NET_STAGE_FRAMES[nClient].bRecords |= 1 << nRecord;
        NET_STAGE_COUNTS[nClient] = ++nRecord;
        if (nRecord == NET_STAGE_RECORDS) {
            FlushNetworkStageFrame(nClient);
            if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
        }
    }
    if (g_abNetStageDirtyOwnerAssign[nFlag]) {
        nRecord = NET_STAGE_COUNTS[nClient];
        NET_STAGE_FRAMES[nClient].aRecords[nRecord] = g_aNetSentOwnerAssign[nRacer];
        g_abNetStageDirtyOwnerAssign[nFlag] = 0;
        NET_STAGE_FRAMES[nClient].bRecords |= 1 << nRecord;
        NET_STAGE_COUNTS[nClient] = ++nRecord;
        if (nRecord == NET_STAGE_RECORDS) {
            FlushNetworkStageFrame(nClient);
            if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) { ClearNetworkBuffers(); return 0; }
        }
    }
    return 0;
}

#include "NEARBYNET.H"

#include "ACTORPACK.H"

STATIC_ASSERT(sizeof(struct TrafficReplicationPacket) == NETWORK_RECORD_SIZE, TrafficReplicationPacketSize);
STATIC_ASSERT(sizeof(struct LightReplicationPacket) == NETWORK_RECORD_SIZE, LightReplicationPacketSize);
STATIC_ASSERT(sizeof(struct HazardReplicationPacket) == NETWORK_RECORD_SIZE, HazardReplicationPacketSize);
#define TRAFFIC_PACKETS ((struct TrafficReplicationPacket *)g_abNetTrafficRecords)
#define LIGHT_PACKETS ((struct LightReplicationPacket *)g_abNetLightRecords)
#define HAZARD_PACKETS ((struct HazardReplicationPacket *)g_abNetHazardRecords)

// SendTrafficSnapshot @ 0x0043e320 -- __fastcall(ECX = traffic entity, EDX = recipient bike).
// Emits a tag-6 traffic snapshot. The shared
// pending flag admits one snapshot until FlushNetworkQueue consumes that record.
// FUNCTION: ROADRASH 0x0043e320
int __fastcall SendTrafficSnapshot(struct TrafficVehicle *pEntity, struct Racer *pRacer)
{
    int nClient;

    nClient = g_bIsNetworkHost ? pRacer->bSlot : 0;
    if (g_dwNetTrafficPending) return 1;
    g_dwNetTrafficPending = 1;
    TRAFFIC_PACKETS[nClient].bTag = NETWORK_TRAFFIC_TAG;
    TRAFFIC_PACKETS[nClient].bRacer = (BYTE)pRacer->bSlot;
    TRAFFIC_PACKETS[nClient].dwFrame = g_dwFrameCounter;
    TRAFFIC_PACKETS[nClient].nPosition = pEntity->nZ;
    TRAFFIC_PACKETS[nClient].bLane = pEntity->bLane;
    TRAFFIC_PACKETS[nClient].nLane = pEntity->nLane;
    TRAFFIC_PACKETS[nClient].bArtType = pEntity->bArtType;
    TRAFFIC_PACKETS[nClient].bDirection = *(BYTE *)&pEntity->dwDirection;
    TRAFFIC_PACKETS[nClient].nNetId = pEntity->nNetId;
    if (pEntity->pLight) TRAFFIC_PACKETS[nClient].nLightId = pEntity->pLight->wId;
    else TRAFFIC_PACKETS[nClient].nLightId = -1;
    if (pEntity->dwDirection & 1) TRAFFIC_PACKETS[nClient].nVelocity = (short)pEntity->nVelLateral;
    else TRAFFIC_PACKETS[nClient].nVelocity = (short)pEntity->nVelForward;
    SetNetworkDirtyFlag(nClient, NETWORK_TRAFFIC_TAG, 0);
    return 0;
}

// SendTrafficLightSnapshot @ 0x0043e430 -- __fastcall(ECX = second light, DX = first light id),
// first phase byte and recipient bike on stack, RET 8. Tag 7 pairs two traffic lights;
// bytes 18..23 are deliberately retained rather than zeroing the whole packet.
// FUNCTION: ROADRASH 0x0043e430
void __fastcall SendTrafficLightSnapshot(struct TrafficLight *pEntity, short nFirstId, char bFirstPhase, struct Racer *pRacer)
{
    int nClient;

    if (g_bIsNetworkHost) nClient = pRacer->bSlot;
    else nClient = 0;
    LIGHT_PACKETS[nClient].bTag = NETWORK_LIGHT_TAG;
    LIGHT_PACKETS[nClient].bRacer = (BYTE)pRacer->bSlot;
    LIGHT_PACKETS[nClient].dwFrame = g_dwFrameCounter;
    LIGHT_PACKETS[nClient].wId = pEntity->wId;
    LIGHT_PACKETS[nClient].wFirstId = nFirstId;
    LIGHT_PACKETS[nClient].bPhase = (BYTE)pEntity->nPhase;
    LIGHT_PACKETS[nClient].nPhaseTime = pEntity->nPhaseTime;
    LIGHT_PACKETS[nClient].bFirstPhase = bFirstPhase;
    LIGHT_PACKETS[nClient].nSetElapsed = pEntity->pSet->nElapsed;
    SetNetworkDirtyFlag(nClient, NETWORK_LIGHT_TAG, 0);
}

// SendHazardSnapshot @ 0x0043e500 -- __fastcall(ECX = hazard actor, EDX = recipient bike).
// Tag 8 carries a hazard actor snapshot. The direction and id word is a 4/12-bit
// pair; the kind and state byte is a 4/4-bit pair. Both truncate exactly as the retail stores do.
// FUNCTION: ROADRASH 0x0043e500
void __fastcall SendHazardSnapshot(struct HazardActor *pEntity, struct Racer *pRacer)
{
    int nClient;

    nClient = g_bIsNetworkHost ? pRacer->bSlot : 0;
    HAZARD_PACKETS[nClient].bTag = NETWORK_HAZARD_TAG;
    HAZARD_PACKETS[nClient].bRacer = (BYTE)pRacer->bSlot;
    HAZARD_PACKETS[nClient].dwFrame = g_dwFrameCounter;
    HAZARD_PACKETS[nClient].nPosition = pEntity->nZ;
    HAZARD_PACKETS[nClient].nLane = pEntity->nLane;
    HAZARD_PACKETS[nClient].nSpeed = (short)pEntity->nSpeed;
    HAZARD_PACKETS[nClient].wDirection = (WORD)pEntity->nDirection;
    HAZARD_PACKETS[nClient].bKind = (BYTE)pEntity->nKind;
    HAZARD_PACKETS[nClient].bState = (BYTE)pEntity->nState;
    HAZARD_PACKETS[nClient].nTriggerZ = pEntity->nTriggerZ;
    HAZARD_PACKETS[nClient].wId = pEntity->wId;
    SetNetworkDirtyFlag(nClient, NETWORK_HAZARD_TAG, 0);
}


#define NETWORK_SAMPLES ((NetworkInputSample *)g_NetworkTables.abInputHistory)

// Retail inlines this assembly at each extrapolation product: (value * scale) >> 8 through a 64-bit product.
#pragma warning(disable:4035)
__inline int MulShift8(int nValue, int nScale)
{
    __asm {
        mov eax, nValue
        imul nScale
        shrd eax, edx, 8
    }
}

#pragma warning(default:4035)

// PredictRemoteRacerState @ 0x0043e610 -- __fastcall(CL = signed racer index, EDX = frame), returns shared six-dword scratch.
// Each MulShift8 by (gap << 8) keeps the low 32 bits of value * (gap << 8 >> 8), a 32-bit multiply.
// FUNCTION: ROADRASH 0x0043e610
int *__fastcall PredictRemoteRacerState(signed char bRacer, int nFrame)
{
    struct Racer *pBike;
    extern int g_anPredictedRacerState[6];
    int nForwardAccel, nLateralAccel, nMin, nLateralSpeed, nLinear, nVerticalSpeed, nGap, nForward, nLowLimit;
    int nIndex, nMax, nCurve, nLimit, nHeight;
    BYTE bDelta;

    nGap = nFrame - NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + 2].dwFrame;
    bDelta = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + 2].bFlags;
    if (bDelta & NETWORK_SAMPLE_SECOND_DELTA) {
        pBike = g_apRacers.apBikes[bRacer];
        nMax = pBike->nThrottleMax >> 16;
        nMin = pBike->nBrakeMax >> 16;
        nLimit = (int)((DWORD)pBike->nLeanLimit & 0xffff00ff) >> 8;
        nForwardAccel = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + 2].anValues[9];
        nLowLimit = -nLimit;
        if (nMin <= nForwardAccel) {
            if (nMax >= nForwardAccel) nMax = nForwardAccel;
        } else nMax = nMin;
        nLateralAccel = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + 2].anValues[8];
        nLateralAccel = nLowLimit > nLateralAccel ? nLowLimit : nLimit < nLateralAccel ? nLimit : nLateralAccel;
        nForward = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + 2].anValues[5];
        if (nForward <= 0) nForward = 0;
        nMax = (nMax * nGap * nGap >> 1) + nForward * nGap + NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + 2].anValues[1];
        g_anPredictedRacerState[3] = nForward * 256;
        g_anPredictedRacerState[2] = nMax;
        nGap <<= 8;
        nCurve = MulShift8(nLateralAccel, nGap);
        nLateralSpeed = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + 2].anValues[4];
        nLinear = MulShift8(nLateralSpeed, nGap);
        nCurve = MulShift8(nCurve, nGap);
        g_anPredictedRacerState[4] = nLateralSpeed;
        g_anPredictedRacerState[0] = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + 2].anValues[0] + (nCurve >> 1) + nLinear;
        nVerticalSpeed = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + 2].anValues[7];
        nHeight = MulShift8(nVerticalSpeed, nGap);
        g_anPredictedRacerState[5] = nVerticalSpeed;
        g_anPredictedRacerState[1] = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + 2].anValues[3] + nHeight;
        if (g_anPredictedRacerState[1] < 0) {
            g_anPredictedRacerState[1] = 0;
            g_anPredictedRacerState[5] = 0;
        }
        return g_anPredictedRacerState;
    }

    nIndex = 2;
    while (!(NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + nIndex].bFlags & NETWORK_SAMPLE_PRESENT)) {
        if (!nIndex--) return 0;
    }
    g_anPredictedRacerState[0] = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + nIndex].anValues[0];
    g_anPredictedRacerState[1] = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + nIndex].anValues[3];
    g_anPredictedRacerState[2] = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + nIndex].anValues[1];
    bDelta = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + nIndex].bFlags & NETWORK_SAMPLE_FIRST_DELTA;
    g_anPredictedRacerState[3] = bDelta ? NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + nIndex].anValues[5] * 256 : 0;
    g_anPredictedRacerState[4] = bDelta ? NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + nIndex].anValues[4] : 0;
    if (bDelta) {
        g_anPredictedRacerState[5] = NETWORK_SAMPLES[bRacer * NETWORK_INPUT_HISTORY + nIndex].anValues[7];
        return g_anPredictedRacerState;
    }
    g_anPredictedRacerState[5] = 0;
    return g_anPredictedRacerState;
}

#include "TRAFFICBUILD.H"

// CAMSCROLL.C's fork message and the two kinds it is sent with.
#define FORK_MESSAGE 11
#define RACER_FORK_KIND 2
#define FORK_MESSAGE_KIND 3

// NETSTAGE.H's records per frame and RACERFLOW.H's remote racer kind; either header moves HandleGameplayFrame.
#define NET_STAGE_RECORDS 3
#define RACER_KIND_REMOTE (-1)

extern RaceStatePacket g_aNetRecvFork[RACER_SLOT_COUNT];
extern RaceStatePacket g_aNetRecvRaceCommand[RACER_SLOT_COUNT];
extern RaceStatePacket g_aNetSendFork[RACER_SLOT_COUNT];
extern RaceStatePacket g_aNetSendRaceCommand[RACER_SLOT_COUNT];

extern BYTE g_abLocalPlayer[32];

struct ForkMessage;
char __fastcall ProcessRaceCommand(struct ForkMessage *pCommand, struct Racer *pRacer);

// HandleRaceCommands @ 0x0043e840 -- __fastcall(ECX = fork message); its kind picks a fork choice (2) or command (3).
// FUNCTION: ROADRASH 0x0043e840
void __fastcall HandleRaceCommands(const RaceStatePacket *pMessage)
{
    RaceStatePacket *pRecord;
    RaceStatePacket *pRelay;

    if (!IsRacerTableReady()) return;
    if (!IsNetworkClientRacing(g_abLocalPlayer[PLAYER_CLIENT])) return;
    if (pMessage->abPayload[0] == RACER_FORK_KIND) {
        pRecord = &g_aNetRecvFork[pMessage->bRacer];
        *pRecord = *pMessage;
        if (g_bIsNetworkHost) {
            pRelay = &g_aNetSendFork[pRecord->bRacer];
            *pRelay = *pRecord;
            BroadcastNetworkMessage(pRecord->bRacer, FORK_MESSAGE, pRelay, sizeof(RaceStatePacket));
        }
    } else if (pMessage->abPayload[0] == FORK_MESSAGE_KIND) {
        pRecord = &g_aNetRecvRaceCommand[pMessage->bRacer];
        *pRecord = *pMessage;
        if (g_bIsNetworkHost) {
            pRelay = &g_aNetSendRaceCommand[pRecord->bRacer];
            *pRelay = *pRecord;
            BroadcastNetworkMessage(pRecord->bRacer, FORK_MESSAGE, pRelay, sizeof(RaceStatePacket));
        }
        ProcessRaceCommand((struct ForkMessage *)pRecord, FindRacerById(pRecord->bRacer));
    }
}

// Last state-change record received from each network racer, indexed like g_aRaceSyncStateOutBuf.
extern RaceSyncPacket g_aRaceSyncStateInBuffer[NETWORK_CLIENT_COUNT];
// Last transition record received from each network racer, indexed like g_aRaceSyncOutList.
extern RaceSyncPacket g_aRaceSyncTransitionsInPerClient[NETWORK_CLIENT_COUNT];

// ProcessRaceSyncPacket @ 0x0043e930 -- __fastcall(ECX = tag-12 record); stores it per racer, then answers or replays it.
// FUNCTION: ROADRASH 0x0043e930
void __fastcall ProcessRaceSyncPacket(RaceSyncPacket *pPacket)
{
    RaceSyncPacket *pStored;

    if (IsRacerTableReady() && IsNetworkClientRacing(g_abLocalPlayer[PLAYER_CLIENT])) {
        switch (pPacket->bKind) {
        case RACE_SYNC_STATE_CHANGE:
            pStored = g_aRaceSyncStateInBuffer + pPacket->bRacer;
            *pStored = *pPacket;
            BroadcastStateChange(pStored);
            return;
        case RACE_SYNC_TRANSITION:
            pStored = g_aRaceSyncTransitionsInPerClient + pPacket->bRacer;
            *pStored = *pPacket;
            EnterCriticalSection(&g_RaceSyncLock);
            TransmitRosterUpdate(pStored);
            LeaveCriticalSection(&g_RaceSyncLock);
            return;
        }
    }
}

extern CRITICAL_SECTION g_RaceStateCritSec, g_NetSendLock;
extern RaceStatePacket g_abNetRecvEjection[RACER_SLOT_COUNT * NETWORK_EJECTION_RECORDS];
extern RaceStatePacket g_abNetRecvInput[RACER_SLOT_COUNT];
extern DWORD g_dwNetRemoteFrame;
void LockNetworkState(void);
void __fastcall ApplyReceivedRemount(struct Racer *pBike);
void __fastcall ApplyRacerOwnerSnapshot(const RaceStatePacket *pPacket);
void __fastcall ApplyInWorldMaskSnapshot(const RaceStatePacket *pPacket);
void __fastcall SetChallengeState(const RaceStatePacket *pRecord);

extern RaceStatePacket g_abNetRecvCopStatePackets[NETWORK_CLIENT_COUNT];

// HandleGameplayFrame @ 0x0043e9c0 -- __fastcall(ECX = client, EDX = gameplay frame); consumes three presence-mask slots.
// An ejection copies two records but still advances one slot; the final host flush also takes g_NetSendLock.
// FUNCTION: ROADRASH 0x0043e9c0
void __fastcall HandleGameplayFrame(int nClient, const BYTE *pFrame)
{
    const RaceStatePacket *pRecord;
    RaceStatePacket *pDest, *pRelay;
    struct Racer *pRacer;
    unsigned int nRecord;
    int nRemote;
    NetworkInputSample sample;
    RaceStatePacket aInactive[NETWORK_EJECTION_RECORDS], aMissing[NETWORK_EJECTION_RECORDS];

    EnterCriticalSection(&g_RaceStateCritSec);
    if (!IsRacerTableReady() || !IsNetworkClientRacing(g_abLocalPlayer[PLAYER_CLIENT])) {
        LeaveCriticalSection(&g_RaceStateCritSec);
        return;
    }
    pRecord = (const RaceStatePacket *)(pFrame + 2);
    for (nRecord = 0; nRecord < NET_STAGE_RECORDS; ++pRecord, ++nRecord) {
        if (!(pFrame[1] & (1U << nRecord))) continue;
        switch (pRecord->bTag) {
        case NETWORK_PACE_TAG:
            memcpy(g_abNetPaceRecords + nClient, pRecord, sizeof(RaceStatePacket));
            SyncPaceRecord(nClient);
            break;
        case NETWORK_BIKE_POS_TAG:
            pDest = g_abNetRecvBikePos + pRecord->bRacer;
            memcpy(pDest, pRecord, sizeof(RaceStatePacket));
            if (g_bIsNetworkHost) {
                pRelay = g_abNetRelayRecentBikePos + pRecord->bRacer;
                memcpy(pRelay, pDest, sizeof(RaceStatePacket));
                PropagateNetworkUpdate(NETWORK_BIKE_POS_TAG, (BYTE)pRelay->bRacer);
            }
            if (g_bHasJoinedNetwork && !pDest->bRacer) g_dwNetRemoteFrame = ((struct RacerPositionPacket *)pDest)->dwFrame;
            // Retail initializes only these four values and the timestamp, not the sample's derived fields or padding.
            memcpy(sample.anValues, &((struct RacerPositionPacket *)pDest)->nLane, RACER_POSITION_VALUE_BYTES);
            sample.dwFrame = ((struct RacerPositionPacket *)pDest)->dwFrame;
            ProcessNetworkInput((signed char)pDest->bRacer, &sample);
            break;
        case NETWORK_RIDER_POS_TAG:
            pDest = g_abNetRecvRiderPos + pRecord->bRacer;
            memcpy(pDest, pRecord, sizeof(RaceStatePacket));
            if (g_bIsNetworkHost) {
                pRelay = g_abNetRelayRiderPos + pRecord->bRacer;
                memcpy(pRelay, pDest, sizeof(RaceStatePacket));
                PropagateNetworkUpdate(NETWORK_RIDER_POS_TAG, (BYTE)pRelay->bRacer);
            }
            break;
        case NETWORK_EJECTION_TAG:
            pRacer = HandleRacerIdByte(pRecord);
            if (pRacer) {
                if (pRacer->bInWorld) {
                    memcpy(g_abNetRecvEjection + pRecord->bRacer * NETWORK_EJECTION_RECORDS,
                           pRecord, NETWORK_EJECTION_RECORDS * sizeof(RaceStatePacket));
                } else {
                    memcpy(aInactive, pRecord, sizeof(aInactive));
                    if (aInactive[0].bRacer == NETWORK_COP_RACER) ReleaseCopRacer();
                }
            } else {
                memcpy(aMissing, pRecord, sizeof(aMissing));
                if (aMissing[0].bRacer == NETWORK_COP_RACER) LockNetworkState();
            }
            if (g_bIsNetworkHost) {
                pRelay = g_abNetRelayEjections + pRecord->bRacer * NETWORK_EJECTION_RECORDS;
                memcpy(pRelay, pRecord, NETWORK_EJECTION_RECORDS * sizeof(RaceStatePacket));
                PropagateNetworkUpdate(NETWORK_EJECTION_TAG, (BYTE)pRelay->bRacer);
            }
            break;
        case NETWORK_REMOUNT_TAG:
            pRacer = HandleRacerIdByte(pRecord);
            if (pRacer && pRacer->bInWorld) {
                memcpy(g_abNetRecvRemount + pRecord->bRacer,
                       pRecord, sizeof(RaceStatePacket));
                ApplyReceivedRemount(pRacer);
            }
            if (g_bIsNetworkHost) {
                pRelay = g_abNetRelayRemount + pRecord->bRacer;
                memcpy(pRelay, pRecord, sizeof(RaceStatePacket));
                PropagateNetworkUpdate(NETWORK_REMOUNT_TAG, (BYTE)pRelay->bRacer);
            }
            break;
        case NETWORK_DAMAGE_TAG:
            pRacer = HandleRacerIdByte(pRecord);
            if (pRacer) {
                memcpy(g_abNetRecvDamagePackets + pRecord->bRacer,
                       pRecord, sizeof(RaceStatePacket));
                ApplyRacerDamage(pRacer);
            }
            if (g_bIsNetworkHost) {
                pRelay = g_abNetRelayDamage + pRecord->bRacer;
                memcpy(pRelay, pRecord, sizeof(RaceStatePacket));
                PropagateNetworkUpdate(NETWORK_DAMAGE_TAG, (BYTE)pRelay->bRacer);
            }
            break;
        case NETWORK_TRAFFIC_TAG:
            pDest = g_abNetTrafficRecords + pRecord->bRacer;
            memcpy(pDest, pRecord, sizeof(RaceStatePacket));
            if (!g_bHasJoinedNetwork && pDest->bRacer)
                QueueNetworkUpdate(pDest->bRacer, nClient, NETWORK_TRAFFIC_TAG, pRecord);
            else ReceiveTrafficPacket((struct TrafficReplicationPacket *)pDest);
            break;
        case NETWORK_LIGHT_TAG:
            pDest = g_abNetLightRecords + pRecord->bRacer;
            memcpy(pDest, pRecord, sizeof(RaceStatePacket));
            if (!g_bHasJoinedNetwork && pDest->bRacer)
                QueueNetworkUpdate(pDest->bRacer, nClient, NETWORK_LIGHT_TAG, pRecord);
            else ApplyTrafficLightPacket((struct LightReplicationPacket *)pDest);
            break;
        case NETWORK_HAZARD_TAG:
            pDest = g_abNetHazardRecords + pRecord->bRacer;
            memcpy(pDest, pRecord, sizeof(RaceStatePacket));
            if (!g_bHasJoinedNetwork && pDest->bRacer)
                QueueNetworkUpdate(pDest->bRacer, nClient, NETWORK_HAZARD_TAG, pRecord);
            else ApplyHazardPacket((struct HazardReplicationPacket *)pDest);
            break;
        case NETWORK_RACER_STATUS_TAG:
            pDest = g_aNetworkReceivedRacerStatus + pRecord->abPayload[0];
            memcpy(pDest, pRecord, sizeof(RaceStatePacket));
            if (g_bIsNetworkHost) {
                pRelay = g_abNetRelayRacerStatusCopies + pDest->bRacer * RACER_SLOT_COUNT +
                         pDest->abPayload[0];
                memcpy(pRelay, pDest, sizeof(RaceStatePacket));
                PropagateNetworkToRider(NETWORK_RACER_STATUS_TAG, (BYTE)pRelay->bRacer, pRelay->abPayload[0]);
            }
            HandleRacerStatusRecord((const struct RacerStatusPacket *)pDest);
            break;
        case NETWORK_OWNER_TAG:
            if (pRecord->abPayload[0] == NETWORK_OWNER_REQUEST) {
                pDest = g_aNetIncomingOwnerRequest + pRecord->abPayload[1];
                memcpy(pDest, pRecord, sizeof(RaceStatePacket));
                HandleOwnerRequest((const struct OwnerPacket *)pDest);
            } else {
                pDest = g_aNetIncomingOwnerAssign + pRecord->abPayload[1];
                memcpy(pDest, pRecord, sizeof(RaceStatePacket));
                if (g_bIsNetworkHost) {
                    pRelay = g_abNetRelayOwnerAssign + pDest->bRacer * RACER_SLOT_COUNT +
                             pDest->abPayload[1];
                    memcpy(pRelay, pDest, sizeof(RaceStatePacket));
                    PropagateNetworkByRider(NETWORK_OWNER_TAG, NETWORK_OWNER_ASSIGN, (BYTE)pRelay->bRacer,
                                            pRelay->abPayload[1]);
                }
                HandleOwnerAssign((const struct OwnerPacket *)pDest);
            }
            break;
        case NETWORK_COP_STATE_TAG:
            pDest = g_abNetRecvCopStatePackets + pRecord->bRacer;
            memcpy(pDest, pRecord, sizeof(RaceStatePacket));
            if (g_bIsNetworkHost) {
                pRelay = (RaceStatePacket *)g_NetworkTables.abRelayCopState + pRecord->bRacer;
                memcpy(pRelay, pDest, sizeof(RaceStatePacket));
                PropagateNetworkUpdate(NETWORK_COP_STATE_TAG, (BYTE)pRelay->bRacer);
            }
            HandleCopReleaseRecord(pDest);
            break;
        case NETWORK_INPUT_TAG:
            pDest = g_abNetRecvInput + pRecord->bRacer;
            memcpy(pDest, pRecord, sizeof(RaceStatePacket));
            if (g_bIsNetworkHost) {
                pRelay = g_abNetSendInputRecords + pRecord->bRacer;
                memcpy(pRelay, pDest, sizeof(RaceStatePacket));
                PropagateNetworkUpdate(NETWORK_INPUT_TAG, (BYTE)pRelay->bRacer);
            }
            break;
        case NETWORK_SESSION_TAG:
            if (pRecord->abPayload[0] == NETWORK_SESSION_IN_WORLD) {
                memcpy(&g_abNetSessionInWorldBuf, pRecord, sizeof(RaceStatePacket));
                ApplyInWorldMaskSnapshot(&g_abNetSessionInWorldBuf);
            } else if (pRecord->abPayload[0] == NETWORK_SESSION_OWNERS) {
                memcpy(&g_abNetSessionOwnerBuffer, pRecord, sizeof(RaceStatePacket));
                ApplyRacerOwnerSnapshot(&g_abNetSessionOwnerBuffer);
            } else if (pRecord->abPayload[0] == NETWORK_SESSION_CHALLENGE) {
                memcpy(&g_abChallengeRecord, pRecord, sizeof(RaceStatePacket));
                SetChallengeState(&g_abChallengeRecord);
            }
            break;
        }
    }
    if (g_bIsNetworkHost) {
        EnterCriticalSection(&g_NetSendLock);
        for (nRemote = 1; nRemote < GetNetworkClientCount(); ++nRemote) {
            pRacer = g_apRacers.apBikes[nRemote];
            if (pRacer && IsNetworkClientRacing(pRacer->bSlot) &&
                g_apRacers.apBikes[nRemote]->nRacerKind == RACER_KIND_REMOTE) {
                g_abPendingNetRelayFrames[nRemote * RACE_FORWARD_FRAME_SIZE + 1] = 0;
                g_adwNetRelayRecordCounts[nRemote] = 0;
                TransmitNetworkStatus(nRemote);
                if (g_abPendingNetRelayFrames[nRemote * RACE_FORWARD_FRAME_SIZE + 1]) FlushNetworkStatus(nRemote);
            }
        }
        LeaveCriticalSection(&g_NetSendLock);
    }
    LeaveCriticalSection(&g_RaceStateCritSec);
}

// Gameplay relay queue, dirty flags and frame transmission, 0x0043f0e0..0x0043f4b0.

// The relay frames, laid out like NET_STAGE_FRAMES.
#define NET_RELAY_FRAMES ((NetworkStageFrame *)g_abPendingNetRelayFrames)

// QueueNetworkUpdate @ 0x0043f0e0 -- __fastcall(ECX = destination racer, EDX = source client), tag/record on stack.
// Each routed record owns a separate pending byte; unsupported tags leave both tables untouched.
// FUNCTION: ROADRASH 0x0043f0e0
void __fastcall QueueNetworkUpdate(int nRacer, int nClient, BYTE bTag, const void *pRecord)
{
    int nSlot;

    switch (bTag) {
    case NETWORK_TRAFFIC_TAG:
        nSlot = nClient + nRacer * NETWORK_CLIENT_COUNT;
        memcpy(g_abNetQueueTrafficSnapshots + nSlot, pRecord, sizeof(RaceStatePacket));
        g_abNetQueueDirtyTraffic[nSlot] = 1;
        return;
    case NETWORK_LIGHT_TAG:
        nSlot = nClient + nRacer * NETWORK_CLIENT_COUNT;
        memcpy(g_abNetQueueLight + nSlot, pRecord, sizeof(RaceStatePacket));
        g_NetworkTables.abQueueDirtyLight[nSlot] = 1;
        return;
    case NETWORK_HAZARD_TAG:
        nSlot = nClient + nRacer * NETWORK_CLIENT_COUNT;
        memcpy(g_abNetQueueHazard + nSlot, pRecord, sizeof(RaceStatePacket));
        g_abNetQueueDirtyHazards[nSlot] = 1;
    }
}

// PropagateNetworkUpdate @ 0x0043f170 -- __fastcall(CL = tag, DL = source racer).
// Forward only to racing remote slots, excluding the source and TAPI transport.
// FUNCTION: ROADRASH 0x0043f170
void __fastcall PropagateNetworkUpdate(BYTE bTag, BYTE bRacer)
{
    int nSource;
    int nClient;

    if (g_nNetworkTransport != RACE_FORWARD_TAPI) {
        for (nClient = 1; nClient < GetNetworkClientCount(); ++nClient) {
            nSource = bRacer;
            if (nClient != nSource && g_apRacers.apBikes[nClient] &&
                IsNetworkClientRacing(g_apRacers.apBikes[nClient]->bSlot) &&
                g_apRacers.apBikes[nClient]->nRacerKind == RACER_KIND_REMOTE) {
                MarkNetworkBufferDirty(nClient, bTag, bRacer);
            }
        }
    }
}

// MarkNetworkBufferDirty @ 0x0043f200 -- __fastcall(ECX = client, DL = tag), racer byte on stack.
// This is the relay bank, distinct from SetNetworkDirtyFlag @ 0x0043c4a0; tag 13 has an eight-byte stride.
// FUNCTION: ROADRASH 0x0043f200
void __fastcall MarkNetworkBufferDirty(int nClient, BYTE bTag, BYTE bRacer)
{
    switch (bTag) {
    case NETWORK_BIKE_POS_TAG: g_NetworkTables.abRelayDirtyBikePos[nClient * RACER_SLOT_COUNT + bRacer] = 1; return;
    case NETWORK_RIDER_POS_TAG: g_abNetRelayDirtyRiderPos[nClient * RACER_SLOT_COUNT + bRacer] = 1; return;
    case NETWORK_EJECTION_TAG: g_abNetRelayDirtyEjection[nClient * RACER_SLOT_COUNT + bRacer] = 1; return;
    case NETWORK_REMOUNT_TAG: g_abNetRelayDirtyRemountFlags[nClient * RACER_SLOT_COUNT + bRacer] = 1; return;
    case NETWORK_DAMAGE_TAG: g_abNetRelayDirtyDamage[nClient * RACER_SLOT_COUNT + bRacer] = 1; return;
    case NETWORK_COP_STATE_TAG: g_abNetRelayDirtyCopState[nClient * NETWORK_CLIENT_COUNT + bRacer] = 1; return;
    case NETWORK_INPUT_TAG: g_abNetRelayDirtyInput[nClient * RACER_SLOT_COUNT + bRacer] = 1;
    }
}

// PropagateNetworkToRider @ 0x0043f2e0 -- __fastcall(CL = tag, DL = source racer), rider on stack.
// FUNCTION: ROADRASH 0x0043f2e0
void __fastcall PropagateNetworkToRider(BYTE bTag, BYTE bRacer, int nRider)
{
    int nClient;

    if (g_nNetworkTransport != RACE_FORWARD_TAPI) {
        for (nClient = 1; nClient < GetNetworkClientCount(); ++nClient) {
            if (nClient != bRacer && g_apRacers.apBikes[nClient] &&
                IsNetworkClientRacing(g_apRacers.apBikes[nClient]->bSlot) &&
                g_apRacers.apBikes[nClient]->nRacerKind == RACER_KIND_REMOTE) {
                SetNetworkDirtyByRider(nClient, bTag, bRacer, nRider);
            }
        }
    }
}

// SetNetworkDirtyByRider @ 0x0043f370 -- __fastcall(ECX = client, DL = tag), racer/rider on stack.
// FUNCTION: ROADRASH 0x0043f370
void __fastcall SetNetworkDirtyByRider(int nClient, BYTE bTag, BYTE bRacer, int nRider)
{
    switch (bTag) {
    case NETWORK_RACER_STATUS_TAG:
        g_abNetRelayDirtyRacerStatus[(bRacer + nClient * NETWORK_CLIENT_COUNT) * RACER_SLOT_COUNT + nRider] = 1;
    }
}

// PropagateNetworkByRider @ 0x0043f3a0 -- __fastcall(CL = tag, DL = kind), source racer/rider on stack.
// The kind byte is forwarded even though MarkNetworkDirtyByRider does not consume it.
// FUNCTION: ROADRASH 0x0043f3a0
void __fastcall PropagateNetworkByRider(BYTE bTag, BYTE bKind, BYTE bRacer, int nRider)
{
    int nClient;
    int nSource;

    if (g_nNetworkTransport != RACE_FORWARD_TAPI) {
        for (nClient = 1; nClient < GetNetworkClientCount(); ++nClient) {
            nSource = bRacer;
            if (nSource != nClient && g_apRacers.apBikes[nClient] &&
                IsNetworkClientRacing(g_apRacers.apBikes[nClient]->bSlot) &&
                g_apRacers.apBikes[nClient]->nRacerKind == RACER_KIND_REMOTE) {
                MarkNetworkDirtyByRider(nClient, bTag, bKind, bRacer, nRider);
            }
        }
    }
}

// MarkNetworkDirtyByRider @ 0x0043f440 -- __fastcall(ECX = client, DL = tag), kind/racer/rider on stack.
// Retail ignores the first stack argument but still pops all twelve bytes.
// FUNCTION: ROADRASH 0x0043f440
void __fastcall MarkNetworkDirtyByRider(int nClient, BYTE bTag, BYTE bKind, BYTE bRacer, int nRider)
{
    switch (bTag) {
    case RACE_FORWARD_OWNER_TAG:
        g_abNetRelayDirtyOwnerAssign[(bRacer + nClient * NETWORK_CLIENT_COUNT) * RACER_SLOT_COUNT + nRider] = 1;
    }
}

// FlushNetworkStatus @ 0x0043f470 -- __fastcall(ECX = client).
// The pending count and slot mask reset even when a client is no longer racing; payload bytes survive.
// FUNCTION: ROADRASH 0x0043f470
void __fastcall FlushNetworkStatus(int nClient)
{
    if (IsNetworkClientRacing(nClient)) {
        g_abPendingNetRelayFrames[nClient * RACE_FORWARD_FRAME_SIZE] = RACE_FORWARD_FRAME;
        SendMessageToRider(nClient, g_abPendingNetRelayFrames + nClient * RACE_FORWARD_FRAME_SIZE, RACE_FORWARD_FRAME_SIZE);
    }
    g_abPendingNetRelayFrames[nClient * RACE_FORWARD_FRAME_SIZE + 1] = 0;
    g_adwNetRelayRecordCounts[nClient] = 0;
}

// TransmitNetworkStatus @ 0x0043f4b0 -- __fastcall(ECX = destination client), success in AL.
// Tag 3 consumes two slots but marks only its first bit. A full TAPI frame clears all dirty banks and returns false.
// FUNCTION: ROADRASH 0x0043f4b0
BYTE __fastcall TransmitNetworkStatus(int nClient)
{
    // Keep these locals in order. Together with the declarations above, this gives nClient EBP
    // and preserves the slot-15 bike-mask and count-address spills.
    int nRacer;
    int nSource;
    DWORD dwRecord;
    BYTE *pBike;
    BYTE bMask;
    int nActive;
    int nIndex;
    int nRacerIndex;

    nActive = GetNetworkClientCount();
    for (nRacerIndex = 0; nRacerIndex < RACERS_BELOW_COP; ++nRacerIndex) {
        if (g_abNetRelayDirtyEjection[nClient * RACER_SLOT_COUNT + nRacerIndex]) {
            if (g_adwNetRelayRecordCounts[nClient] >= NETWORK_EJECTION_RECORDS) {
                FlushNetworkStatus(nClient);
            }
            dwRecord = g_adwNetRelayRecordCounts[nClient];
            memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                   g_abNetRelayEjections + nRacerIndex * NETWORK_EJECTION_RECORDS,
                   NETWORK_EJECTION_RECORDS * sizeof(RaceStatePacket));
            g_abNetRelayDirtyEjection[nClient * RACER_SLOT_COUNT + nRacerIndex] = 0;
            bMask = 1;
            bMask <<= dwRecord;
            NET_RELAY_FRAMES[nClient].bRecords |= bMask;
            dwRecord += NETWORK_EJECTION_RECORDS;
            g_adwNetRelayRecordCounts[nClient] = dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStatus(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                    ClearNetworkBuffers();
                    return 0;
                }
            }
        }
        if (g_abNetRelayDirtyInput[nClient * RACER_SLOT_COUNT + nRacerIndex]) {
            dwRecord = g_adwNetRelayRecordCounts[nClient];
            memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                   g_abNetSendInputRecords + nRacerIndex, sizeof(RaceStatePacket));
            g_abNetRelayDirtyInput[nClient * RACER_SLOT_COUNT + nRacerIndex] = 0;
            bMask = 1;
            bMask <<= dwRecord;
            NET_RELAY_FRAMES[nClient].bRecords |= bMask;
            ++dwRecord;
            g_adwNetRelayRecordCounts[nClient] = dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStatus(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                    ClearNetworkBuffers();
                    return 0;
                }
            }
        }
        if (g_abNetRelayDirtyDamage[nClient * RACER_SLOT_COUNT + nRacerIndex]) {
            dwRecord = g_adwNetRelayRecordCounts[nClient];
            memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                   g_abNetRelayDamage + nRacerIndex, sizeof(RaceStatePacket));
            g_abNetRelayDirtyDamage[nClient * RACER_SLOT_COUNT + nRacerIndex] = 0;
            bMask = 1;
            bMask <<= dwRecord;
            NET_RELAY_FRAMES[nClient].bRecords |= bMask;
            ++dwRecord;
            g_adwNetRelayRecordCounts[nClient] = dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStatus(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                    ClearNetworkBuffers();
                    return 0;
                }
            }
        }
        if (g_abNetRelayDirtyRiderPos[nClient * RACER_SLOT_COUNT + nRacerIndex]) {
            dwRecord = g_adwNetRelayRecordCounts[nClient];
            memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                   g_abNetRelayRiderPos + nRacerIndex, sizeof(RaceStatePacket));
            g_abNetRelayDirtyRiderPos[nClient * RACER_SLOT_COUNT + nRacerIndex] = 0;
            bMask = 1;
            bMask <<= dwRecord;
            NET_RELAY_FRAMES[nClient].bRecords |= bMask;
            ++dwRecord;
            g_adwNetRelayRecordCounts[nClient] = dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStatus(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                    ClearNetworkBuffers();
                    return 0;
                }
            }
        }
        if (g_abNetRelayDirtyRemountFlags[nClient * RACER_SLOT_COUNT + nRacerIndex]) {
            dwRecord = g_adwNetRelayRecordCounts[nClient];
            memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                   g_abNetRelayRemount + nRacerIndex, sizeof(RaceStatePacket));
            g_abNetRelayDirtyRemountFlags[nClient * RACER_SLOT_COUNT + nRacerIndex] = 0;
            bMask = 1;
            bMask <<= dwRecord;
            NET_RELAY_FRAMES[nClient].bRecords |= bMask;
            ++dwRecord;
            g_adwNetRelayRecordCounts[nClient] = dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStatus(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                    ClearNetworkBuffers();
                    return 0;
                }
            }
        }
        if (g_NetworkTables.abRelayDirtyBikePos[nClient * RACER_SLOT_COUNT + nRacerIndex]) {
            dwRecord = g_adwNetRelayRecordCounts[nClient];
            memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                   g_abNetRelayRecentBikePos + nRacerIndex, sizeof(RaceStatePacket));
            g_NetworkTables.abRelayDirtyBikePos[nClient * RACER_SLOT_COUNT + nRacerIndex] = 0;
            bMask = 1;
            bMask <<= dwRecord;
            NET_RELAY_FRAMES[nClient].bRecords |= bMask;
            ++dwRecord;
            g_adwNetRelayRecordCounts[nClient] = dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStatus(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                    ClearNetworkBuffers();
                    return 0;
                }
            }
        }
    }

    for (nIndex = 1; nIndex < nActive; ++nIndex) {
        for (nRacer = nActive; nRacer < RACERS_BELOW_COP; ++nRacer) {
            if (g_abNetRelayDirtyRacerStatus[(nClient * NETWORK_CLIENT_COUNT + nIndex) * RACER_SLOT_COUNT + nRacer]) {
                dwRecord = g_adwNetRelayRecordCounts[nClient];
                memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                       g_abNetRelayRacerStatusCopies + nIndex * RACER_SLOT_COUNT + nRacer,
                       sizeof(RaceStatePacket));
                g_abNetRelayDirtyRacerStatus[(nClient * NETWORK_CLIENT_COUNT + nIndex) * RACER_SLOT_COUNT + nRacer] = 0;
                bMask = 1;
                bMask <<= dwRecord;
                NET_RELAY_FRAMES[nClient].bRecords |= bMask;
                ++dwRecord;
                g_adwNetRelayRecordCounts[nClient] = dwRecord;
                if (dwRecord == NET_STAGE_RECORDS) {
                    FlushNetworkStatus(nClient);
                    if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                        ClearNetworkBuffers();
                        return 0;
                    }
                }
            }
            if (g_abNetRelayDirtyOwnerAssign[(nClient * NETWORK_CLIENT_COUNT + nIndex) * RACER_SLOT_COUNT + nRacer]) {
                dwRecord = g_adwNetRelayRecordCounts[nClient];
                memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                       g_abNetRelayOwnerAssign + nIndex * RACER_SLOT_COUNT + nRacer,
                       sizeof(RaceStatePacket));
                g_abNetRelayDirtyOwnerAssign[(nClient * NETWORK_CLIENT_COUNT + nIndex) * RACER_SLOT_COUNT + nRacer] = 0;
                bMask = 1;
                bMask <<= dwRecord;
                NET_RELAY_FRAMES[nClient].bRecords |= bMask;
                ++dwRecord;
                g_adwNetRelayRecordCounts[nClient] = dwRecord;
                if (dwRecord == NET_STAGE_RECORDS) {
                    FlushNetworkStatus(nClient);
                    if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                        ClearNetworkBuffers();
                        return 0;
                    }
                }
            }
        }
    }

    if (IsRacerTableReady()) {
        if (g_abNetRelayDirtyRiderPos[nClient * RACER_SLOT_COUNT + NET_STAGE_COP]) {
            dwRecord = g_adwNetRelayRecordCounts[nClient];
            memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                   g_abNetRelayRiderPos + NET_STAGE_COP, sizeof(RaceStatePacket));
            g_abNetRelayDirtyRiderPos[nClient * RACER_SLOT_COUNT + NET_STAGE_COP] = 0;
            bMask = 1;
            bMask <<= dwRecord;
            ++dwRecord;
            g_adwNetRelayRecordCounts[nClient] = dwRecord;
            NET_RELAY_FRAMES[nClient].bRecords |= bMask;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStatus(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                    ClearNetworkBuffers();
                    return 0;
                }
            }
        }
        if (g_NetworkTables.abRelayDirtyBikePos[nClient * RACER_SLOT_COUNT + NET_STAGE_COP]) {
            dwRecord = g_adwNetRelayRecordCounts[nClient];
            memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                   g_abNetRelayRecentBikePos + NET_STAGE_COP, sizeof(RaceStatePacket));
            g_NetworkTables.abRelayDirtyBikePos[nClient * RACER_SLOT_COUNT + NET_STAGE_COP] = 0;
            bMask = 1;
            bMask <<= dwRecord;
            NET_RELAY_FRAMES[nClient].bRecords |= bMask;
            ++dwRecord;
            g_adwNetRelayRecordCounts[nClient] = dwRecord;
            if (dwRecord == NET_STAGE_RECORDS) {
                FlushNetworkStatus(nClient);
                if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                    ClearNetworkBuffers();
                    return 0;
                }
            }
        }
        for (nIndex = 1; nIndex < GetNetworkClientCount(); ++nIndex) {
            if (g_abNetRelayDirtyRacerStatus[(nClient * NETWORK_CLIENT_COUNT + nIndex) * RACER_SLOT_COUNT + NET_STAGE_COP]) {
                dwRecord = g_adwNetRelayRecordCounts[nClient];
                memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                       g_abNetRelayRacerStatusCopies + nIndex * RACER_SLOT_COUNT + NET_STAGE_COP,
                       sizeof(RaceStatePacket));
                g_abNetRelayDirtyRacerStatus[(nClient * NETWORK_CLIENT_COUNT + nIndex) * RACER_SLOT_COUNT + NET_STAGE_COP] = 0;
                bMask = 1;
                bMask <<= dwRecord;
                NET_RELAY_FRAMES[nClient].bRecords |= bMask;
                ++dwRecord;
                g_adwNetRelayRecordCounts[nClient] = dwRecord;
                if (dwRecord == NET_STAGE_RECORDS) {
                    FlushNetworkStatus(nClient);
                    if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                        ClearNetworkBuffers();
                        return 0;
                    }
                }
            }
            if (g_abNetRelayDirtyOwnerAssign[(nClient * NETWORK_CLIENT_COUNT + nIndex) * RACER_SLOT_COUNT + NET_STAGE_COP]) {
                dwRecord = g_adwNetRelayRecordCounts[nClient];
                memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                       g_abNetRelayOwnerAssign + nIndex * RACER_SLOT_COUNT + NET_STAGE_COP,
                       sizeof(RaceStatePacket));
                g_abNetRelayDirtyOwnerAssign[(nClient * NETWORK_CLIENT_COUNT + nIndex) * RACER_SLOT_COUNT + NET_STAGE_COP] = 0;
                bMask = 1;
                bMask <<= dwRecord;
                NET_RELAY_FRAMES[nClient].bRecords |= bMask;
                ++dwRecord;
                g_adwNetRelayRecordCounts[nClient] = dwRecord;
                if (dwRecord == NET_STAGE_RECORDS) {
                    FlushNetworkStatus(nClient);
                    if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                        ClearNetworkBuffers();
                        return 0;
                    }
                }
            }
        }
    }

    if (IsRacerTableReady()) {
        for (nIndex = 0; nIndex < GetNetworkClientCount(); ++nIndex) {
            pBike = (BYTE *)&g_apRacers.apBikes[nIndex]->bSlot;
            nSource = *(signed char *)pBike;
            if (g_abNetRelayDirtyCopState[nClient * NETWORK_CLIENT_COUNT + nSource]) {
                dwRecord = g_adwNetRelayRecordCounts[nClient];
                memcpy(&NET_RELAY_FRAMES[nClient].aRecords[dwRecord],
                       (RaceStatePacket *)g_NetworkTables.abRelayCopState + nSource, sizeof(RaceStatePacket));
                g_abNetRelayDirtyCopState[nClient * NETWORK_CLIENT_COUNT + *(signed char *)pBike] = 0;
                bMask = 1;
                bMask <<= dwRecord;
                ++dwRecord;
                g_adwNetRelayRecordCounts[nClient] = dwRecord;
                NET_RELAY_FRAMES[nClient].bRecords |= bMask;
                if (dwRecord == NET_STAGE_RECORDS) {
                    FlushNetworkStatus(nClient);
                    if (g_nNetworkTransport == NETWORK_TRANSPORT_TAPI) {
                        ClearNetworkBuffers();
                        return 0;
                    }
                }
            }
        }
    }
    return 1;
}

#define NETWORK_HISTORY(r) (((NetworkInputSample (*)[NETWORK_INPUT_HISTORY])g_NetworkTables.abInputHistory)[r])

// Retail inlines this assembly at each delta: (value << 8) / divisor through a 64-bit dividend.
#pragma warning(disable:4035)
__inline int DivShift8(int nValue, int nDivisor)
{
    __asm {
        mov eax, nValue
        cdq
        shld edx, eax, 8
        shl eax, 8
        idiv nDivisor
    }
}
#pragma warning(default:4035)

// ProcessNetworkInput @ 0x0043fe90 -- __fastcall(CL = signed racer index, EDX = 56-byte sample).
// The three-sample history is per racer, but its fill stage is one shared global, not a per-racer count.
// Retail divides (signed delta * 256) by (positive gap * 256); the scale cancels for gaps 1..20.
// FUNCTION: ROADRASH 0x0043fe90
void __fastcall ProcessNetworkInput(signed char bRacer, const NetworkInputSample *pSample)
{
    int nGap;
    int nShift;

    switch (g_dwNetworkSampleStage) {
    case 0:
        memcpy(NETWORK_HISTORY(bRacer), pSample, sizeof(*pSample));
        ++g_dwNetworkSampleStage;
        NETWORK_HISTORY(bRacer)[0].bFlags = NETWORK_SAMPLE_PRESENT;
        return;
    case 1:
        nGap = (int)(pSample->dwFrame - NETWORK_HISTORY(bRacer)[0].dwFrame);
        if (nGap > NETWORK_SAMPLE_MAX_GAP) {
            memcpy(NETWORK_HISTORY(bRacer), pSample, sizeof(*pSample));
            NETWORK_HISTORY(bRacer)[0].bFlags = NETWORK_SAMPLE_PRESENT;
            g_dwNetworkSampleStage = 1;
            NETWORK_HISTORY(bRacer)[2].bFlags = 0;
            NETWORK_HISTORY(bRacer)[1].bFlags = 0;
            return;
        }
        memcpy(NETWORK_HISTORY(bRacer) + 1, pSample, sizeof(*pSample));
        NETWORK_HISTORY(bRacer)[1].bFlags = NETWORK_SAMPLE_PRESENT;
        if ((NETWORK_HISTORY(bRacer)[0].bFlags & NETWORK_SAMPLE_PRESENT) && nGap > 0) {
            nShift = g_abFloorLog2[nGap];
            nGap <<= 8;
            NETWORK_HISTORY(bRacer)[1].anValues[4] = DivShift8((int)((DWORD)NETWORK_HISTORY(bRacer)[1].anValues[0] -
                                                                      NETWORK_HISTORY(bRacer)[0].anValues[0]), nGap);
            NETWORK_HISTORY(bRacer)[1].anValues[7] = DivShift8((int)((DWORD)NETWORK_HISTORY(bRacer)[1].anValues[3] -
                                                                      NETWORK_HISTORY(bRacer)[0].anValues[3]), nGap);
            NETWORK_HISTORY(bRacer)[1].anValues[5] = (int)((DWORD)NETWORK_HISTORY(bRacer)[1].anValues[1] -
                                                           NETWORK_HISTORY(bRacer)[0].anValues[1]) >> nShift;
            NETWORK_HISTORY(bRacer)[1].bFlags |= NETWORK_SAMPLE_FIRST_DELTA;
            ++g_dwNetworkSampleStage;
        }
        return;
    case 2:
        nGap = (int)(pSample->dwFrame - NETWORK_HISTORY(bRacer)[1].dwFrame);
        if (nGap > NETWORK_SAMPLE_MAX_GAP) {
            memcpy(NETWORK_HISTORY(bRacer), pSample, sizeof(*pSample));
            NETWORK_HISTORY(bRacer)[0].bFlags = NETWORK_SAMPLE_PRESENT;
            g_dwNetworkSampleStage = 1;
            NETWORK_HISTORY(bRacer)[2].bFlags = 0;
            NETWORK_HISTORY(bRacer)[1].bFlags = 0;
            return;
        }
        memcpy(NETWORK_HISTORY(bRacer) + 2, pSample, sizeof(*pSample));
        NETWORK_HISTORY(bRacer)[2].bFlags = NETWORK_SAMPLE_PRESENT;
        if ((NETWORK_HISTORY(bRacer)[1].bFlags & NETWORK_SAMPLE_PRESENT) && nGap > 0) {
            nShift = g_abFloorLog2[nGap];
            nGap <<= 8;
            NETWORK_HISTORY(bRacer)[2].anValues[4] = DivShift8((int)((DWORD)NETWORK_HISTORY(bRacer)[2].anValues[0] -
                                                                      NETWORK_HISTORY(bRacer)[1].anValues[0]), nGap);
            NETWORK_HISTORY(bRacer)[2].anValues[7] = DivShift8((int)((DWORD)NETWORK_HISTORY(bRacer)[2].anValues[3] -
                                                                      NETWORK_HISTORY(bRacer)[1].anValues[3]), nGap);
            NETWORK_HISTORY(bRacer)[2].anValues[5] = (int)((DWORD)NETWORK_HISTORY(bRacer)[2].anValues[1] -
                                                           NETWORK_HISTORY(bRacer)[1].anValues[1]) >> nShift;
            NETWORK_HISTORY(bRacer)[2].bFlags |= NETWORK_SAMPLE_FIRST_DELTA;
            if (NETWORK_HISTORY(bRacer)[1].bFlags & NETWORK_SAMPLE_FIRST_DELTA) {
                NETWORK_HISTORY(bRacer)[2].anValues[8] = DivShift8((int)((DWORD)NETWORK_HISTORY(bRacer)[2].anValues[4] -
                                                                          NETWORK_HISTORY(bRacer)[1].anValues[4]), nGap);
                NETWORK_HISTORY(bRacer)[2].anValues[11] = DivShift8((int)((DWORD)NETWORK_HISTORY(bRacer)[2].anValues[7] -
                                                                           NETWORK_HISTORY(bRacer)[1].anValues[7]), nGap);
                NETWORK_HISTORY(bRacer)[2].anValues[9] = (int)((DWORD)NETWORK_HISTORY(bRacer)[2].anValues[5] -
                                                               NETWORK_HISTORY(bRacer)[1].anValues[5]) >> nShift;
                NETWORK_HISTORY(bRacer)[2].bFlags |= NETWORK_SAMPLE_SECOND_DELTA;
            }
            ++g_dwNetworkSampleStage;
        }
        return;
    }
    nGap = (int)(pSample->dwFrame - NETWORK_HISTORY(bRacer)[2].dwFrame);
    if (nGap > NETWORK_SAMPLE_MAX_GAP) {
        memcpy(NETWORK_HISTORY(bRacer), pSample, sizeof(*pSample));
        NETWORK_HISTORY(bRacer)[0].bFlags = NETWORK_SAMPLE_PRESENT;
        g_dwNetworkSampleStage = 1;
        NETWORK_HISTORY(bRacer)[2].bFlags = 0;
        NETWORK_HISTORY(bRacer)[1].bFlags = 0;
        return;
    }
    memcpy(NETWORK_HISTORY(bRacer), NETWORK_HISTORY(bRacer) + 1, sizeof(*pSample));
    memcpy(NETWORK_HISTORY(bRacer) + 1, NETWORK_HISTORY(bRacer) + 2, sizeof(*pSample));
    memcpy(NETWORK_HISTORY(bRacer) + 2, pSample, sizeof(*pSample));
    NETWORK_HISTORY(bRacer)[2].bFlags = NETWORK_SAMPLE_PRESENT;
    if ((NETWORK_HISTORY(bRacer)[1].bFlags & NETWORK_SAMPLE_PRESENT) && nGap > 0) {
        nShift = g_abFloorLog2[nGap];
        nGap <<= 8;
        NETWORK_HISTORY(bRacer)[2].anValues[4] = DivShift8((int)((DWORD)NETWORK_HISTORY(bRacer)[2].anValues[0] -
                                                                  NETWORK_HISTORY(bRacer)[1].anValues[0]), nGap);
        NETWORK_HISTORY(bRacer)[2].anValues[7] = DivShift8((int)((DWORD)NETWORK_HISTORY(bRacer)[2].anValues[3] -
                                                                  NETWORK_HISTORY(bRacer)[1].anValues[3]), nGap);
        NETWORK_HISTORY(bRacer)[2].anValues[5] = (int)((DWORD)NETWORK_HISTORY(bRacer)[2].anValues[1] -
                                                       NETWORK_HISTORY(bRacer)[1].anValues[1]) >> nShift;
        NETWORK_HISTORY(bRacer)[2].bFlags |= NETWORK_SAMPLE_FIRST_DELTA;
        if (NETWORK_HISTORY(bRacer)[1].bFlags & NETWORK_SAMPLE_FIRST_DELTA) {
            NETWORK_HISTORY(bRacer)[2].anValues[8] = DivShift8((int)((DWORD)NETWORK_HISTORY(bRacer)[2].anValues[4] -
                                                                      NETWORK_HISTORY(bRacer)[1].anValues[4]), nGap);
            NETWORK_HISTORY(bRacer)[2].anValues[11] = DivShift8((int)((DWORD)NETWORK_HISTORY(bRacer)[2].anValues[7] -
                                                                       NETWORK_HISTORY(bRacer)[1].anValues[7]), nGap);
            NETWORK_HISTORY(bRacer)[2].anValues[9] = (int)((DWORD)NETWORK_HISTORY(bRacer)[2].anValues[5] -
                                                           NETWORK_HISTORY(bRacer)[1].anValues[5]) >> nShift;
            // Retail loads, ORs and stores this byte as three instructions.
            NETWORK_HISTORY(bRacer)[2].bFlags |= NETWORK_SAMPLE_SECOND_DELTA;
        }
    }
}

// SyncPaceRecord @ 0x00440340 -- __fastcall(ECX = client index).
// The host copies the client's pace correction into its pace record and marks it dirty, which echoes the
// client's probe frame back; a client takes the correction and, when the record echoes
// g_dwLatencyProbeFrame, stores half the round trip as the link latency.
// FUNCTION: ROADRASH 0x00440340
void __fastcall SyncPaceRecord(int nClient)
{
    if (g_bIsNetworkHost) {
        g_abNetPaceRecords[nClient].abPayload[0] = g_abNetPaceCorrections[nClient];
        SetNetworkDirtyFlag(nClient, NETWORK_PACE_TAG, 0);
        return;
    }
    g_abNetPaceCorrections[0] = g_abNetPaceRecords[nClient].abPayload[0];
    if (*(DWORD *)(g_abNetPaceRecords[nClient].abPayload + 1) == g_dwLatencyProbeFrame) {
        g_bLinkLatencyFrames = (BYTE)((g_dwFrameCounter - g_dwLatencyProbeFrame) >> 1);
    }
}

#include "RACEINPUTPKT.H"

// SendRacerInput @ 0x004403a0 -- __fastcall(ECX = local bike).
// Publishes this frame's input in a tag-14 record.
// The low nibble carries the racer; bytes 10..23 preserve the previous packet.
// Its 0x70-byte slot follows SyncPaceRecord @ 0x00440340 rather than the early roster gates.
// FUNCTION: ROADRASH 0x004403a0
void __fastcall SendRacerInput(struct Racer *pRacer)
{
    int nRacer;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        nRacer = pRacer->bSlot;
        NET_SEND_INPUT[nRacer].bTag = NETWORK_INPUT_TAG;
        NET_SEND_INPUT[nRacer].bRacer = (BYTE)nRacer;
        NET_SEND_INPUT[nRacer].dwFrame = g_dwFrameCounter;
        NET_SEND_INPUT[nRacer].dwInput = g_dwInputMask;
        NET_SEND_INPUT[nRacer].bPending = 1;
        BroadcastNetworkDirty(NETWORK_INPUT_TAG, (BYTE)nRacer);
    }
}

// TakeReceivedRacerInput @ 0x00440410 -- __fastcall(ECX = bike), queued command flags in EAX.
// Consumes the tag-14 input, clearing bPending before reading the unaligned dwInput.
// FUNCTION: ROADRASH 0x00440410
DWORD __fastcall TakeReceivedRacerInput(struct Racer *pBike)
{
    struct RaceInputPacket *pCommand = (struct RaceInputPacket *)g_abNetRecvInput + pBike->bSlot;

    if (pCommand->bPending) {
        pCommand->bPending = 0;
        return pCommand->dwInput;
    }
    return 0;
}

// Network race state cleared at every network race start; all zero in the retail image.
// GLOBAL: ROADRASH 0x0046ddd8
BYTE g_bLinkLatencyFrames = 0;
// GLOBAL: ROADRASH 0x0046dddc
DWORD g_dwNetworkSampleStage = 0;
extern DWORD g_dwLatencyProbeFrame;

void ClearRosterBuffers(void);                // 0x00432ab0
void InitializeRosterGlobals(void);           // 0x00431890

// ResetNetworkGlobals @ 0x00440440 -- no arguments, declared __cdecl.
// LoadRace calls this only in network races; zeroes the per-client
// packet, roster and dirty-flag tables before the race starts.
// FUNCTION: ROADRASH 0x00440440
void ResetNetworkGlobals(void)
{
    SetRacerTableReady(0);
    memset(g_NetworkTables.abWeaponHandoverPending, 0, sizeof(g_NetworkTables.abWeaponHandoverPending));
    memset(g_abNetStageFrames, 0, sizeof(g_abNetStageFrames));
    memset(g_adwNetStageRecordCounts, 0, sizeof(g_adwNetStageRecordCounts));
    memset(g_abPendingNetRelayFrames, 0, sizeof(g_abPendingNetRelayFrames));
    memset(g_adwNetRelayRecordCounts, 0, sizeof(g_adwNetRelayRecordCounts));
    memset(g_abNetSendBikePos, 0, sizeof(g_abNetSendBikePos));
    memset(g_abNetSendRiderPos, 0, sizeof(g_abNetSendRiderPos));
    memset(g_abNetRecvBikePos, 0, sizeof(g_abNetRecvBikePos));
    memset(g_abNetRecvRiderPos, 0, sizeof(g_abNetRecvRiderPos));
    memset(g_abNetSendEjection, 0, sizeof(g_abNetSendEjection));
    memset(g_abNetSendRemount, 0, sizeof(g_abNetSendRemount));
    memset(g_abNetRecvEjection, 0, sizeof(g_abNetRecvEjection));
    memset(g_abNetRecvRemount, 0, sizeof(g_abNetRecvRemount));
    memset(g_abNetSendDamage, 0, sizeof(g_abNetSendDamage));
    memset(g_abNetRecvDamagePackets, 0, sizeof(g_abNetRecvDamagePackets));
    memset(g_abNetSendInputRecords, 0, sizeof(g_abNetSendInputRecords));
    memset(g_abNetRecvInput, 0, sizeof(g_abNetRecvInput));
    memset(g_abNetTrafficRecords, 0, sizeof(g_abNetTrafficRecords));
    memset(g_abNetLightRecords, 0, sizeof(g_abNetLightRecords));
    memset(g_abNetHazardRecords, 0, sizeof(g_abNetHazardRecords));
    memset(g_abNetQueueTrafficSnapshots, 0, sizeof(g_abNetQueueTrafficSnapshots));
    memset(g_abNetQueueLight, 0, sizeof(g_abNetQueueLight));
    memset(g_abNetQueueHazard, 0, sizeof(g_abNetQueueHazard));
    memset(g_abNetRelayRecentBikePos, 0, sizeof(g_abNetRelayRecentBikePos));
    memset(g_abNetRelayRiderPos, 0, sizeof(g_abNetRelayRiderPos));
    memset(g_abNetRelayEjections, 0, sizeof(g_abNetRelayEjections));
    memset(g_abNetRelayRemount, 0, sizeof(g_abNetRelayRemount));
    memset(g_abNetRelayDamage, 0, sizeof(g_abNetRelayDamage));
    memset(g_abNetRelayRacerStatusCopies, 0, sizeof(g_abNetRelayRacerStatusCopies));
    memset(g_abNetRelayOwnerAssign, 0, sizeof(g_abNetRelayOwnerAssign));
    memset(g_NetworkTables.abRelayCopState, 0, sizeof(g_NetworkTables.abRelayCopState));
    memset(g_abNetPaceRecords, 0, sizeof(g_abNetPaceRecords));
    ClearRosterBuffers();
    InitializeRosterGlobals();
    memset(g_abNetBikeMountState, 0, sizeof(g_abNetBikeMountState));
    memset(g_NetworkTables.abInputHistory, 0, sizeof(g_NetworkTables.abInputHistory));
    g_dwNetworkSampleStage = 0;
    ClearNetworkBuffers();
    g_dwNetTrafficPending = 0;
    g_dwNetRemoteFrame = 0;
    g_dwLatencyProbeFrame = 0;
    g_bLinkLatencyFrames = 0;
}

#include "RACEINIT.H"

// MarkRacerTableReady @ 0x00440630 -- no arguments; clears the cop's in-world bits, then marks the racer table ready.
// FUNCTION: ROADRASH 0x00440630
void MarkRacerTableReady(void)
{
    ClearCopInWorldBits();
    SetRacerTableReady(1);
}
