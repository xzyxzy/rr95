#if defined(_WIN64)
#include "../compat/entity_template_native.h"
#include "../compat/racer_data_native.h"
#endif
#include "../compat/opponents_bridge.h"
#include "../compat/race_detail_bridge.h"
#include "../compat/taunt_bridge.h"
#include "../compat/cop_frequency_bridge.h"
#include "../compat/cop_aggression_bridge.h"
#include "../compat/native_120hz_bridge.h"
#include "../compat/upstream_declarations.h"
#include "RACEWIRE.H"
#include "RACEINIT.H"

// Shared racer state: count/pointers occupy retail's 0x004642d4..0x004642df,
// between the race-setup literals and cop-name byte. Their initial values are
// 16, null and null. InitializeRace @ 0x00405600 sets the live count and racers.
//
// The unreferenced zero word before them keeps its address as a name.
// COPPENDING.C defines the cop-announcement byte at its retail address.
// The unchanged per-racer identity map lives in RACERS.C; no padding
// definition is introduced.
// GLOBAL: ROADRASH 0x004642d0
int DAT_004642d0 = 0;
// GLOBAL: ROADRASH 0x004642d4
int g_nMaxRacerCount = RACER_SLOT_COUNT;
// GLOBAL: ROADRASH 0x004642d8
struct Racer *g_pPlayerRacer = 0;
// GLOBAL: ROADRASH 0x004642dc
struct Racer *g_pCopRacer = 0;

#include "RACESYNC.H"

// GLOBAL: ROADRASH 0x004642e0
char g_bCopNameIndex = 0;
// The pace deadline follows the cop-name index, as in retail. InitializeRace @ 0x00405600 clears it
// at 0x00405690; AdjustRacerPacingByPlace @ 0x00407610 reads and advances it at 0x00407618 / 0x0040764d.
// GLOBAL: ROADRASH 0x004642e4
int g_nNextPaceFrame = 0;

// GetCopNameIndex @ 0x00406080 -- __cdecl, result in AL; the 0..7 police-name cursor.
// FUNCTION: ROADRASH 0x00406080
char GetCopNameIndex(void)
{
    return g_bCopNameIndex;
}

// AdvanceCopNameIndex @ 0x00406090 -- __cdecl; steps the police-name cursor, wrapping at eight.
// FUNCTION: ROADRASH 0x00406090
void AdvanceCopNameIndex(void)
{
    if (++g_bCopNameIndex >= 8) g_bCopNameIndex = 0;
}

// Retail keeps both pace-delta tables after the cop-name index and the pace deadline.
// AdjustRacerPacingByPlace @ 0x00407610, further down, adds them at 0x00407709 / 0x00407766.
// g_nNextPaceFrame above holds the deadline.
// GLOBAL: ROADRASH 0x004642e8
int g_anPaceDeltaAhead[3] = {-60, -30, -15};
// GLOBAL: ROADRASH 0x004642f8
int g_anPaceDeltaBehind[3] = {60, 30, 15};

#include "RACERFLOW.H"
#include "RACERLIFE.H"
#include "RACERCONTROL.H"
#include "BIKECONTROL.H"
#include "AISTEER.H"
#include "RACEMOVE.H"
#include "RACERMOUNT.H"
#include "RACERCONTACT.H"
#include "RACERVIS.H"

extern BYTE g_abLocalPlayer[32];
extern RaceStatePacket g_aNetRecvFork[RACER_SLOT_COUNT];
#include "TILENODE.H"
void __fastcall SyncRacerState(struct Racer *pBike);
int __fastcall UpdateRacerFinishDistance(struct Rider *pRacer);
int __fastcall GetCameraScrollBase(struct Racer *pBike);
struct RoadTile *__fastcall StepTileByDistance(struct RoadTile *pTile, int nDistance);
int GetRandomInt(void);

#include "TRACKCURSOR.H"

enum { TRACK_ROAD, TRACK_SPLIT, TRACK_MERGE, TRACK_END, TRACK_STOP };

// UpdateRacerMovement @ 0x004060b0 -- __fastcall(ECX = bike).
// Active actors simulate normally. Hidden actors advance through the course graph,
// consume remote position/fork snapshots when owned elsewhere, and restore their
// saved callbacks only upon re-entering a resident road interval.
// FUNCTION: ROADRASH 0x004060b0
void __fastcall UpdateRacerMovement(struct Entity *pEntity)
{
    struct Racer *pBike = (struct Racer *)pEntity;
    struct Rider *pRider = pBike->pRider;
    struct RacerSpec *pState = pRider->pSpec;
    struct TileNode *pOldTrack;
    struct TileNode *pTrack, *pNext;
    struct RoadTile *pStart, *pEnd, *pAnchor;
    struct RoadTile *pTile;
    BYTE *pForkPacket;
    int nPrevious, nPosition, nMove, nSpeed, nFinish, nBranch, nLow, nHigh;
    char bRemote = 0;
    int nSnapshot = -1;

    if (pBike->bInWorld) {
        pOldTrack = (struct TileNode *)((struct RoadTile *)pBike->pTile)->pNode;
        nPrevious = pBike->nZ;
        UpdateRacerControlSim(pBike);
        if (pBike->nRacerKind == RACER_KIND_PLAYER ||
            ((pBike->nRacerKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
             (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot))
            SyncRacerPosition((struct Entity *)pBike);
        nPosition = pBike->nZ;
        if (pRider->pBike->nMountState == BIKE_MOUNTED) {
            SyncRacerState(pBike);
            if (pRider->pBike->nMountState == BIKE_MOUNTED) {
                if ((struct TileNode *)((struct RoadTile *)pBike->pTile)->pNode != pOldTrack) UpdateRacerFinishDistance(pRider);
                else pBike->pRider->nFinishDistance += nPrevious - nPosition;
                UpdateRacePosition(pRider);
            }
        } else if (abs(nPosition - pRider->nZ) > 0x500) {
            nSpeed = abs(pBike->nSpeed);
            if (nSpeed > abs(pRider->nSpeed)) pBike->nSpeed += rr95_native120_delta(pBike, RR120_SPEED, -pBike->nSpeed / 8);
            else pBike->nSpeed += rr95_native120_delta(pBike, RR120_SPEED, (abs(pRider->nSpeed) - nSpeed) / 8);
            if (pBike->nRacerKind == RACER_KIND_PLAYER ||
                ((pBike->nRacerKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
                 (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot))
                SyncRacerPosition((struct Entity *)pBike);
        }
        pBike->nPaceDistance += nPosition - nPrevious;
        pBike->nPaceTicks += rr95_native120_delta(pBike, RR120_PACE, pBike->nElapsed);
        return;
    }
    if (!(pBike->bFlags & RACER_FLOW_FINISHED)) {
        pOldTrack = 0;
        if (pBike->nRejoinDelay > 0) {
            pBike->nRejoinDelay += rr95_native120_delta(pBike, RR120_REJOIN, -pBike->nElapsed);
            nMove = 0;
        } else {
            if (g_pPlayerRacer->nMountState != BIKE_MOUNTED) {
                switch (g_abLocalPlayer[PLAYER_LEVEL]) {
                case 3:
                    nMove = rr95_native120_hidden_forward(pBike, pBike->nHiddenSpeed * 3 / 4 * pBike->nElapsed);
                    break;
                case 4:
                    nMove = rr95_native120_hidden_forward(pBike, pBike->nElapsed * pBike->nHiddenSpeed);
                    break;
                default:
                    nMove = rr95_native120_hidden_forward(pBike, pBike->nHiddenSpeed / 2 * pBike->nElapsed);
                    break;
                }
                if ((g_bHasJoinedNetwork | g_bIsNetworkHost) &&
                    (pBike->nRacerKind == RACER_KIND_REMOTE ||
                     ((pBike->nRacerKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
                      !((pBike->nRacerKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
                        (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot) &&
                      g_abNetworkRacerOwner[pBike->bSlot] != -1))) {
                    bRemote = 1;
                    nSnapshot = LoadRacerPositionData((struct Entity *)pBike, pState);
                    if (!nSnapshot) {
                        pState->nSnapForward += GetCameraScrollBase(pBike);
                        nMove = pState->nSnapForward - pBike->nZ;
                    }
                }
            } else {
                nMove = rr95_native120_hidden_forward(pBike, pBike->nElapsed * pBike->nHiddenSpeed);
                if ((g_bHasJoinedNetwork | g_bIsNetworkHost) &&
                    (pBike->nRacerKind == RACER_KIND_REMOTE ||
                     ((pBike->nRacerKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
                      !((pBike->nRacerKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
                        (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot) &&
                      g_abNetworkRacerOwner[pBike->bSlot] != -1))) {
                    bRemote = 1;
                    nSnapshot = LoadRacerPositionData((struct Entity *)pBike, pState);
                    if (!nSnapshot) {
                        pState->nSnapForward += GetCameraScrollBase(pBike);
                        nMove = pState->nSnapForward - pBike->nZ;
                    }
                }
            }
        }
        if ((g_bHasJoinedNetwork | g_bIsNetworkHost) && bRemote && !nSnapshot) {
            pBike->pCourseNode = (BYTE *)FindNextTrackSegment((struct TileNode *)pBike->pCourseNode, pState->nSnapSegmentId, pBike);
            pBike->nCourseOffset = pState->nSnapTrackPos;
        } else pBike->nCourseOffset += nMove;
        pRider->nFinishDistance -= nMove;
        pBike->nZ += nMove;
        pRider->nZ = pBike->nZ;
        nFinish = ((struct TileNode *)pBike->pCourseNode)->pSegment->nFinishOffset * 256;
        if (nFinish && pRider->nFinishDistance <= 0) {
            MarkRacerFinished(pRider);
            pOldTrack = pBike->pCourseNode;
            pBike->nCourseOffset = nFinish + (DWORD)GetRandomInt() % 0x701 + 0x100;
        }
        while (((struct TileNode *)pBike->pCourseNode)->nLength * 256 <= pBike->nCourseOffset) {
            pOldTrack = pBike->pCourseNode;
            pBike->nCourseOffset -= pOldTrack->nLength * 256;
            pNext = ((struct TileNode *)pBike->pCourseNode)->apLink[0];
            switch (pNext->nType) {
            case TRACK_ROAD:
                pBike->pCourseNode = pNext;
                break;
            case TRACK_SPLIT:
                nBranch = pNext->abBranch[0];
                if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
                    pForkPacket = (BYTE *)(g_aNetRecvFork + pBike->bSlot);
                    nBranch = pForkPacket[6] ? (signed char)pForkPacket[8] : 0;
                }
                pBike->pCourseNode = pNext->apLink[nBranch];
                break;
            case TRACK_MERGE:
                pBike->pCourseNode = pNext->pTrunk;
                break;
            case TRACK_END:
            case TRACK_STOP:
                pBike->nCourseOffset = (((struct TileNode *)pBike->pCourseNode)->nLength - 1) * 256;
                pBike->nHiddenSpeed = 0;
                break;
            }
        }
        if (pOldTrack) UpdateRacerFinishDistance(pRider);
    }
    pTrack = (struct TileNode *)pBike->pCourseNode;
    pStart = TILE_NODE_REJOIN_EDGE(pTrack, 0);
    if (!pStart && !TILE_NODE_REJOIN_EDGE(pTrack, 1)) return;
    nLow = pStart ? pStart->nNodePosition : 0;
    pEnd = TILE_NODE_REJOIN_EDGE(pTrack, 1);
    nHigh = pEnd ? pEnd->nNodePosition : pTrack->nLength * 256 - 1;
    if (nLow > pBike->nCourseOffset || nHigh < pBike->nCourseOffset) return;
    if (pEnd && pStart) {
        // Retail reuses the snapshot slot for the anchor distance.
        nSnapshot = pBike->nCourseOffset;
        nSnapshot -= nHigh;
        nSnapshot = abs(nSnapshot);
        pAnchor = pEnd;
        if (nSnapshot >= abs(pBike->nCourseOffset - nLow)) pAnchor = pStart;
    } else pAnchor = pEnd ? pEnd : pStart;
    if (!pAnchor) return;
    pTile = StepTileByDistance(pAnchor, pBike->nCourseOffset - pAnchor->nNodePosition);
    if (!(g_bHasJoinedNetwork | g_bIsNetworkHost) || !bRemote)
        pBike->nZ = pTile->pSegment->nPosition + 0x80;
    pBike->nRise = 0;
    pBike->nHeight = 0;
    pBike->nLane = pTile->nCenter;
    pBike->pTile = (BYTE *)pTile;
    pBike->pStepToTile = (BYTE *)pTile;
    pBike->pStepFromTile = (BYTE *)pTile;
    pBike->nStepFromZ = pBike->nStepToZ = pBike->nZ;
#if defined(_WIN64)
    pBike->pCourseNode = pTile->pNode; pBike->nCourseOffset = pTile->nNodePosition;
#else
    *(struct TrackCursor *)&pBike->pCourseNode = *(struct TrackCursor *)pTile;
#endif
    SetLaneCruiseTargets(pBike);
    pBike->nLane = pBike->pRider->pSpec->nTargetLateral;
    SetObstacleAvoidanceTargets(pBike);
    pBike->nLane = pBike->pRider->pSpec->nTargetLateral;
    if (pBike->bFlags & RACER_FLOW_FINISHED) {
        pBike->nLateralSpeed = 0;
        pBike->nVerticalSpeed = 0;
        pBike->nSpeed = 0;
    } else {
        pBike->nLateralSpeed = 0;
        pBike->nVerticalSpeed = 0;
        pBike->nSpeed = pBike->nHiddenSpeed;
    }
    pBike->pfnDraw = pBike->pfnSavedDraw;
    pBike->pfnUpdate = pBike->pfnSavedUpdate;
    pRider->pfnDraw = pRider->pfnSavedDraw;
    pRider->pfnUpdate = pRider->pfnSavedUpdate;
    pBike->bFlags |= RACER_FLOW_ACTIVE;
    UpdateRacerReadyState(pBike, 1);
    SyncRacerState(pBike);
    CalculateRacerPosition(pRider);
}

#include "RACETRIPLE.H"
STATIC_ASSERT(sizeof(RacerStateTriple) == 12, RacerStateTripleSize);

// SyncRacerState @ 0x004067d0 -- __fastcall(ECX = bike); copies its motion state to the paired rider only in state zero.
// The two five-dword spans precede scalar/triple copies; retaining that order matters for overlapping entities.
// FUNCTION: ROADRASH 0x004067d0
void __fastcall SyncRacerState(struct Racer *pBike)
{
    struct Rider *pRider;

    if (!pBike->nMountState) {
        pRider = pBike->pRider;
        memcpy(&pRider->nPrevZ, &pBike->nPrevZ, ENTITY_POSITION_BYTES);
        memcpy(&pRider->nZ, &pBike->nZ, ENTITY_POSITION_BYTES);
        pRider->pStepFromTile = pBike->pStepFromTile;
        pRider->pStepToTile = pBike->pStepToTile;
        pRider->nStepFromZ = pBike->nStepFromZ;
        pRider->nStepToZ = pBike->nStepToZ;
        *(RacerStateTriple *)&pRider->nPitch = *(RacerStateTriple *)&pBike->nPitch;
        *(RacerStateTriple *)&pRider->nSpeed = *(RacerStateTriple *)&pBike->nSpeed;
        *(RacerStateTriple *)&pRider->nVelForward = *(RacerStateTriple *)&pBike->nVelForward;
    }
}

extern int g_nFinishLinePosition;

// Declared above UpdateRacerPhysicsFrame; placing them lower moves its registers away from retail.
extern int g_anRacerNameLocaleIds[RACER_SLOT_COUNT], g_nGameRaceState;
void __fastcall SendRaceStateChange(DWORD dwValue, BYTE bCopName);

// UpdateRacerPhysicsFrame @ 0x00406890 -- __fastcall(ECX = rider).
// Mounted riders skip independent physics. Fallen locally owned riders publish their
// position before updating finish distance; the finish gate also runs while mounted.
// FUNCTION: ROADRASH 0x00406890
void __fastcall UpdateRacerPhysicsFrame(struct Rider *pRider)
{
    struct Racer *pBike;

    if (pRider->pBike->nMountState != BIKE_MOUNTED) {
        UpdatePassiveEntityMotion((struct Entity *)pRider);
        pBike = pRider->pBike;
        if (pBike->nRacerKind == RACER_KIND_PLAYER ||
            ((pBike->nRacerKind == RACER_KIND_OPPONENT || (g_pCopRacer && g_pCopRacer == pBike)) &&
             (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot))
            SyncRacerPosition((struct Entity *)pRider);
        pRider->nFinishDistance += pRider->nPrevZ - pRider->nZ;
        UpdateRacePosition(pRider);
    }
    if (pRider->pTile && g_nFinishLinePosition &&
        g_nFinishLinePosition <= pRider->nZ && !(pRider->bFlags & RACER_FLOW_FINISHED))
        MarkRacerFinished(pRider);
}

// SpawnCopRacer @ 0x00406b80 and its templates come after the BIKELEAVE
// functions below, as in the native link.

#include "ACTORNET.H"

// GLOBAL: ROADRASH 0x00464304
int g_nRejoinSpeedAheadPercent = 95;
// GLOBAL: ROADRASH 0x00464308
int g_nRejoinSpeedBehindPercent = 105;

// HandleRacerBikeLeaveWorld @ 0x00406940 -- __fastcall(ECX = bike, DL = reason).
// Reason zero dematerializes a non-player pair, saving its callbacks and rejoin
// speed. The cop instead retires offline or while fallen. Other reasons only
// clamp lateral position. Read-only image percentages are 95 ahead and 105 behind.
// FUNCTION: ROADRASH 0x00406940
void __fastcall HandleRacerBikeLeaveWorld(struct Racer *pBike, char bReason)
{
    struct Rider *pRider = pBike->pRider;
    int nSpeed;
    int nOffset;
    BYTE bFlags;

    if (!pBike->bInWorld) return;
    if (bReason) {
        if (pBike->nLane < -0xc8000) {
            pBike->nLane = -0xc8000;
            return;
        }
        if (pBike->nLane > 0xc8000) {
            pBike->nLane = 0xc8000;
        }
        return;
    }
    if (!pBike->nRacerKind) return;
    if (g_pCopRacer && g_pCopRacer->pRider == pRider) {
        if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
            if (pBike->nMountState) {
                DespawnCopRacer();
                return;
            }
        } else {
            DespawnCopRacer();
            return;
        }
    }
    pBike->nRejoinDelay = 0;
    if (pBike->nMountState) {
        if (pBike->nMountState == 1) {
            nSpeed = pRider->nSpeed;
            nSpeed = (nSpeed >> 9) + (nSpeed >> 12) + (nSpeed >> 7);
            pBike->nRejoinDelay = nSpeed / 32 * 60;
        }
        pBike->nRejoinDelay += abs(pBike->nZ - pRider->nZ) / 256 * 60;
        ResetRiderState(pBike);
    }
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        nOffset = pBike->bSlot * NETWORK_EJECTION_RECORDS * sizeof(RaceStatePacket);
        bFlags = ((BYTE *)g_abNetRecvEjection)[nOffset + 5];
        if (bFlags & 2) ((BYTE *)g_abNetRecvEjection)[nOffset + 5] = bFlags & ~2;
    }
    pBike->nHiddenSpeed = rr95_opponents_hidden_pace(rr95_native120_pace_speed(pBike));
    if (g_pPlayerRacer->nZ < pBike->nZ)
        pBike->nHiddenSpeed = g_nRejoinSpeedAheadPercent * pBike->nHiddenSpeed / 100;
    else
        pBike->nHiddenSpeed = g_nRejoinSpeedBehindPercent * pBike->nHiddenSpeed / 100;
    UpdateRacerReadyState(pBike, 0);
    pBike->pfnSavedDraw = pBike->pfnDraw;
    pBike->pfnSavedUpdate = pBike->pfnUpdate;
    pBike->pfnDraw = 0;
    pBike->pfnUpdate = 0;
    pBike->bFlags &= ~3;
    pRider->pfnSavedUpdate = pRider->pfnUpdate;
    pRider->pfnSavedDraw = pRider->pfnDraw;
    pRider->pfnUpdate = 0;
    pRider->pfnDraw = 0;
    pBike->pTile = 0;
    pRider->pTile = 0;
}


// ClampRiderToWorldEdge @ 0x00406b40 -- __fastcall(ECX = rider, DL = leave-world reason).
// The AI, human and cop rider templates store this in their pfnLeave callback slot.
// Reason zero is ignored; the bike's bInWorld ready byte gates both edge clamps.
// FUNCTION: ROADRASH 0x00406b40
void __fastcall ClampRiderToWorldEdge(struct Rider *pRider, char bReason)
{
    if (pRider->pBike->bInWorld && bReason) {
        if (pRider->nLane < -0xc8000) {
            pRider->nLane = -0xc8000;
            return;
        }
        if (pRider->nLane > 0xc8000) pRider->nLane = 0xc8000;
    }
}

#include "SAVEGAME.H"
#include "ANIMCHAN.H"
#include "CAMERAFRAME.H"


// Cop templates @ 0x00464310 / 0x00464378: 0x68 bytes each, not racer-sized arrays.
// The scalar tail is copied from the image.
// GLOBAL: ROADRASH 0x00464310
#if defined(_WIN64)
EntityTemplate g_adwCopBikeTemplate[1] = {
#else
DWORD g_adwCopBikeTemplate[26] = {
#endif
    3, 4, 4,                                // 0x00: flags, entity kind, update interval
#if defined(_WIN64)
    (RR95EntityDraw)DrawBikeSpritePasses,             // 0x0c
    (RR95EntityUpdate)UpdateBikeAnimation,              // 0x10
    (RR95EntityUpdate)UpdateRacerMovement,              // 0x14
    (RR95EntityLeave)HandleRacerBikeLeaveWorld,        // 0x18
#else
    (DWORD)DrawBikeSpritePasses,             // 0x0c
    (DWORD)UpdateBikeAnimation,              // 0x10
    (DWORD)UpdateRacerMovement,              // 0x14
    (DWORD)HandleRacerBikeLeaveWorld,        // 0x18
#endif
    300, 256, 130, 8, 37, (DWORD)-2560, 256, 74,   // 0x1c..0x3b
    4, 24, 7680, 64, 8960, 192, 256,        // 0x3c..0x57
#if defined(_WIN64)
    (RR95EntityUpdate)HandleBikeCollisionResponse,      // 0x58
#else
    (DWORD)HandleBikeCollisionResponse,      // 0x58
#endif
    1, 1, 0                                // 0x5c..0x67
};
// GLOBAL: ROADRASH 0x00464378
#if defined(_WIN64)
EntityTemplate g_adwCopRiderTemplate[1] = {
#else
DWORD g_adwCopRiderTemplate[26] = {
#endif
    0, 8, 4,                                // 0x00
#if defined(_WIN64)
    (RR95EntityDraw)DrawRiderSpriteAndHazardEffect,    // 0x0c
    (RR95EntityUpdate)UpdateRacerStateMachine,           // 0x10
    (RR95EntityUpdate)UpdateRacerPhysicsFrame,           // 0x14
    (RR95EntityLeave)ClampRiderToWorldEdge,             // 0x18
#else
    (DWORD)DrawRiderSpriteAndHazardEffect,    // 0x0c
    (DWORD)UpdateRacerStateMachine,           // 0x10
    (DWORD)UpdateRacerPhysicsFrame,           // 0x14
    (DWORD)ClampRiderToWorldEdge,             // 0x18
#endif
    300, 256, 130, 70, 37, (DWORD)-2560, 256, 74,   // 0x1c..0x3b
    0, 24, 6400, 16, 7680, 192, 25,          // 0x3c..0x57
#if defined(_WIN64)
    (RR95EntityUpdate)HandleRiderCollisionResponse,      // 0x58
#else
    (DWORD)HandleRiderCollisionResponse,      // 0x58
#endif
    1, 1, 0                                // 0x5c..0x67
};
// The RANDTRACK code below defines the eight cop-name locale ids after its second collision triple, as retail does.
extern int g_anCopNameLocaleIds[8];

// SpawnCopRacer @ 0x00406b80 -- __fastcall(ECX = track node, EDX = announcement value).
// Linked play announces the cop under the network lock instead of constructing it.
// Offline creation installs both complete templates, initializes relation rows and
// scales the cop's and player's attitude goals toward each other from player level and race place.
// SpawnCopRacer follows the BIKELEAVE functions, as in the native link; placed with the movement code
// above them it would land ahead of HandleRacerBikeLeaveWorld @ 0x00406940.
// FUNCTION: ROADRASH 0x00406b80
void __fastcall SpawnCopRacer(BYTE *pTrack, DWORD dwAnnouncement)
{
    struct Racer *pBike;
    struct RacerSpec *pState;
    struct Rider *pPlayerRider;
    signed char bIndex, bRow;
    int nPlace, nAdvantage, nOtherAdvantage, nRow;

    if (g_pCopRacer || rr95_cop_frequency_refuse()) return;
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        EnterCriticalSection(&g_RaceSyncLock);
        if (g_bHasJoinedNetwork) {
            if (!IsCopAnnouncementPending()) SendCopAnnouncement(dwAnnouncement);
        } else if (g_nGameRaceState != 4 && !IsCopAnnouncementPending()) {
            SetNetworkTransition(dwAnnouncement, GetCopNameIndex(), (BYTE)g_pPlayerRacer->bSlot);
            SendRaceStateChange(dwAnnouncement, GetCopNameIndex());
        }
        LeaveCriticalSection(&g_RaceSyncLock);
        return;
    }
    g_anRacerNameLocaleIds[9] = g_anCopNameLocaleIds[g_bCopNameIndex];
    if (++g_bCopNameIndex >= 8) g_bCopNameIndex = 0;
    pBike = (struct Racer *)CreateBikeRiderPair((BYTE *)g_adwCopBikeTemplate, (BYTE *)g_adwCopRiderTemplate,
                                   pTrack, 0, RACER_KIND_COP, RACER_COP_SLOT, RACER_COP_SLOT);
    if (!pBike) return;
    g_pCopRacer = pBike;
    rr95_field.apBikes[RR95_FIELD_COP] = pBike;
    rr95_field.apRiders[RR95_FIELD_COP] = pBike->pRider;
    pBike->nSpeed = 0;
    bIndex = 0;
    do {
        g_pCopRacer->pRider->pSpec->aanAttitude[bIndex][1] = g_pCopRacer->pRider->pSpec->aanAttitudeGoal[bIndex][1];
        ++bIndex;
    } while (bIndex < ATTITUDE_BIKERS);
    pState = g_pCopRacer->pRider->pSpec;
    pState->nMaxSpeed = pState->anMaxSpeedByLevel[g_abLocalPlayer[PLAYER_LEVEL]];
    pPlayerRider = g_pPlayerRacer->pRider;
    bRow = pPlayerRider->pSpec->bBikerId;
    nPlace = g_pPlayerRacer ? pPlayerRider->nPlace : RACER_COP_SLOT;
    if (nPlace >= 4) nAdvantage = 0;
    else nAdvantage = 4 - (g_pPlayerRacer ? pPlayerRider->nPlace : RACER_COP_SLOT);
    g_pCopRacer->pRider->pSpec->aanAttitudeGoal[bRow][2] =
        g_abLocalPlayer[PLAYER_LEVEL] * -6000 + (16 - nAdvantage) * 4000;
    g_pCopRacer->pRider->pSpec->aanAttitude[bRow][2] = g_pCopRacer->pRider->pSpec->aanAttitudeGoal[bRow][2];
    bRow = g_pCopRacer->pRider->pSpec->bBikerId;
    nPlace = g_pPlayerRacer ? g_pPlayerRacer->pRider->nPlace : RACER_COP_SLOT;
    if (nPlace >= 4) nAdvantage = 0;
    else nAdvantage = 4 - (g_pPlayerRacer ? g_pPlayerRacer->pRider->nPlace : RACER_COP_SLOT);
    nPlace = g_pPlayerRacer ? g_pPlayerRacer->pRider->nPlace : RACER_COP_SLOT;
    if (nPlace >= 4) nOtherAdvantage = 0;
    else nOtherAdvantage = 4 - (g_pPlayerRacer ? g_pPlayerRacer->pRider->nPlace : RACER_COP_SLOT);
    nRow = bRow;
    g_pPlayerRacer->pRider->pSpec->aanAttitudeGoal[nRow][2] = (16 - nAdvantage) * 2000 +
        ((16 - nOtherAdvantage) * 2000 - g_abLocalPlayer[PLAYER_LEVEL] * 3000) / 2 - g_abLocalPlayer[PLAYER_LEVEL] * 3000;
    g_pPlayerRacer->pRider->pSpec->aanAttitude[nRow][2] = g_pPlayerRacer->pRider->pSpec->aanAttitudeGoal[nRow][2]; rr95_cop_aggression_spawn();
}


#include "PENDINGCOP.H"
void LockNetworkState(void);

// HandleCopRacerAnnouncement @ 0x00406ee0 -- __fastcall(ECX = track, DL = cop name),
// source owner byte on stack, RET 4. Installs the network cop without advancing
// the local name cursor, then seeds its relation rows for every active remote rider.
// Successful construction requires a player bike, as the final relation writes
// dereference its rider unconditionally in the retail body.
// FUNCTION: ROADRASH 0x00406ee0
void __fastcall HandleCopRacerAnnouncement(BYTE *pTrack, char bName, BYTE bSource)
{
    struct Racer *pBike;
    struct RacerSpec *pState;
    struct Rider *pPlayerRider;
    signed char bIndex, bRow;
    int nActive, nPlace, nAdvantage, nOtherAdvantage, nRow;

    if (g_pCopRacer) {
        ReleaseCopRacer();
        LockNetworkState();
    }
    g_anRacerNameLocaleIds[9] = g_anCopNameLocaleIds[bName];
    pBike = CreateBikeRiderPair((BYTE *)g_adwCopBikeTemplate, (BYTE *)g_adwCopRiderTemplate,
                                   pTrack, 0, RACER_KIND_COP, RACER_COP_SLOT, RACER_COP_SLOT);
    if (!pBike) return;
    nActive = GetNetworkClientCount();
    g_pCopRacer = pBike;
    g_apRacers.apBikes[RACER_COP_SLOT] = pBike;
    g_apRacers.apRiders[RACER_COP_SLOT] = pBike->pRider;
    UpdateRacerReadyState(pBike, 1);
    g_abNetworkRacerOwner[g_pCopRacer->bSlot] = (signed char)bSource;
    g_pCopRacer->nSpeed = 0;
    bIndex = 0;
    do {
        pState = ATTITUDE_ROW(g_pCopRacer->pRider->pSpec, bIndex * ATTITUDE_ROW_BYTES);
        pState->aanAttitude[0][1] = pState->aanAttitudeGoal[0][1];
        ++bIndex;
    } while (bIndex < 10);
    pState = g_pCopRacer->pRider->pSpec;
    pState->nMaxSpeed = pState->anMaxSpeedByLevel[g_abLocalPlayer[PLAYER_LEVEL]];
    for (bIndex = 0; bIndex < nActive; ++bIndex) {
        if (g_apRacers.apBikes[bIndex] && IsNetworkClientRacing(g_apRacers.apBikes[bIndex]->bSlot) &&
            g_apRacers.apBikes[bIndex]->nRacerKind == RACER_KIND_REMOTE) {
            nPlace = g_pPlayerRacer ? g_pPlayerRacer->pRider->nPlace : RACER_COP_SLOT;
            if (nPlace >= 4) nAdvantage = 0;
            else nAdvantage = 4 - (g_pPlayerRacer ? g_pPlayerRacer->pRider->nPlace : RACER_COP_SLOT);
            nRow = g_apRacers.apBikes[bIndex]->pRider->pSpec->bBikerId * ATTITUDE_ROW_BYTES;
            ATTITUDE_ROW(g_pCopRacer->pRider->pSpec, nRow)->aanAttitudeGoal[0][2] =
                g_abLocalPlayer[PLAYER_LEVEL] * -6000 + (16 - nAdvantage) * 4000;
            nRow = g_apRacers.apBikes[bIndex]->pRider->pSpec->bBikerId * ATTITUDE_ROW_BYTES;
            pState = ATTITUDE_ROW(g_pCopRacer->pRider->pSpec, nRow);
            pState->aanAttitude[0][2] = pState->aanAttitudeGoal[0][2];
        }
    }
    pPlayerRider = g_pPlayerRacer->pRider;
    bRow = pPlayerRider->pSpec->bBikerId;
    nPlace = g_pPlayerRacer ? pPlayerRider->nPlace : RACER_COP_SLOT;
    if (nPlace >= 4) nAdvantage = 0;
    else nAdvantage = 4 - (g_pPlayerRacer ? pPlayerRider->nPlace : RACER_COP_SLOT);
    nRow = bRow * ATTITUDE_ROW_BYTES;
    ATTITUDE_ROW(g_pCopRacer->pRider->pSpec, nRow)->aanAttitudeGoal[0][2] =
        g_abLocalPlayer[PLAYER_LEVEL] * -6000 + (16 - nAdvantage) * 4000;
    pState = ATTITUDE_ROW(g_pCopRacer->pRider->pSpec, nRow);
    pState->aanAttitude[0][2] = pState->aanAttitudeGoal[0][2];
    bRow = g_pCopRacer->pRider->pSpec->bBikerId;
    nPlace = g_pPlayerRacer ? g_pPlayerRacer->pRider->nPlace : RACER_COP_SLOT;
    if (nPlace >= 4) nAdvantage = 0;
    else nAdvantage = 4 - (g_pPlayerRacer ? g_pPlayerRacer->pRider->nPlace : RACER_COP_SLOT);
    nPlace = g_pPlayerRacer ? g_pPlayerRacer->pRider->nPlace : RACER_COP_SLOT;
    if (nPlace >= 4) nOtherAdvantage = 0;
    else nOtherAdvantage = 4 - (g_pPlayerRacer ? g_pPlayerRacer->pRider->nPlace : RACER_COP_SLOT);
    nRow = bRow * ATTITUDE_ROW_BYTES;
    ATTITUDE_ROW(g_pPlayerRacer->pRider->pSpec, nRow)->aanAttitudeGoal[0][2] = (16 - nAdvantage) * 2000 +
        ((16 - nOtherAdvantage) * 2000 - g_abLocalPlayer[PLAYER_LEVEL] * 3000) / 2 - g_abLocalPlayer[PLAYER_LEVEL] * 3000;
    pState = ATTITUDE_ROW(g_pPlayerRacer->pRider->pSpec, nRow);
    pState->aanAttitude[0][2] = pState->aanAttitudeGoal[0][2];
}

// ProcessNetworkTransition @ 0x004329b0 lives in COPPENDING.C at its later native
// code position. The announcement handler above remains in the early cop block.

#include "GAMEEVENT.H"
#include "TRAFFICCONTROL.H"


// ReleaseCopRacer @ 0x00407310 -- __cdecl; releases ownership before marking the paired entities.
// The two cleared addresses are slot 15 of the existing bike/rider tables, not private globals.
// FUNCTION: ROADRASH 0x00407310
void ReleaseCopRacer(void)
{
    WORD wMask = 1;
    BYTE *pId;
    int nPlayer;

    if (g_pCopRacer) {
        QueueAudioEvent(AUDIO_EVENT_COP_SIREN, 0, 0);
        nPlayer = g_pPlayerRacer->bSlot;
        pId = (BYTE *)&g_pCopRacer->bSlot;
        wMask <<= *pId;
        g_awClientInWorldMasks[nPlayer] &= ~wMask;
        g_abNetworkRacerOwner[(signed char)*pId] = -1;
        ScheduleEntityPoolReturn((struct Entity *)g_pCopRacer->pRider);
        ScheduleEntityPoolReturn((struct Entity *)g_pCopRacer);
        g_pCopRacer = 0;
        rr95_field.apRiders[RR95_FIELD_COP] = 0;
        rr95_field.apBikes[RR95_FIELD_COP] = 0;
        SetCopReleasePending(0);
        ClearCopInWorldBits();
    }
}

// DespawnCopRacer @ 0x004073a0 -- __cdecl; offline retirement deliberately leaves ownership flags alone.
// FUNCTION: ROADRASH 0x004073a0
void DespawnCopRacer(void)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        ReleaseCopRacer();
        LockNetworkState();
        PublishCopState();
        return;
    }
    if (g_pCopRacer) {
        QueueAudioEvent(AUDIO_EVENT_COP_SIREN, 0, 0);
        ScheduleEntityPoolReturn((struct Entity *)g_pCopRacer->pRider);
        ScheduleEntityPoolReturn((struct Entity *)g_pCopRacer);
        g_pCopRacer = 0;
        rr95_field.apRiders[RR95_FIELD_COP] = 0;
        rr95_field.apBikes[RR95_FIELD_COP] = 0;
    }
}



void __fastcall LocalRiderDistanceStub(BYTE *pRacer); // 0x0043ca90

// CalculateRacerFinishDistance @ 0x00407410 -- __fastcall(ECX = rider), distance in EAX.
// Once g_nFinishLinePosition is set, a rider on a tile (pTile) gets it minus its nZ.
// Otherwise walk the node graph from its tile's road node (or, without a tile, the
// bike's pCourseNode/nCourseOffset) summing lengths until a node's SGS segment has a finish offset;
// an unknown link type returns 0x7fffffff without storing. Result goes to nFinishDistance.
// FUNCTION: ROADRASH 0x00407410
int __fastcall CalculateRacerFinishDistance(struct Rider *pRacer)
{
    struct TileNode *pNode;
    DWORD dwSub;
    int nDist;
    int nOffset;

    if (g_nFinishLinePosition) {
        if (pRacer->pTile) {
            nDist = g_nFinishLinePosition - pRacer->nZ;
            goto store;
        }
    } else if (pRacer->pTile) {
        pNode = (struct TileNode *)((struct RoadTile *)pRacer->pTile)->pNode;
        dwSub = ((struct RoadTile *)pRacer->pTile)->nNodePosition;
        goto walk;
    }
    pNode = (struct TileNode *)pRacer->pBike->pCourseNode;
    dwSub = pRacer->pBike->nCourseOffset;
walk:
    {
        if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
            dwSub = ((pRacer->nZ - GetCameraScrollBase(pRacer->pBike)) ^ dwSub) & 0xffffff00 ^
                    (pRacer->nZ - GetCameraScrollBase(pRacer->pBike));
        } else {
            dwSub ^= (pRacer->nZ ^ dwSub) & 0xff;
        }
        nDist = -(int)dwSub;
        while (!(nOffset = pNode->pSegment->nFinishOffset)) {
            nDist += pNode->nLength << 8;
            pNode = pNode->apLink[0];
            switch (pNode->nType) {
            case 0:
                break;
            case 1:
                pNode = pNode->apLink[pNode->abBranch[0]];
                break;
            case 2:
                pNode = pNode->pTrunk;
                break;
            default:
                return 0x7fffffff;
            }
        }
        nDist += nOffset << 8;
    }
store:
    pRacer->nFinishDistance = nDist;
    if (!pRacer->pBike->nRacerKind ||
        ((pRacer->pBike->nRacerKind == 1 ||
          (g_pCopRacer && g_pCopRacer == pRacer->pBike)) &&
         g_abNetworkRacerOwner[pRacer->pBike->bSlot] == g_pPlayerRacer->bSlot)) {
        LocalRiderDistanceStub((BYTE *)pRacer);
    }
    return nDist;
}

// UpdateRacerFinishDistance @ 0x00407540 -- __fastcall(ECX = rider).
// Five-byte tail JMP into CalculateRacerFinishDistance; callers use the thunk address.
// FUNCTION: ROADRASH 0x00407540
int __fastcall UpdateRacerFinishDistance(struct Rider *pRacer)
{
    return CalculateRacerFinishDistance(pRacer);
}

// CalculateRacerPosition @ 0x00407550 -- __fastcall(ECX = rider), position in EAX.
// 0x0040755c is inside this function. Shared fork bits compare absolute road
// position; other forks and off-world rivals compare accumulated distance.
// The player refreshes after four entity ticks, other riders after sixty.
// FUNCTION: ROADRASH 0x00407550
int __fastcall CalculateRacerPosition(struct Rider *pRider)
{
    int nPosition = 1;
#if defined(_WIN64)
    BYTE bFork = pRider->pTile ? ((struct RoadTile *)pRider->pTile)->bLaneFlags : 0;
#else
    BYTE bFork = pRider->pTile[0x36];
#endif
    int nDistance = pRider->nFinishDistance;
    int nRemaining = rr95_opponents_count(g_nMaxRacerCount);
    struct Rider **ppRival = rr95_field.apRiders;
    struct Rider *pRival;

    while (--nRemaining) {
        pRival = *ppRival++;
        if (pRival) {
#if defined(_WIN64)
            if (pRival->pTile && (((struct RoadTile *)pRival->pTile)->bLaneFlags & bFork & 3)) {
#else
            if (pRival->pTile && (pRival->pTile[0x36] & bFork & 3)) {
#endif
                if (pRival->nZ > pRider->nZ) ++nPosition;
            } else if (pRival->nFinishDistance < nDistance) {
                ++nPosition;
            }
        }
    }
    pRider->nPlace = nPosition;
    if (pRider->pBike == g_pPlayerRacer) {
        pRider->nPlaceRefresh = pRider->nLastFrame + 4;
        return nPosition;
    }
    pRider->nPlaceRefresh = pRider->nLastFrame + 60;
    return nPosition;
}

// UpdateRacePosition @ 0x004075f0 -- __fastcall(ECX = rider), position in EAX.
// The deadline comparison is signed, including wrap across the high bit.
// FUNCTION: ROADRASH 0x004075f0
int __fastcall UpdateRacePosition(struct Rider *pRider)
{
    if (pRider->nPlaceRefresh <= pRider->nLastFrame) return CalculateRacerPosition(pRider);
    return pRider->nPlace;
}

// The pace-delta tables near the top of the file keep the behind deltas after the ahead deltas, in retail order.

// AdjustRacerPacingByPlace @ 0x00407610 -- __cdecl; called after entity sorting/collisions.
// No countdown update: every 60 ticks it adjusts the bike's nHiddenSpeed for up to three
// eligible racers ahead and behind the player. Place is one-based, table zero-based.
// FUNCTION: ROADRASH 0x00407610
void AdjustRacerPacingByPlace(void)
{
    struct Rider **apByPlace = rr95_opponents_by_place();
    struct Rider *pRider;
    struct Racer *pBike;
#if defined(_WIN64)
    const struct TileNode *pNode, *pPlayerNode;
#else
    BYTE *pNode;
#endif
    int bIndex, bPlayerPlace, bPlace, bCount;
    int bEligible;
    int *pTimer;

    if ((DWORD)g_nNextPaceFrame > g_dwFrameCounter || !g_pPlayerRacer) return;
    bPlayerPlace = rr95_opponents_place(g_pPlayerRacer->pRider->nPlace - 1);
    g_nNextPaceFrame = g_dwFrameCounter + 60;
    bIndex = 0;
    do {
        apByPlace[bIndex] = 0;
        ++bIndex;
    } while (bIndex < rr95_field.nSlots);
    bIndex = 0;
    do {
        pBike = rr95_field.apBikes[bIndex];
        if (pBike && !pBike->bInWorld) {
            pNode = pBike->pCourseNode;
#if defined(_WIN64)
            pPlayerNode = g_pPlayerRacer->pCourseNode;
            bEligible = pNode && pPlayerNode && pNode->pSegment && pPlayerNode->pSegment &&
                        ((pNode->dwFlags & pPlayerNode->dwFlags & 0xc0) ||
                         pNode->pSegment->pFork != pPlayerNode->pSegment->pFork);
#else
            if (*(DWORD *)(pNode + 4) & *(DWORD *)((BYTE *)g_pPlayerRacer->pCourseNode + 4) & 0xc0) bEligible = 1;
            else bEligible = *(int *)(*(BYTE **)(pNode + 0x10) + 0x20) !=
                             *(int *)(*(BYTE **)((BYTE *)g_pPlayerRacer->pCourseNode + 0x10) + 0x20);
#endif
            if (bEligible) {
                pRider = rr95_field.apRiders[bIndex];
                if (pRider->nPlace > 0 && pRider->nPlace <= rr95_field.nSlots)
                    apByPlace[pRider->nPlace - 1] = pRider;
            }
        }
        ++bIndex;
    } while (bIndex < rr95_field.nSlots);
    bCount = 0;
    bPlace = bPlayerPlace - 1;
    while (bPlace >= 0) {
        pRider = apByPlace[bPlace];
        if (pRider) {
            pRider->pBike->nHiddenSpeed += g_anPaceDeltaAhead[bCount];
            pTimer = &pRider->pBike->nHiddenSpeed;
            if (*pTimer < 3000) *pTimer = 3000;
            if (++bCount >= 3) break;
        }
        --bPlace;
    }
    bCount = 0;
    ++bPlayerPlace;
    while (bPlayerPlace < rr95_field.nSlots) {
        pRider = apByPlace[bPlayerPlace];
        if (pRider) {
            pRider->pBike->nHiddenSpeed += g_anPaceDeltaBehind[bCount];
            pTimer = &pRider->pBike->nHiddenSpeed;
            if (*pTimer > 30000) *pTimer = 30000;
            if (++bCount >= 3) break;
        }
        ++bPlayerPlace;
    }
}

#include "BIKEBOX.H"

// The half-extents and the following image words form complete, eight-aligned
// records, not separate twelve-byte arrays needing a four-aligned allocation.
// BIKEDAMAGE's crash code reads the first three fields; both callback words stay relocatable.
// GLOBAL: ROADRASH 0x004643e0
BikeCollisionShape g_BikeCollisionShape = {
    0x1e00, 0x40, 0x2300, {0xc0, 0x100}, HandleBikeCollisionResponse
};
// GLOBAL: ROADRASH 0x004643f8
BikeCollisionShape g_ThrownBikeCollisionShape = {
    0x1e00, 0x40, 0x800, {0xc0, 0x100}, HandleBikeCollisionResponse
};

// Retail keeps NETCOP's police-name locale ids right after the second record.
// SpawnCopRacer @ 0x00406b80 and NETCOP's announcement handler index them by the cop-name cursor.
// GLOBAL: ROADRASH 0x00464410
int g_anCopNameLocaleIds[8] = {350, 351, 352, 353, 354, 355, 356, 357};

#include "ATTACKANIM.H"

// The map follows the cop-name locale ids here: AISTATE.C reads it, and this
// file's link position keeps the map at its address.
// Fallback entries and the six combat rows share one contiguous image, ending at 0x00464558.
// GLOBAL: ROADRASH 0x00464430
int g_anRiderAnimMap[ANIMATION_MAP_WORDS] = {
    2, 2, 2, 2, 2, 2, 2, 2, 2, 9,
    16, 17, 16, 17, 16, 17, 16, 17, 16, 17,
    16, 17, 16, 17, 16, 17, 16, 17, 28, 28,
    28, 28, 28, 33, 28, 33, 37, 37, 37, 33,
    33, 33, 33, 48, 48, 48, 46, 46, 48, 48,
    22, 16, 10, 26, 24, 18, 12, 26,
    23, 17, 11, 27, 25, 19, 13, 27,
    22, 20, 14, 26, 23, 21, 15, 27
};

#include "TILECORE.H"

extern struct TileNode *g_pCourseTree;

// SearchTrackSegmentTree @ 0x004077b0 -- __fastcall(ECX = track node, EDX = zero-based segment id).
// Split branches are searched left-first. Merge nodes resume from pTrunk; terminal nodes return null.
// FUNCTION: ROADRASH 0x004077b0
struct TileNode *__fastcall SearchTrackSegmentTree(struct TileNode *pTrack, int nId);

// FindNextTrackSegment @ 0x00407820 -- __fastcall(ECX = current track, EDX = id), bike on stack, RET 4.
// The stack argument is unused in retail; UpdateRacerMovement still pushes it.
// FUNCTION: ROADRASH 0x00407820
struct TileNode *__fastcall FindNextTrackSegment(struct TileNode *pTrack, int nId, struct Racer *pBike)
{
    struct TileNode *pFound = pTrack;

    if (pFound->pSegment->nId - nId != 1) {
        pFound = pFound->apLink[0];
        if (pFound->nType || pFound->pSegment->nId - nId != 1)
            pFound = SearchTrackSegmentTree(g_pCourseTree, nId);
    }
    return pFound;
}


// FindCopInBustRange @ 0x00407860 -- __fastcall(ECX = bike); searches rider nodes behind, then ahead at half range.
// Only the actual cop's mounted rider qualifies; each search resumes from the last node it returned.
// FUNCTION: ROADRASH 0x00407860
struct Racer *__fastcall FindCopInBustRange(struct Racer *pBike)
{
    BYTE bAhead = 0;
    struct Rider *pNode = pBike->pRider;
    int nRange = 0xa00;

    while (bAhead <= 1) {
        while ((pNode = (struct Rider *)FindEntityOfKindAheadOrBehind((struct Entity *)pNode, 8, (char)bAhead, nRange)) != 0) {
            if (g_pCopRacer && g_pCopRacer->pRider == pNode &&
                !pNode->pBike->nMountState) {
                if (pBike->bFlags & RACER_FLAG_10) return 0;
                return pNode->pBike;
            }
        }
        ++bAhead;
        nRange /= 2;
        pNode = pBike->pRider;
    }
    return 0;
}

#include "SPECDATA.H"
#include "TILESTREAM.H"

// RacerSpec.anMaxSpeedByLevel, as an index into a spec's dwords, and its length.
#define SPEC_MAX_SPEED_DWORD 111
#define SPEC_MAX_SPEED_LEVELS 5

extern DWORD g_adwJitteredRacerSpecs[JITTERED_SPEC_COUNT * RACER_SPEC_DWORDS + 2];
extern BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES];

// InitializeRacerSpecs @ 0x004078f0 -- __cdecl; ten templates and six jittered copies.
// The five adjusted dwords are the record's anMaxSpeedByLevel, with signed GetRandomInt() % 13 - 6.
// FUNCTION: ROADRASH 0x004078f0
void InitializeRacerSpecs(void)
{
#if defined(_WIN64)
    extern BYTE g_abRiderStatsTable[1024];
    rr95_initialize_racer_data(g_abRacerSpecTemplate, g_abRiderStatsTable, GetRandomInt);
#else
    int nOffset = 0;
    DWORD *pRecord;
    int nBase;
    do {
        memcpy(g_abBikeSpecDataTable + nOffset, g_abRacerSpecTemplate + nOffset, RACER_SPEC_BYTES);
        nOffset += RACER_SPEC_BYTES;
    } while (nOffset < RACER_SPEC_COUNT * RACER_SPEC_BYTES);

    pRecord = g_adwJitteredRacerSpecs;
    nBase = 0;
    do {
        char nField;
        memcpy(pRecord, g_abRacerSpecTemplate, RACER_SPEC_BYTES);
        nField = 0;
        do {
            g_adwJitteredRacerSpecs[SPEC_MAX_SPEED_DWORD + nBase + nField] += GetRandomInt() % 13 - 6;
            ++nField;
        } while (nField < SPEC_MAX_SPEED_LEVELS);
        nBase += RACER_SPEC_DWORDS;
        pRecord += RACER_SPEC_DWORDS;
    } while (pRecord < g_adwJitteredRacerSpecs + JITTERED_SPEC_COUNT * RACER_SPEC_DWORDS);
#endif
}

int __fastcall ReleaseGameResources(int nCode);           // 0x00448080

void __fastcall StartRiderAttack(struct Racer *pBike, struct Entity *pTarget, BYTE bBackhand);

// SetupOpponentAI @ 0x00407990 -- __fastcall(ECX = rider, EDX = AI style), stack = road x, racer index, RET 8.
// Binds the racer's 0x204-byte spec record, a private pooled copy in a network race.
// Racers 9..14 take the jittered copies and stamp their index plus one; 15 is the cop's record.
// FUNCTION: ROADRASH 0x00407990
void __fastcall SetupOpponentAI(struct Rider *pRider, int nStyle, int nRoadX, char bRacer)
{
    pRider->pOwnedSpec = 0;
    pRider->pOwnedStats = 0;
    if (bRacer < 9) {
        if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
#if defined(_WIN64)
            pRider->pOwnedSpec = (struct RacerSpec *)PoolAlloc(sizeof(*pRider->pOwnedSpec));
#else
            pRider->pOwnedSpec = (struct RacerSpec *)PoolAlloc(RACER_SPEC_BYTES);
#endif
            if (pRider->pOwnedSpec) {
#if defined(_WIN64)
                *pRider->pOwnedSpec = rr95_racer_specs[(unsigned char)bRacer];
#else
                memcpy(pRider->pOwnedSpec, (struct RacerSpec *)g_abBikeSpecDataTable + bRacer, RACER_SPEC_BYTES);
#endif
                pRider->pSpec = pRider->pOwnedSpec;
            } else {
                ReleaseGameResources(-1);
            }
        } else {
#if defined(_WIN64)
            pRider->pSpec = &rr95_racer_specs[(unsigned char)bRacer];
#else
            pRider->pSpec = (struct RacerSpec *)g_abBikeSpecDataTable + bRacer;
#endif
        }
    } else if (bRacer == RACER_COP_SLOT) {
#if defined(_WIN64)
        pRider->pSpec = &rr95_racer_specs[9];
#else
        pRider->pSpec = (struct RacerSpec *)g_abBikeSpecDataTable + 9;
#endif
    } else {
#if defined(_WIN64)
        pRider->pSpec = &rr95_jittered_specs[bRacer - 9];
#else
        pRider->pSpec = (struct RacerSpec *)g_adwJitteredRacerSpecs + (bRacer - 9);
#endif
        pRider->pSpec->bBikerId = bRacer + 1;
    }
    pRider->pSpec->bLaneMode = (BYTE)nStyle;
    pRider->pSpec->nRoadX = nRoadX;
}

enum { BIKE_STATE_THROWN = 1, BIKE_STATE_FALLEN = 2 };
enum { BIKE_ANIM_FALL_FIRST = 44, BIKE_ANIM_FALL_RANDOM = 46, BIKE_ANIM_REST = 48 };

char __fastcall SetRacerAnimation(AnimChannel *pChannel, signed char bSequence);
char __fastcall SetRacerNextAnimation(AnimChannel *pChannel, signed char bSequence);

// UpdateBikeAnimation @ 0x00407a90 -- __fastcall(ECX = bike).
// Mounted bikes expose the short collision-overlay frame, without ticking the
// channel. Fallen bikes replay remote physics only under the ownership gate.
// FUNCTION: ROADRASH 0x00407a90
void __fastcall UpdateBikeAnimation(struct Racer *pBike)
{
    AnimChannel *pChannel = (AnimChannel *)&pBike->dwAnimCans;
    struct Rider *pRider = pBike->pRider;
    DWORD dwElapsed;
    int nSequence;

    if (g_pPlayerRacer == pBike) UpdateNitroBoost(pBike);
    if (pBike->nMountState != BIKE_STATE_FALLEN && pBike->nMountState != BIKE_STATE_THROWN) {
        pChannel->pFrame = 0;
        if (pRider->bContactFrame) {
            if ((pBike->nZ >> 8) == pRider->nContactTile &&
                (dwElapsed = (DWORD)pBike->nLastFrame - pRider->dwContactTime) < 12) {
                pRider->bContactFrame = (BYTE)(dwElapsed >> 2) + 1;
            } else {
                pRider->bContactFrame = 0;
            }
        }
        pChannel->bFrame = pRider->bContactFrame;
        return;
    }
    if (pBike->nRacerKind == RACER_KIND_REMOTE ||
        ((pBike->nRacerKind == 1 || (g_pCopRacer && g_pCopRacer == pBike)) &&
         !((pBike->nRacerKind == 1 || (g_pCopRacer && g_pCopRacer == pBike)) &&
           g_abNetworkRacerOwner[pBike->bSlot] == g_pPlayerRacer->bSlot) &&
         g_abNetworkRacerOwner[pBike->bSlot] != -1)) {
        SteerRemoteRacer((struct Entity *)pBike);
    }
    if (!pBike->nSpeed) {
        SetRacerAnimation(pChannel, BIKE_ANIM_REST);
        TickAnimSequenceState(pChannel);
        return;
    }
    nSequence = (signed char)pChannel->bSeq;
    if (nSequence < BIKE_ANIM_FALL_FIRST || nSequence > BIKE_ANIM_REST) {
        SetRacerAnimation(pChannel, (signed char)(!(GetRandomInt() & 1) + BIKE_ANIM_FALL_RANDOM));
        SetRacerNextAnimation(pChannel, BIKE_ANIM_FALL_FIRST);
    }
    TickAnimSequenceState(pChannel);
}

void __fastcall UpdateOpponentBehavior(struct Racer *pBike);

// UpdateRacerStateMachine @ 0x00407bd0 -- __fastcall(ECX = rider); handlers receive the owner bike in ECX.
// The signed state byte indexes both the callback table and its timer. Fallen
// non-thrown riders receive two health increments; do not collapse them into one.
// FUNCTION: ROADRASH 0x00407bd0
void __fastcall UpdateRacerStateMachine(struct Rider *pRider)
{
    struct Racer *pBike = pRider->pBike;
    struct RacerSpec *pState = pRider->pSpec;
    struct RiderStats *pStats, *pFallStats;
    int nKind, nState;

    if (g_pCopRacer && g_pCopRacer->pRider == pRider) {
        if (pBike->nMountState == BIKE_MOUNTED)
            QueueAudioEvent(AUDIO_EVENT_COP_SIREN, (DWORD *)&pRider->nZ, (DWORD *)&pRider->nSpeed);
        else QueueAudioEvent(AUDIO_EVENT_COP_SIREN, 0, 0);
    }
    nKind = pBike->nRacerKind;
    if (nKind == RACER_KIND_REMOTE ||
        ((nKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
         !((nKind == RACER_KIND_OPPONENT || (g_pCopRacer && pBike == g_pCopRacer)) &&
           (BYTE)g_abNetworkRacerOwner[pBike->bSlot] == (BYTE)g_pPlayerRacer->bSlot) &&
         (BYTE)g_abNetworkRacerOwner[pBike->bSlot] != 0xff))
        SteerRemoteRacer((struct Entity *)pRider);
    SelectRacerState(pBike);
    g_apRacerStateHandlers[(signed char)pState->nState](pBike);
    nState = (signed char)pState->nState;
    pState->anStateTicks[nState] += pRider->nElapsed;
    pState->nBehaviorTicks = pRider->nElapsed + pState->nBehaviorTicks;
    if (pState->nBehaviorTicks >= 60) UpdateOpponentBehavior(pBike);
    if (pBike->nMountState != BIKE_THROWN) {
        pStats = pBike->pRider->pStats;
        if (pStats->nHealth < pStats->nHealthCap) {
            pStats->nHealth += pBike->nElapsed;
            if (pStats->nHealth > pStats->nHealthCap)
                pStats->nHealth = pStats->nHealthCap;
        }
    }
    if (pBike->nMountState != BIKE_MOUNTED && pBike->nMountState != BIKE_THROWN) {
        pFallStats = pBike->pRider->pStats;
        if (pFallStats->nHealth < pFallStats->nHealthCap) {
            pFallStats->nHealth = pBike->nElapsed + pFallStats->nHealth;
            if (pFallStats->nHealth > pFallStats->nHealthCap)
                pFallStats->nHealth = pFallStats->nHealthCap;
        }
    }
    UpdateRiderPoseAnimation(pBike);
}

DWORD __fastcall TakeReceivedRacerInput(struct Racer *pBike);
char __fastcall IsAttackAnimPlaying(struct Racer *pBike);
struct Entity *__fastcall FindCombatTarget(struct Racer *pBike);
void __fastcall ProcessCombatInteraction(struct Racer *pBike);

enum {
    OPPONENT_COMMAND_SWING = 0x20, OPPONENT_COMMAND_KICK = 0x40,
    OPPONENT_COMMAND_BACKHAND = 0x80, OPPONENT_COMMAND_ATTACK = 0xe0,
    OPPONENT_ANIM_CHAIN_FIRST = 10, OPPONENT_ANIM_CHAIN_LAST = 13,
    OPPONENT_ANIM_LEFT_CLUB_BACKHAND = 18, OPPONENT_ANIM_RIGHT_CLUB_BACKHAND = 19,
    OPPONENT_ANIM_LEFT_PUNCH_BACKHAND = 24, OPPONENT_ANIM_RIGHT_PUNCH_BACKHAND = 25
};

// UpdateRemoteRider @ 0x00407d40 -- __fastcall(ECX = rider).
// Replays queued network controls through the physics/combat chain. A fallen
// owner delegates to the full state machine after the initial health update.
// The mounted path repeats the health updates after combat.
// FUNCTION: ROADRASH 0x00407d40
void __fastcall UpdateRemoteRider(struct Rider *pRider)
{
    AnimChannel *pChannel = (AnimChannel *)&pRider->dwAnimCans;
    struct Racer *pBike = pRider->pBike;
    struct RacerSpec *pState = pRider->pSpec;
    struct RiderStats *pStats;
    DWORD dwInput;
    signed char bSequence;

    if (pBike->nMountState != BIKE_THROWN) {
        pStats = pBike->pRider->pStats;
        if (pStats->nHealth < pStats->nHealthCap) {
            pStats->nHealth = pBike->nElapsed + pStats->nHealth;
            if (pStats->nHealth > pStats->nHealthCap)
                pStats->nHealth = pStats->nHealthCap;
        }
    }
    if (pBike->nMountState != BIKE_MOUNTED) {
        UpdateRacerStateMachine(pRider);
        return;
    }
    SteerRemoteRacer((struct Entity *)pRider);
    if (pBike->nMountState == BIKE_MOUNTED) {
        dwInput = TakeReceivedRacerInput(pBike); rr95_taunt_remote(pBike, dwInput);
        if (!IsAttackAnimPlaying(pBike) && (dwInput & OPPONENT_COMMAND_ATTACK)) {
            pRider->nAttack = (dwInput & OPPONENT_COMMAND_KICK) ? 3 : pRider->nWeapon;
            StartRiderAttack(pBike, FindCombatTarget(pBike),
                             (BYTE)((dwInput & OPPONENT_COMMAND_BACKHAND) != 0));
        }
        bSequence = pChannel->bSeq;
        if (bSequence == OPPONENT_ANIM_CHAIN_FIRST || bSequence == OPPONENT_ANIM_CHAIN_FIRST + 1 ||
            bSequence == OPPONENT_ANIM_CHAIN_LAST - 1 || bSequence == OPPONENT_ANIM_CHAIN_LAST) {
            if (!(dwInput & (OPPONENT_COMMAND_SWING | OPPONENT_COMMAND_BACKHAND)))
                SetRiderAnimNext(pChannel, -1);
            else SetRiderAnimNext(pChannel, bSequence);
        } else if ((dwInput & OPPONENT_COMMAND_BACKHAND) && !(dwInput & OPPONENT_COMMAND_KICK) &&
                   (bSequence == OPPONENT_ANIM_LEFT_CLUB_BACKHAND || bSequence == OPPONENT_ANIM_RIGHT_CLUB_BACKHAND ||
                    bSequence == OPPONENT_ANIM_LEFT_PUNCH_BACKHAND || bSequence == OPPONENT_ANIM_RIGHT_PUNCH_BACKHAND)) {
            StartRiderAttack(pBike, FindCombatTarget(pBike), 1);
        }
        if (IsAttackAnimPlaying(pBike)) ProcessCombatInteraction(pBike);
    }
    pState->anStateTicks[(signed char)pState->nState] += pRider->nElapsed;
    pState->nBehaviorTicks += pRider->nElapsed;
    if (pState->nBehaviorTicks >= 60) UpdateOpponentBehavior(pBike);
    if (pBike->nMountState != BIKE_THROWN) {
        pStats = pBike->pRider->pStats;
        if (pStats->nHealth < pStats->nHealthCap) {
            pStats->nHealth = pBike->nElapsed + pStats->nHealth;
            if (pStats->nHealth > pStats->nHealthCap)
                pStats->nHealth = pStats->nHealthCap;
        }
    }
    if (pBike->nMountState != BIKE_MOUNTED && pBike->nMountState != BIKE_THROWN) {
        pStats = pBike->pRider->pStats;
        if (pStats->nHealth < pStats->nHealthCap) {
            pStats->nHealth = pBike->nElapsed + pStats->nHealth;
            if (pStats->nHealth > pStats->nHealthCap)
                pStats->nHealth = pStats->nHealthCap;
        }
    }
    UpdateRiderPoseAnimation(pBike);
}

extern BYTE g_bPlayerFinishPlace;
int __fastcall AbsDifference(int nA, int nB);

enum {
    POSE_FAR = 1, POSE_RIDE = 2, POSE_TUCK = 3, POSE_WHEELIE = 4,
    POSE_CELEBRATE = 5, POSE_ONE_ARM = 6, POSE_STOP = 8,
    POSE_TUMBLE = 28, POSE_SLIDE = 29, POSE_ROLL_A = 30, POSE_ROLL_B = 31,
    POSE_ROLL_C = 32, POSE_THROWN = 33, POSE_LAND = 34, POSE_COMBAT_THROWN = 35,
    POSE_FALL_STOP = 36, POSE_WAIT = 37, POSE_AIRBORNE = 0x20,
    POSE_STOP_SPEED = 300, POSE_WHEELIE_SPEED = 1800, POSE_TUCK_SPEED = 9500,
    POSE_SLIDE_SPEED = 7000, POSE_ROLL_SPEED = 2500,
    POSE_NEAR_DISTANCE = 0x500, POSE_FAR_DISTANCE = 0xa00
};

// UpdateRiderPoseAnimation @ 0x00407f30 -- __fastcall(ECX = bike).
// Bust checks and periodic cop creation precede pose selection. Sequence -1 is
// accepted as an existing signed-byte state, never installed as an animation.
// Every path finishes by ticking the channel, including airborne landing waits.
// FUNCTION: ROADRASH 0x00407f30
void __fastcall UpdateRiderPoseAnimation(struct Racer *pBike)
{
    struct Rider *pRider = pBike->pRider;
    AnimChannel *pChannel = (AnimChannel *)&pRider->dwAnimCans;
    struct Racer *pCop;
    struct Rider *pFallen;
    int nSpeed = pBike->nSpeed;
    int nDistance, nFallenSpeed;
    signed char bSequence;

    if ((pBike->nRacerKind == RACER_KIND_REMOTE || pBike->nRacerKind == RACER_KIND_PLAYER) &&
        !(pRider->bFlags & RACER_FLOW_FINISHED)) {
        if ((pBike->nMountState == BIKE_FALLEN ? abs(nSpeed) < 1800 : nSpeed < 300) &&
            (pCop = FindCopInBustRange(pBike)) &&
            abs(pCop->nZ - pBike->pRider->nZ) < 0x200 &&
            abs(pCop->nSpeed - nSpeed) < 5000 && pBike->nRacerKind == RACER_KIND_PLAYER) {
            if (g_bIsNetworkHost) ResetCopAfterBust();
            EndRaceWithOutcome(RACER_OUTCOME_BUSTED, 180);
        }
        if (pBike->nRacerKind == RACER_KIND_PLAYER && !(g_dwFrameCounter & 0xfff) && !g_pCopRacer) {
            SpawnCopRacer((BYTE *)StepTileByDistance((struct RoadTile *)g_pPlayerRacer->pTile, -0x2700), (DWORD)-0x2700);
            if (g_pCopRacer) g_pCopRacer->nSpeed = 0;
        }
    }
    if (pBike->nMountState == BIKE_MOUNTED) {
        bSequence = (signed char)pChannel->bSeq;
        if (bSequence == POSE_RIDE || bSequence == -1 || bSequence == POSE_STOP ||
            bSequence == POSE_TUCK || bSequence == POSE_WHEELIE) {
            if (nSpeed < POSE_STOP_SPEED) SetRacerAnimation(pChannel, POSE_STOP);
            else if (nSpeed < POSE_WHEELIE_SPEED && pBike->nDriveForce > 30) SetRacerAnimation(pChannel, POSE_WHEELIE);
            else if ((pBike->bSteerFlags & POSE_AIRBORNE) && pBike->nVerticalSpeed < 100)
                SetRacerAnimation(pChannel, POSE_RIDE);
            else if (pBike->nRiseSmoothDelta < -0x1000) SetRacerAnimation(pChannel, POSE_TUCK);
            else if (nSpeed > POSE_TUCK_SPEED) SetRacerAnimation(pChannel, POSE_TUCK);
            else SetRacerAnimation(pChannel, POSE_RIDE);
        }
        if (pBike != g_pPlayerRacer) {
            if ((signed char)pChannel->bSeq == POSE_ONE_ARM && (signed char)pChannel->bLoops >= 3)
                SetRacerAnimation(pChannel, POSE_RIDE);
            bSequence = (signed char)pChannel->bSeq;
            if (bSequence == POSE_RIDE || bSequence == 0 || bSequence == POSE_FAR) {
                nDistance = AbsDifference(pBike->nZ, g_nCameraZ);
                if (!rr95_race_detail_enabled() && nDistance > POSE_NEAR_DISTANCE) {
                    if (nDistance > POSE_FAR_DISTANCE) SetRacerAnimation(pChannel, POSE_FAR);
                    else SetRacerAnimation(pChannel, 0);
                } else SetRacerAnimation(pChannel, POSE_RIDE);
            }
        } else {
            if ((pBike->bFlags & RACER_FLOW_FINISHED) && rr95_opponents_place(g_bPlayerFinishPlace) <= 3) {
                if ((signed char)pChannel->bSeq != POSE_CELEBRATE) SetRacerAnimation(pChannel, POSE_CELEBRATE);
                else SetRacerNextAnimation(pChannel, POSE_CELEBRATE);
            }
            if ((signed char)pChannel->bSeq == 0 || (signed char)pChannel->bSeq == POSE_FAR)
                SetRacerAnimation(pChannel, POSE_RIDE);
        }
    } else if (pBike->nMountState == BIKE_THROWN) {
        pFallen = pBike->pRider;
        nFallenSpeed = pFallen->nSpeed;
        if (!nFallenSpeed) {
            pBike->nMountState = BIKE_FALLEN;
            SetRacerAnimation(pChannel, POSE_FALL_STOP);
            SetRacerNextAnimation(pChannel, POSE_WAIT);
        } else {
            bSequence = (signed char)pChannel->bSeq;
            if (bSequence != POSE_COMBAT_THROWN && bSequence != POSE_THROWN) {
                if (bSequence != POSE_LAND) {
                    if (nFallenSpeed > POSE_SLIDE_SPEED) {
                        if (bSequence != POSE_TUMBLE && bSequence != POSE_SLIDE)
                            SetRacerAnimation(pChannel, POSE_SLIDE);
                        else SetRacerNextAnimation(pChannel, POSE_TUMBLE);
                    } else if (nFallenSpeed < POSE_ROLL_SPEED) SetRacerAnimation(pChannel, POSE_FALL_STOP);
                    else if (!(GetRandomInt() & 3) || (signed char)pChannel->bSeq == POSE_SLIDE ||
                             (signed char)pChannel->bSeq == POSE_TUMBLE) {
                        switch (GetRandomInt() & 3) {
                        case 0:
                        case 1: SetRacerNextAnimation(pChannel, POSE_ROLL_A); break;
                        case 2: SetRacerNextAnimation(pChannel, POSE_ROLL_B); break;
                        case 3: SetRacerNextAnimation(pChannel, POSE_ROLL_C); break;
                        }
                    } else SetRacerNextAnimation(pChannel, (signed char)pChannel->bSeq);
                }
            } else if (pFallen->nRise < 0x1000) {
                if (bSequence == POSE_THROWN) {
                    SetRacerAnimation(pChannel, POSE_LAND);
                    if (pFallen->nSpeed <= 8000)
                        SetRacerNextAnimation(pChannel, (signed char)((GetRandomInt() & 3) ? POSE_TUMBLE : POSE_ROLL_A));
                    else SetRacerNextAnimation(pChannel, POSE_SLIDE);
                } else {
                    SetRacerAnimation(pChannel, POSE_SLIDE);
                    SetRacerNextAnimation(pChannel, POSE_SLIDE);
                }
            }
        }
    }
    TickAnimSequenceState(pChannel);
}

// RIVALAI.C's attack tables follow its speed table in the native data order.
extern int g_anAttackDamageScale[4];

// GLOBAL: ROADRASH 0x00465980
void (__fastcall *g_apRacerStateHandlers[10])(struct Racer *) = {
    HandleRacerStateIdleNop, HandleRacerStateCruise, HandleRacerStateAhead, UpdateRacerAttackLaunch,
    HandleRacerStateCombatFollow, HandleRacerStateBlock, HandleRacerStateChaseMaxSpeed,
    HandleRacerStateChaseKeepSpeed, UpdateFallenRiderRemount, HandleRacerStateThrownNop
};


// The later state, cornering, combat and drive blocks are separate native code
// boundaries. The dispatch table and g_dwInputMask retain this storage owner;
// the attack tables follow the rival-speed table in RIVALAI.C.


// Unreferenced zero bytes between the dispatch table above and RIVALAI's speed percentages; nothing
// reads them. The first word keeps its address as a name and RIVALAI's eight-byte alignment the second.
// GLOBAL: ROADRASH 0x004659a8
int DAT_004659a8 = 0;
