#if defined(_WIN64)
#include "../compat/entity_template_native.h"
#include "../compat/race_finish_entry.h"
#endif
#include "../compat/race_detail_bridge.h"
#include "../compat/native_120hz_bridge.h"
#include "../compat/opponents_bridge.h"
#include "../compat/draw_distance_bridge.h"
#include "RACERFLOW.H"
#include "OBJPOOL.H"
#include "RACECOLL.H"
#include "CAMERAFRAME.H"
#include "RENDERVIEW.H"
#include "TILENODE.H"
#include <stdlib.h>
#include <string.h>

typedef struct RaceResultRow {
    int nBikerId;        // 0x00, -1 for a rider without pStats
    DWORD dwTime;        // 0x04, hundredths of a second
} RaceResultRow;

#if !defined(_WIN64)
typedef struct RaceFinishEntry {
    struct Rider *pRacer;  // 0x00
    int nFrame;            // 0x04, real or projected finish frame
} RaceFinishEntry;
#endif

enum { RACE_FINISH_SLOTS = 15, RACE_RESULT_ROWS = 4 };

// Public name-ID storage follows the AI grids in RACERS.C's trailing data block.
extern int g_anRacerNameLocaleIds[RACER_SLOT_COUNT];
// Initialized storage follows the visible count in the trailing scheduler block.
extern ObjList *g_pEntityList;
extern RaceResultRow g_aTopFourRaceResults[RACE_RESULT_ROWS];
extern int g_nRaceFinishCount;
extern BYTE g_bPlayerHasFinished;
extern RaceFinishEntry g_aRaceFinishOrder[RACE_FINISH_SLOTS];
extern BYTE g_bPlayerFinishPlace;

extern BYTE g_bEntityReleasePending;
extern ObjNode *g_pEntityMidBandCursor, *g_pEntityRearBandCursor;
extern DWORD g_dwCameraLift, g_dwCameraPullback, g_dwEntityBandFrame;
extern int g_nGameRaceState;         // 0x004c5d7c, common/TEXVIEWCOMMON.C
extern BYTE g_bPlayerFinishOrder;    // 0x004c5d78, common/TEXVIEWCOMMON.C
extern char **g_pLocaleStrings;      // 0x00475378, GAMEFREE.C

void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal); // 0x004210a0
int __fastcall UpdateRacerFinishDistance(struct Rider *pRacer); // 0x00407540
void __fastcall RecordRacerFinish(struct Rider *pRider, DWORD dwFrame);

// ResetRaceFinishTracking @ 0x004377f0 -- no arguments; clears the finish count and the player's finish flag.
// FUNCTION: ROADRASH 0x004377f0
void ResetRaceFinishTracking(void)
{
    g_nRaceFinishCount = 0;
    g_bPlayerHasFinished = 0;
}

// MarkRacerFinished @ 0x00437800 -- __fastcall(ECX = rider).
// Both actors acquire the finish bit even for the cop, which never enters the result order.
// RecordRacerFinish owns the count increment; the order record must be written first.
// FUNCTION: ROADRASH 0x00437800
void __fastcall MarkRacerFinished(struct Rider *pRider)
{
    struct Racer *pBike = pRider->pBike;
    int nFrame;
    int nIndex;

    if (!(pRider->bFlags & RACER_FLOW_FINISHED)) {
        pRider->bFlags |= RACER_FLOW_FINISHED;
        pBike->bFlags |= RACER_FLOW_FINISHED;
        if (!g_pCopRacer || g_pCopRacer->pRider != pRider) {
            nIndex = g_nRaceFinishCount;
            nFrame = g_dwFrameCounter;
            RR95_FINISH_ORDER(g_aRaceFinishOrder)[nIndex].pRacer = pRider;
            RR95_FINISH_ORDER(g_aRaceFinishOrder)[nIndex].nFrame = nFrame;
            RecordRacerFinish(pRider, nFrame);
        }
    }
}

// RecordRacerFinish @ 0x00437860 -- __fastcall(ECX = rider, EDX = finish frame).
// Converts the frame to hundredths with an unsigned divide, fills a result row
// for the first four finishers, advances the count and publishes the player's
// place; in a network race, racers with RACER_IS_REMOTE(pBike) skip RecordRaceResult.
// FUNCTION: ROADRASH 0x00437860
void __fastcall RecordRacerFinish(struct Rider *pRacer, DWORD dwFrame)
{
    int nOutcome = 0;
    DWORD dwTime = dwFrame * 100 / 60;
    const char *pszName;

    if (pRacer->pStats) {
        pRacer->pStats->dwFinishFrame = dwFrame;
    }
    if (g_nRaceFinishCount < RACE_RESULT_ROWS) {
        g_aTopFourRaceResults[g_nRaceFinishCount].dwTime = dwTime;
        if (pRacer->pStats) {
            g_aTopFourRaceResults[g_nRaceFinishCount].nBikerId = pRacer->pSpec->bBikerId;
        } else {
            g_aTopFourRaceResults[g_nRaceFinishCount].nBikerId = -1;
        }
    }
    g_nRaceFinishCount++;
    if (pRacer->pBike == g_pPlayerRacer) {
        g_bPlayerFinishPlace = (BYTE)g_nRaceFinishCount;
        g_bPlayerHasFinished = 1;
        g_bPlayerFinishOrder = (BYTE)g_nRaceFinishCount - 1;
        if (g_nRaceFinishCount > RACE_RESULT_ROWS) {
            g_aTopFourRaceResults[RACE_RESULT_ROWS - 1].dwTime = dwTime;
        }
        pszName = 0;
        switch (g_nGameRaceState) {
        case 4:
            nOutcome = 2;
            break;
        case 5:
            nOutcome = 1;
            break;
        default:
            nOutcome = 0;
            break;
        }
    } else {
        pszName = rr95_opponents_result_name(pRacer, g_pLocaleStrings[g_anRacerNameLocaleIds[pRacer->pSpec->bBikerId]]);
    }
    if (!(g_bHasJoinedNetwork | g_bIsNetworkHost) ||
        pRacer->pBike->nRacerKind != -1) {
        RecordRaceResult(pRacer->pBike->bSlot, pszName, nOutcome, dwTime, 0);
    }
}

// CalculateRaceStandings @ 0x00437990 -- __fastcall(ECX = g_dwFrameCounter).
// Skipped, except on a network host, once four riders and the player have finished. Each unfinished rider
// gets a projected frame from remaining road over average rate (300 for a zero
// rate), insertion-sorted behind the real finishers; the appended tail is then
// published through RecordRacerFinish, skipping the player's own entry.
// FUNCTION: ROADRASH 0x00437990
void __fastcall CalculateRaceStandings(int nFrame)
{
    struct Rider *pRacer;
    RaceFinishEntry *pWrite;
    struct Rider **ppRacer;
    int i;
    int nWrite;
    int nProjected;
    int nRate;
    int nAt;
    int nMove;
    struct Racer *pOwner;

    if (!g_bIsNetworkHost && g_nRaceFinishCount >= RACE_RESULT_ROWS && g_bPlayerHasFinished) {
        return;
    }
    i = 0;
    nWrite = g_nRaceFinishCount;
    ppRacer = rr95_field.apRiders;
    pWrite = RR95_FINISH_ORDER(g_aRaceFinishOrder) + nWrite;
    do {
        if (rr95_opponents_count(g_nMaxRacerCount) - 1 <= i) {
            break;
        }
        pRacer = *ppRacer;
        if (pRacer && !(pRacer->bFlags & 0x10)) {
            if (pWrite >= RR95_FINISH_ORDER(g_aRaceFinishOrder) + rr95_opponents_finish_slots(RACE_FINISH_SLOTS)) {
                nWrite = rr95_opponents_finish_slots(RACE_FINISH_SLOTS);
                break;
            }
            pOwner = pRacer->pBike;
            if (pOwner->nPaceTicks <= 0) {
                nRate = 0;
            } else {
                nRate = pOwner->nPaceDistance / pOwner->nPaceTicks;
            }
            if (!nRate) {
                nRate = 300;
            }
            nProjected = nFrame + UpdateRacerFinishDistance(pRacer) / nRate;
            for (nAt = g_nRaceFinishCount; nAt < nWrite; nAt++) {
                if (RR95_FINISH_ORDER(g_aRaceFinishOrder)[nAt].nFrame > nProjected) {
                    break;
                }
            }
            // Retail addresses the shift relative to the write slot.
            for (nMove = nWrite; nMove > nAt; nMove--) {
                pWrite[nMove - nWrite] = pWrite[nMove - nWrite - 1];
            }
            RR95_FINISH_ORDER(g_aRaceFinishOrder)[nAt].pRacer = pRacer;
            RR95_FINISH_ORDER(g_aRaceFinishOrder)[nAt].nFrame = nProjected;
            nWrite++;
            pWrite++;
        }
        ppRacer++;
        i++;
    } while (ppRacer < rr95_field.apRiders + rr95_field.nSlots - 1);

    for (i = g_nRaceFinishCount; nWrite > i; i++) {
        if (RR95_FINISH_ORDER(g_aRaceFinishOrder)[i].pRacer->pBike != g_pPlayerRacer) {
            RecordRacerFinish(RR95_FINISH_ORDER(g_aRaceFinishOrder)[i].pRacer, RR95_FINISH_ORDER(g_aRaceFinishOrder)[i].nFrame);
        }
    }
}

// InitializeEntitySystem @ 0x00437b20 -- no arguments; creates the entity list once, then resets finishes.
// FUNCTION: ROADRASH 0x00437b20
void InitializeEntitySystem(void)
{
    if (!g_pEntityList) {
        g_dwCameraPullback = 0;
        g_dwCameraLift = 0x96;
        g_bEntityReleasePending = 0;
        g_pEntityList = InitializeList(0);
        g_pEntityMidBandCursor = 0;
        g_pEntityRearBandCursor = 0;
        g_dwEntityBandFrame = 0;
    }
    ResetRaceFinishTracking();
}

// DestroyEntityList @ 0x00437b70 -- no arguments, declared __cdecl.
// ReleaseRaceSimulation's last list step: free the header if empty, then forget it
// unconditionally, so a non-empty list header is dropped without being freed.
// FUNCTION: ROADRASH 0x00437b70
void DestroyEntityList(void)
{
    if (g_pEntityList) {
        FreeListIfEmpty(g_pEntityList);
    }
    g_pEntityList = 0;
}

// ClearAllEntities @ 0x00437b90 -- no arguments, declared __cdecl.
// Hands every live entity back to its owning free list, advancing first.
// FUNCTION: ROADRASH 0x00437b90
void ClearAllEntities(void)
{
    ObjNode *pNode = g_pEntityList->pHead->pNext;
    ObjNode *pEntity;

    while (pNode->pNext) {
        pEntity = pNode;
        pNode = pNode->pNext;
        ReturnNodeToPool(pEntity);
    }
}

#define ENTITY_ACTIVE 0x4
#define ENTITY_RETURN_TO_POOL 0x8

// AddEntity @ 0x00437bb0 -- __fastcall(ECX = entity).
// Marks the entity live (bFlags at +0xc0: bit 2 set, bit 3 cleared) and links it into the
// entity list in ascending order of its track position nZ (+0x1c).
// FUNCTION: ROADRASH 0x00437bb0
void __fastcall AddEntity(struct Entity *pEntity)
{
    pEntity->bFlags |= ENTITY_ACTIVE;
    pEntity->bFlags &= ~ENTITY_RETURN_TO_POOL;
    InsertSortedListNode(g_pEntityList, (ObjNode *)pEntity, FIELD_OFFSET(struct Entity, nZ), 1);
}

// ScheduleEntityRetirement @ 0x00437be0 -- __fastcall(ECX = entity); marks the entity for deferred retirement.
// FUNCTION: ROADRASH 0x00437be0
void __fastcall ScheduleEntityRetirement(struct Entity *pEntity)
{
    pEntity->bFlags &= ~ENTITY_ACTIVE;
    pEntity->nLastFrame = g_dwFrameCounter + 100;
    pEntity->nWakeFrame = pEntity->nLastFrame;
    g_bEntityReleasePending = 1;
}

// ScheduleEntityPoolReturn @ 0x00437c10 -- __fastcall(ECX = entity); adds bit 3 after scheduling retirement.
// FUNCTION: ROADRASH 0x00437c10
void __fastcall ScheduleEntityPoolReturn(struct Entity *pEntity)
{
    ScheduleEntityRetirement(pEntity);
    // Retail loads, ORs and stores this byte as three instructions.
    pEntity->bFlags = *(char *)&pEntity->bFlags | ENTITY_RETURN_TO_POOL;
}

extern int g_nRaceEndDelay;
extern struct Rider *g_pNearestRider;
// TILEBUILD.H's value; that header clashes with this g_pSegmentTable.
#define TILE_RING_COUNT 128
extern struct RingSegment *g_pSegmentTable[TILE_RING_COUNT];
extern int g_nNearestRiderGap;

// UpdateCameraTarget @ 0x00437c30 -- __cdecl; ProcessGameTick calls after the rider updates.
// The fork-relative coordinate in EBP is a local, not a camera global. Both road-center averages
// (the tile's two road edges) and the smoothing divisions are signed. It sets g_nCameraX, g_nCameraY,
// g_nCameraZ and g_nCameraSpeed, and once the player has finished or while the race-end delay runs it
// raises g_dwCameraLift and g_dwCameraPullback.
// FUNCTION: ROADRASH 0x00437c30
void UpdateCameraTarget(void)
{
    int nOldBase = g_nCameraZ;
    struct Rider **ppRider = &g_pPlayerRacer->pRider;
    struct RoadTile *pTrack = (struct RoadTile *)(*ppRider)->pTile;
    int nRoadCenter = (pTrack->anRoadEdge[0] + pTrack->anRoadEdge[1]) / 2;
    int nBoundary, nDelta, nCameraX;

    if (pTrack->pSegment->bBranchCount == 2) {
        // Retail leaves nBoundary unset for other fork kinds, so it reads nOldBase's shared slot.
        switch (pTrack->pSegment->nForkEvent) {
        case 2:
        case 5:
            nBoundary = -1 - (pTrack->nNodePosition >> 8);
            break;
        case 4:
        case 6:
            nBoundary = ((struct TileNode *)pTrack->pNode)->nLength - (pTrack->nNodePosition >> 8);
            break;
        }
        nDelta = abs(nBoundary);
        if (nDelta < 16) {
            pTrack = g_pSegmentTable[TILE_RING_INDEX(pTrack->pSegment->nPosition + nBoundary * 256)]->apTiles[0];
            nCameraX = (pTrack->anRoadEdge[0] + pTrack->anRoadEdge[1]) / 2;
            nRoadCenter = nCameraX + (nRoadCenter - nCameraX) * nDelta / 16;
        }
    }
    nDelta = (*ppRider)->nLane / 256 - nRoadCenter;
    nCameraX = nDelta - nDelta / 4;
    if (nDelta - nCameraX > 200) nCameraX = nDelta - 200;
    else if (nDelta - nCameraX < -200) nCameraX = nDelta + 200;
    if (rr95_native120_legacy_tick() && ((g_pPlayerRacer->bFlags & 0x10) || g_nRaceEndDelay)) {
        if ((int)g_dwCameraLift < 300) ++g_dwCameraLift;
        if ((int)g_dwCameraPullback < 900) g_dwCameraPullback += 3;
    }
    nCameraX += nRoadCenter;
    g_nCameraX = nCameraX;
    g_nCameraY = (*ppRider)->nHeight + g_dwCameraLift;
    g_nCameraY = g_nCameraY > CAMERA_MIN_HEIGHT ? g_nCameraY : CAMERA_MIN_HEIGHT;
    g_nCameraZ = (*ppRider)->nStepToZ - g_dwCameraPullback - CAMERA_TRAIL_Z;
    g_nCameraSpeed = (g_nCameraZ - nOldBase) * 256; rr95_native120_camera();
}

extern int g_nTrackPosition, g_nRenderFarClip, g_nTrackScrollBase;
typedef void (__fastcall *EntityTickCallback)(struct Entity *pEntity);
typedef void (__fastcall *EntityLeaveCallback)(struct Entity *pEntity, int nReason);

enum { ENTITY_RACER_MASK = 0x0c, ENTITY_TRAFFIC_KIND = 0x10, ENTITY_SCHEDULE_MASK = 0x3c };

// ReleaseDeadEntities @ 0x00437df0 -- __cdecl; ProcessActiveEntities calls when marked.
// Save the forward link before freeing. Both traversal cursors retreat to the
// removed node's predecessor. Flag 8 returns the node to its owner pool (ReturnNodeToPool); without it the
// node is only unlinked (UnlinkListNode) and stays allocated.
// FUNCTION: ROADRASH 0x00437df0
void ReleaseDeadEntities(void)
{
    ObjNode *pNext;
    ObjNode *pNode;

    g_bEntityReleasePending = 0;
    pNext = g_pEntityList->pHead->pNext;
    while (pNext->pNext) {
        pNode = pNext;
        pNext = pNext->pNext;
        if (!(((struct Entity *)pNode)->bFlags & 4)) { rr95_native120_forget(pNode);
            if (pNode == g_pEntityMidBandCursor) g_pEntityMidBandCursor = g_pEntityMidBandCursor->pPrev;
            if (g_pEntityRearBandCursor == pNode) g_pEntityRearBandCursor = g_pEntityRearBandCursor->pPrev;
            if (((struct Entity *)pNode)->bFlags & 8) ReturnNodeToPool(pNode);
            else UnlinkListNode(pNode);
        }
    }
}

// UpdateEntity @ 0x00437e60 -- __fastcall(ECX = entity, EDX = frame, stack = cull flag).
// The pfnUpdate and pfnMove callbacks receive the entity in ECX. pfnLeave also
// receives EDX: 1 when nLane passes +/-0xc8000, 0 when it moves off a self-linked tile or out of cull range.
// Scheduling distances divide by 256 toward zero, not by an arithmetic shift.
// FUNCTION: ROADRASH 0x00437e60
void __fastcall UpdateEntity(struct Entity *pEntity, int nFrame, char bCull)
{
    int nPrevious, nDistance, nInterval, nSpeed, nFarMargin, nNearMargin;
    struct RoadTile *pTile;
    DWORD dwKind, dwState;
    EntityTickCallback pfnTick;
    EntityLeaveCallback pfnLeave;

    nPrevious = nFrame - pEntity->nLastFrame;
    pEntity->nLastFrame = nFrame;
    pEntity->nElapsed = nPrevious;
    pfnTick = pEntity->pfnUpdate;
    if (pfnTick) pfnTick(pEntity);
    pfnTick = pEntity->pfnMove;
    if (pfnTick) {
        pfnTick(pEntity);
        pTile = (struct RoadTile *)pEntity->pTile;
        if (pTile && (pTile->apNext[2] == pTile || pTile->apPrev[2] == pTile) &&
            ((pTile->pSegment->nPosition ^ pEntity->nZ) & ~255)) {
            pfnLeave = pEntity->pfnLeave;
            if (pfnLeave) pfnLeave(pEntity, 0);
            else ScheduleEntityPoolReturn(pEntity);
        }
        dwKind = pEntity->dwKind;
        if (dwKind & ENTITY_SCHEDULE_MASK) {
            if (rr95_race_detail_full_rate(dwKind)) pEntity->nInterval = 1; else if (dwKind == ENTITY_TRAFFIC_KIND) {
                nDistance = (pEntity->nZ - g_nTrackPosition) / 256;
                nInterval = 2;
                dwState = ((struct TrafficVehicle *)pEntity)->dwDirection;
                if (dwState & 1) {
                    if (nDistance > 3) nInterval = (nDistance + 1) / 4 + 2;
                    else if (nDistance < -1) nInterval = (-1 - nDistance) / 2 + 2;
                } else {
                    if (!dwState) {
                        if (nDistance > 3) nInterval = (nDistance - 3) / 4 + 2;
                        else if (nDistance < -2) nInterval = (-2 - nDistance) / 2 + 2;
                        else if (abs(g_pPlayerRacer->nVelForward - pEntity->nVelForward) < 2000) nInterval = 1;
                    } else {
                        if (nDistance > 8) nInterval = (nDistance + 1) / 4 + 2;
                        else if (nDistance < -4) nInterval = (-4 - nDistance) / 2 + 2;
                    }
                    if (pEntity->nSpeed < 2000) ++nInterval;
                    if (nDistance < 38 && nDistance > -3) {
                        if (nInterval >= 6) nInterval = 6;
                    } else {
                        nInterval *= 4;
                        if (nInterval >= 60) nInterval = 60;
                    }
                }
                pEntity->nInterval = nInterval;
            } else if (dwKind & ENTITY_RACER_MASK) {
#if defined(_WIN64)
                if (!pEntity->pTile) pEntity->nInterval = 30;
#else
                if (!(DWORD)pEntity->pTile) pEntity->nInterval = 30;
#endif
                else {
                    nDistance = (pEntity->nZ - g_nTrackPosition) / 256;
                    nInterval = 1;
                    if (nDistance > 3) nInterval = (nDistance + 1) / 4 + 1;
                    else if (nDistance < -2) nInterval = (-2 - nDistance) / 4 + 1;
                    if (nFrame < 300 && (nSpeed = pEntity->nSpeed) < 0x1800 &&
                        (struct Entity *)g_pPlayerRacer != pEntity && (struct Entity *)g_pPlayerRacer->pRider != pEntity) {
                        ++nInterval;
                        if (nSpeed < 0x1000) ++nInterval;
                        if (nSpeed < 0x800) nInterval += 2;
                    }
                    if (nInterval > 8) nInterval = 8;
                    pEntity->nInterval = nInterval;
                }
            } else {
                nDistance = (pEntity->nZ - g_nTrackPosition) / 256;
                if (nDistance > 3) nInterval = (nDistance + 1) / 2;
                else if (nDistance < -2) nInterval = 1 - nDistance;
                else nInterval = 1;
                pEntity->nInterval = nInterval;
            }
        }
        if (pEntity->nLane < -0xc8000 || pEntity->nLane > 0xc8000) {
            pfnLeave = pEntity->pfnLeave;
            if (pfnLeave) pfnLeave(pEntity, 1);
            else ScheduleEntityPoolReturn(pEntity);
        }
    }
    pEntity->nWakeFrame = pEntity->nInterval + nFrame;
    if (bCull) {
        if (pEntity->dwKind & ENTITY_RACER_MASK) {
            nFarMargin = 0x1e00;
            nNearMargin = 0x800;
        } else {
            nFarMargin = 0;
            nNearMargin = 0;
        }
        if (g_nRenderFarClip - pEntity->nZ < nFarMargin ||
            pEntity->nZ - g_nTrackScrollBase < nNearMargin) {
            pfnLeave = pEntity->pfnLeave;
            if (pfnLeave) pfnLeave(pEntity, 0);
            else ScheduleEntityPoolReturn(pEntity);
        }
    }
}

extern BYTE g_bDemoMode;
void __fastcall SortEntities(ObjNode **ppHead);
void FindNearestRacers(void);
void AdjustRacerPacingByPlace(void);

// A per-frame tally and the previous frame's: ProcessActiveEntities copies the first into the
// second and clears it every frame. Nothing in retail adds to it.
extern int g_nFrameTally, g_nLastFrameTally;

// ProcessActiveEntities @ 0x00438170 -- __fastcall(ECX = band-scheduling flag).
// Walks backward from the tail, then sorts forward for collision detection.
// Frame deadlines use signed comparisons, including the frame-minus-two band.
// ProcessGameTick passes zero; the banded path sets both band cursors.
// FUNCTION: ROADRASH 0x00438170
void __fastcall ProcessActiveEntities(int bBands)
{
    struct Entity *pHead;
    struct Entity *pEntity;
    int nBoundary, nFrame;

    if (rr95_native120_active()) { rr95_native120_entities(); return; } if (rr95_native120_managed()) rr95_native120_prepare_legacy_frame(); if (g_bEntityReleasePending) ReleaseDeadEntities();
    nFrame = g_dwFrameCounter;
    pEntity = (struct Entity *)g_pEntityList->pTail->pPrev;
    if (bBands) {
        nBoundary = g_nTrackPosition + 0x1f00;
        g_dwEntityBandFrame = nFrame;
        while (pEntity->pPrev && pEntity->nZ >= nBoundary) {
            if (pEntity->nWakeFrame <= nFrame ||
                (pEntity->nLastFrame < nFrame && (pEntity->dwKind & 0x0c) && pEntity->pTile))
                UpdateEntity(pEntity, nFrame, (char)(pEntity->pTile != 0));
            pEntity = (struct Entity *)pEntity->pPrev;
        }
        nBoundary = g_nTrackPosition + 0x0f00;
        g_pEntityMidBandCursor = (ObjNode *)pEntity;
        while (pEntity->pPrev && pEntity->nZ >= nBoundary) {
            if (pEntity->nWakeFrame <= nFrame ||
                (nFrame > pEntity->nLastFrame && (pEntity->dwKind & 0x0c)) ||
                (pEntity->nLastFrame < nFrame - 2 && (pEntity->dwKind & 0x3c)))
                UpdateEntity(pEntity, nFrame, (char)(pEntity->pTile != 0));
            pEntity = (struct Entity *)pEntity->pPrev;
        }
        nBoundary = g_nTrackPosition - 0x400;
        while (pEntity->pPrev && pEntity->nZ >= nBoundary) {
            if (pEntity->nWakeFrame <= nFrame ||
                (pEntity->nLastFrame < nFrame && (pEntity->dwKind & 0x3c)))
                UpdateEntity(pEntity, nFrame, 0);
            pEntity = (struct Entity *)pEntity->pPrev;
        }
        g_pEntityRearBandCursor = (ObjNode *)pEntity;
        while (pEntity->pPrev) {
            if (pEntity->nWakeFrame <= nFrame ||
                (pEntity->nLastFrame < nFrame && (pEntity->dwKind & 0x0c) && pEntity->pTile))
                UpdateEntity(pEntity, nFrame, (char)(pEntity->pTile != 0));
            pEntity = (struct Entity *)pEntity->pPrev;
        }
        while (g_pEntityRearBandCursor != g_pEntityMidBandCursor && pEntity->nInterval > 6 && !(pEntity->bFlags & 0x3c))
            pEntity = (struct Entity *)pEntity->pPrev;
    } else {
        pHead = (struct Entity *)g_pEntityList->pHead;
        while (pEntity != pHead) {
            if (pEntity->nWakeFrame <= nFrame)
                UpdateEntity(pEntity, nFrame, (char)(pEntity->pTile != 0));
            pEntity = (struct Entity *)pEntity->pPrev;
        }
    }

    g_nLastFrameTally = g_nFrameTally;
    g_nFrameTally = 0;
    if (!g_bDemoMode) {
        g_pPlayerRacer->pRider->nWakeFrame = nFrame + 1;
        g_pPlayerRacer->nWakeFrame = g_pPlayerRacer->pRider->nWakeFrame;
    }
    SortEntities(&g_pEntityList->pHead);
    if (DetectCollisions(&g_pEntityList->pHead)) SortEntities(&g_pEntityList->pHead);
    AdjustRacerPacingByPlace();
}

// SortEntities @ 0x004383e0 -- __fastcall(ECX = address of the head-sentinel pointer).
// Adjacent insertion swaps preserve both sentinels and update the two band cursors.
// Equal positions retain their previous list order.
// FUNCTION: ROADRASH 0x004383e0
void __fastcall SortEntities(ObjNode **ppHead)
{
    ObjNode *pLeft = (*ppHead)->pNext;
    ObjNode *pRight = pLeft->pNext;
    ObjNode *pNext, *pPrev;

    while (pRight->pNext) {
        if (((struct Entity *)pLeft)->nZ <= ((struct Entity *)pRight)->nZ) {
            pLeft = pRight;
            pRight = pRight->pNext;
        } else {
            pNext = pRight->pNext;
            pPrev = pLeft->pPrev;
            if (pRight == g_pEntityMidBandCursor) g_pEntityMidBandCursor = pLeft;
            if (g_pEntityRearBandCursor == pLeft) g_pEntityRearBandCursor = pPrev;
            pPrev->pNext = pRight;
            pLeft->pNext = pNext;
            pRight->pNext = pLeft;
            pNext->pPrev = pLeft;
            pRight->pPrev = pPrev;
            pLeft->pPrev = pRight;
            if ((*ppHead)->pNext == pRight) pRight = pLeft->pNext;
            else pLeft = pRight->pPrev;
        }
    }
}

#include "RACETRIPLE.H"

// UpdateRenderList @ 0x00438450 writes indices 0..49 at retail's live base 0x004c3d30;
// the former leading word at 0x004c3d2c is not part of this array.
extern struct Entity *g_apVisibleEntities[50];

// UpdateRenderList @ 0x00438450 -- __cdecl; called after the final logic tick.
// Snapshot both camera and entity transforms before rendering. The road-scroll
// scale is x/4 + (x/4)/4, with both divisions truncated toward zero.
// FUNCTION: ROADRASH 0x00438450
void UpdateRenderList(void)
{
    int nQuarter = g_nRoadScroll / 4;
    int nNear, nFar;
    struct Entity *pEntity;

    nQuarter += nQuarter / 4;
    memcpy(g_anRenderCameraSnapshot, g_anCameraFrame, sizeof(g_anRenderCameraSnapshot));
    g_nRenderSkyPan = nQuarter;
    pEntity = (struct Entity *)g_pEntityList->pHead->pNext;
    g_nVisibleEntityCount = 0;
    nNear = g_nCameraZ + 0x12;
    while (pEntity->pNext && pEntity->nZ < nNear) pEntity = (struct Entity *)pEntity->pNext;
    nFar = (g_nCameraZ & ~255) + rr95_draw_tiles * 256;
    while (pEntity->pNext && pEntity->nZ < nFar && g_nVisibleEntityCount < rr95_visible_cap()) {
        if (pEntity->pfnDraw) {
            *(RacerStateTriple *)&pEntity->nDrawPitch = *(RacerStateTriple *)&pEntity->nPitch;
            memcpy(&pEntity->pDrawCans, &pEntity->dwAnimCans, ENTITY_ANIM_BYTES);
            memcpy(&pEntity->nDrawZ, &pEntity->nZ, ENTITY_POSITION_BYTES);
            ++g_nVisibleEntityCount;
            rr95_visible_entities[g_nVisibleEntityCount - 1] = pEntity;
        }
        pEntity = (struct Entity *)pEntity->pNext;
    }
    FindNearestRacers();
}

// FindNearestRacers @ 0x00438550 -- __cdecl; UpdateRenderList's final operation.
// Slot 15 is refreshed from the cop pointer. nFinishDistance falls as a rider advances, so a negative
// player-minus-rider gap is a rider behind. The nearest rider ahead wins unless the nearest rider behind
// is under half as far; g_nNearestRiderGap is positive for a rider behind.
// FUNCTION: ROADRASH 0x00438550
void FindNearestRacers(void)
{
    struct Rider *pBehind = 0;
    struct Rider *pAhead = 0;
    int nBehind = 0x20000000;
    int nAhead = nBehind;
    struct Racer **ppBike;
    int nDistance;
    struct Rider *pRider;

    rr95_field.apBikes[rr95_field.nSlots - 1] = g_pCopRacer;
    ppBike = rr95_field.apBikes + 1;
    do {
        if (*ppBike) {
            pRider = (*ppBike)->pRider;
            nDistance = g_pPlayerRacer->pRider->nFinishDistance - pRider->nFinishDistance;
            if (nDistance < 0) {
                nDistance = -nDistance;
                if (nBehind > nDistance) {
                    pBehind = pRider;
                    nBehind = nDistance;
                }
            } else if (nDistance < nAhead) {
                pAhead = pRider;
                nAhead = nDistance;
            }
        }
        ++ppBike;
    } while (ppBike < rr95_field.apBikes + rr95_field.nSlots);
    if (nBehind * 2 < nAhead) {
        g_nNearestRiderGap = nBehind;
        g_pNearestRider = pBehind;
    } else {
        g_pNearestRider = pAhead;
        g_nNearestRiderGap = -nAhead;
    }
}

// ResetEntityScan @ 0x004385f0 -- __cdecl; start at the final visible entity.
// FUNCTION: ROADRASH 0x004385f0
void ResetEntityScan(void)
{
    g_nEntityScanStart = g_nVisibleEntityCount - 1;
}

// ResumeEntityScan @ 0x00438600 -- __cdecl; reuse the previous band walk's cursor.
// FUNCTION: ROADRASH 0x00438600
void ResumeEntityScan(void)
{
    g_nEntityScanStart = g_nEntityScanResumeIndex;
}

int __fastcall GetSurfaceHeightAtOffset(struct RoadTile *pTile, int nLane, int nZ); // 0x00439b10

void __fastcall DispatchTileSpriteList(struct TileView *pView, int nMinPos, int nMaxPos);
void __fastcall EmitTileHazards(struct TileView *pView, DWORD dwKinds, int nMinPos, int nMaxPos);

enum { TILE_HAZARD_FLAT_KINDS = 0xff8, NEAR_VIEW_DEPTH = 0x92 };

// DrawViewEntitiesInRange @ 0x00438610 -- __fastcall(ECX = view, EDX = min position), max position on stack, RET 4.
// Walks the visible entities from the level cursor and draws those on this view's tile inside the range.
// When nDepth exceeds NEAR_VIEW_DEPTH the flat hazards go first, the other hazards and sprites once:
// before the first entity in the segment's near half, else after the walk. The stopping index is the next cursor.
// FUNCTION: ROADRASH 0x00438610
void __fastcall DrawViewEntitiesInRange(struct TileView *pView, int nMinPos, int nMaxPos)
{
    // Declared first: the order of these locals picks retail's registers.
    struct Entity *pEntity;
    struct RoadTile *pTile = pView->pTile;
    char bTileDrawn = 0;
    int nIndex, nSegment, nPos;

    if (pTile->bHazardCount && pView->nDepth > NEAR_VIEW_DEPTH)
        EmitTileHazards(pView, TILE_HAZARD_FLAT_KINDS, nMinPos, nMaxPos);
    nSegment = pView->pOwner->nTile;
    nIndex = g_nEntityScanStart;
    if (nIndex >= 0) {
        do {
            pEntity = rr95_visible_entities[nIndex];
            if (pEntity->nDrawZ >> 8 < nSegment) break;
            if ((struct RoadTile *)pEntity->pDrawTile == pTile) {
                if (!bTileDrawn && (BYTE)pEntity->nDrawZ < 0x80) {
                    bTileDrawn = 1;
                    if (pView->nDepth > NEAR_VIEW_DEPTH) {
                        if (pTile->bHazardCount) EmitTileHazards(pView, ~(DWORD)TILE_HAZARD_FLAT_KINDS, nMinPos, nMaxPos);
                        if (pTile->scenery.bCount) DispatchTileSpriteList(pView, nMinPos, nMaxPos);
                    }
                }
                nPos = pEntity->nDrawLane / 256;
                if (nMinPos <= nPos && nPos < nMaxPos && pEntity->pfnDraw)
                    pEntity->pfnDraw((BYTE *)pEntity, pView);
            }
            --nIndex;
        } while (nIndex >= 0);
    }
    if (!bTileDrawn && pView->nDepth > NEAR_VIEW_DEPTH) {
        if (pTile->bHazardCount) EmitTileHazards(pView, ~(DWORD)TILE_HAZARD_FLAT_KINDS, nMinPos, nMaxPos);
        if (pTile->scenery.bCount) DispatchTileSpriteList(pView, nMinPos, nMaxPos);
    }
    g_nEntityScanResumeIndex = nIndex;
}

typedef struct EntityPlace {
    int nZ;              // 0x00, track position
    int nRise;           // 0x04
    int nHeight;         // 0x08, surface height at the lane
    int nLane;           // 0x0c, lateral position, 8.8 fixed
    BYTE *pOwner;        // 0x10, road tile the entity was placed on
} EntityPlace;

typedef struct EntityPair {
    DWORD dwLo;
    DWORD dwHi;
} EntityPair;

#if defined(_WIN64)
STATIC_ASSERT(sizeof(EntityPlace) == 0x18, EntityPlaceSize);
#else
STATIC_ASSERT(sizeof(EntityPlace) == 0x14, EntityPlaceSize);
#endif

#if !defined(_WIN64)
typedef struct EntityTemplate {
    BYTE bFlags;         // 0x00
    BYTE abPad01[3];     // 0x01
    DWORD dwKind;        // 0x04
    int nInterval;       // 0x08
    void (__fastcall *pfnDraw)(BYTE *, void *);        // 0x0c
    void (__fastcall *pfnUpdate)(struct Entity *);     // 0x10
    void (__fastcall *pfnMove)(struct Entity *);       // 0x14
    void (__fastcall *pfnLeave)(struct Entity *, int); // 0x18
    int nGrip;           // 0x1c
    int nSlideGrip;      // 0x20
    int nAirDrag;        // 0x24
    int nRollDrag;       // 0x28
    int nGroundContact;  // 0x2c
    int nBounceSpeed;    // 0x30
    int nContactSlack;   // 0x34
    int nGravity;        // 0x38
    int nRiseLimit;      // 0x3c
    int nBounceScale;    // 0x40
    int nHalfWidth;      // 0x44
    int nHalfLength;     // 0x48
    int nHalfHeight;     // 0x4c
    int nImpulseScale;   // 0x50
    int nMass;           // 0x54
    void (__fastcall *pfnCollide)(struct Entity *); // 0x58
    DWORD adwUnusedTuning[2]; // 0x5c, 1, 1 in the racer templates, else 0, 0
    BYTE abPad64[4];     // 0x64
} EntityTemplate;
#endif

#if defined(_WIN64)
STATIC_ASSERT(sizeof(EntityTemplate) == 0x88, EntityTemplateSize);
#else
STATIC_ASSERT(sizeof(EntityTemplate) == 0x68, EntityTemplateSize);
#endif

struct Entity *__fastcall AllocateEntity(ObjList *pPool, EntityTemplate *pTemplate, int nLane, int nOffset, struct RoadTile *pOwner);

// CreateEntity @ 0x004387a0 -- __fastcall(ECX = pool, EDX = template, stack = lane,
// track offset, owner tile), RET 0xc; EAX = the entity, or null when the pool is dry.
// Allocates through AllocateEntity, then copies the template's tuning block
// (nGrip..adwUnusedTuning) and clears the per-race motion state.
// FUNCTION: ROADRASH 0x004387a0
struct Entity *__fastcall CreateEntity(ObjList *pPool, EntityTemplate *pTemplate, int nLane, int nOffset, struct RoadTile *pOwner)
{
    struct Entity *pEntity = AllocateEntity(pPool, pTemplate, nLane, nOffset, pOwner);

    if (!pEntity) {
        return 0;
    }
    pEntity->nGrip = pTemplate->nGrip;
    pEntity->nSlideGrip = pTemplate->nSlideGrip;
    pEntity->nAirDrag = pTemplate->nAirDrag;
    pEntity->nRollDrag = pTemplate->nRollDrag;
    pEntity->nGroundContact = pTemplate->nGroundContact;
    pEntity->nBounceSpeed = pTemplate->nBounceSpeed;
    pEntity->nContactSlack = pTemplate->nContactSlack;
    pEntity->nGravity = pTemplate->nGravity;
    pEntity->nRiseLimit = pTemplate->nRiseLimit;
    pEntity->nBounceScale = pTemplate->nBounceScale;
    pEntity->nHalfWidth = pTemplate->nHalfWidth;
    pEntity->nHalfLength = pTemplate->nHalfLength;
    pEntity->nHalfHeight = pTemplate->nHalfHeight;
    pEntity->nImpulseScale = pTemplate->nImpulseScale;
    pEntity->nMass = pTemplate->nMass;
    pEntity->pfnCollide = pTemplate->pfnCollide;
    *(EntityPair *)pEntity->adwUnusedTuning = *(EntityPair *)pTemplate->adwUnusedTuning;
    pEntity->dwUnused198 = 0;
    pEntity->nImpulseLateral = 0;
    pEntity->nImpulseVertical = 0;
    pEntity->nImpulseForward = 0;
    pEntity->nLateralSpeed = 0;
    pEntity->nVerticalSpeed = 0;
    pEntity->nSpeed = 0;
    pEntity->dwUnusedF8 = 0;
    pEntity->nRiseSmooth = 0;
    pEntity->nDriveForce = 0;
    pEntity->nSteerForce = 0;
    pEntity->nVerticalAccel = -37;
    pEntity->dwUnused120 = 0;
    pEntity->pHazard = 0;
    pEntity->nTravelHeading = 0;
    pEntity->nStepTurn = 0;
    pEntity->nSurfaceDrag = 0;
    pEntity->nStepFromZ = pEntity->nStepToZ = pOwner->pSegment->nPosition + nOffset;
    pEntity->pStepFromTile = pEntity->pStepToTile = (BYTE *)pOwner;
    pEntity->pPartner = 0;
    pEntity->dwUnused1B0 = 0;
    pEntity->bBikeClass = 0;
    pEntity->nRiseSmoothDelta = 0;
    pEntity->nHeldLateralSpeed = 0;
    pEntity->nStepRise = 0;
    pEntity->nResistance = 0;
    pEntity->bSkid = 0;
    rr95_native120_forget(pEntity); return pEntity;
}

// AllocateEntity @ 0x00438930 -- __fastcall(ECX = pool, EDX = template, stack = lane,
// track offset, owner tile), RET 0xc; EAX = the entity, or null when the pool is dry.
// Takes a pool node, copies the template header and stamps the spawn frame, places it at
// the offset along the owner tile with the surface height under its lane, snapshots that
// placement into nPrevZ..pPrevTile and links it into the entity list.
// FUNCTION: ROADRASH 0x00438930
struct Entity *__fastcall AllocateEntity(ObjList *pPool, EntityTemplate *pTemplate, int nLane, int nOffset, struct RoadTile *pOwner)
{
    struct Entity *pEntity = (struct Entity *)AcquirePoolNode(pPool);

    if (!pEntity) {
        return 0;
    }
    pEntity->bFlags = pTemplate->bFlags;
    pEntity->dwKind = pTemplate->dwKind;
    pEntity->pfnDraw = pTemplate->pfnDraw;
    pEntity->pfnUpdate = pTemplate->pfnUpdate;
    pEntity->pfnMove = pTemplate->pfnMove;
    pEntity->pfnLeave = pTemplate->pfnLeave;
    pEntity->nInterval = rr95_race_detail_full_rate(pTemplate->dwKind) ? 1 : pTemplate->nInterval;
    pEntity->nLastFrame = g_dwFrameCounter - pEntity->nInterval;
    pEntity->nWakeFrame = g_dwFrameCounter;
    pEntity->nElapsed = 0;
    pEntity->pSpriteShape = 0;
#if defined(_WIN64)
    pEntity->pShapePalette = 0;
#else
    pEntity->dwShapePlut = 0;
#endif
    pEntity->nAnchorX = 0;
    pEntity->nAnchorY = 0;
    pEntity->nSpriteAngle = 0;
    pEntity->nZ = pOwner->pSegment->nPosition + nOffset;
    pEntity->nRise = 0;
    pEntity->nHeight = GetSurfaceHeightAtOffset(pOwner, nLane, pEntity->nZ);
    pEntity->nLane = nLane;
    pEntity->pTile = (BYTE *)pOwner;
    *(EntityPlace *)&pEntity->nPrevZ = *(EntityPlace *)&pEntity->nZ;
    pEntity->nHeading = 0;
    pEntity->nPitch = 0;
    pEntity->nLean = 0;
    AddEntity(pEntity);
    return pEntity;
}

// CalculateRaceStandings @ 0x00437990 stops at the end of the 15-entry finish table, where retail leaves
// eight unused bytes (DAT_004c3e88).

// Unreferenced zero word ahead of the scheduler storage; nothing reads it.
// GLOBAL: ROADRASH 0x0046dcc0
int DAT_0046dcc0 = 0;

// Initialized scheduler storage follows the sound-name literals in retail.
// UpdateRenderList @ 0x00438450 writes the count and reads the independent
// list pointer; DestroyEntityList @ 0x00437b70 releases and clears that pointer.
// GLOBAL: ROADRASH 0x0046dcc4
int g_nVisibleEntityCount = 0;
// GLOBAL: ROADRASH 0x0046dcc8
ObjList *g_pEntityList = 0;

// Scheduler tallies and the following shared physics constant retain their retail image order.
// A per-frame tally and the previous frame's: ProcessActiveEntities copies the first into the
// second and clears it every frame. Nothing in retail adds to it.
// GLOBAL: ROADRASH 0x0046dccc
int g_nFrameTally = 0;
// GLOBAL: ROADRASH 0x0046dcd0
int g_nLastFrameTally = 480;

// Unreferenced zero word between the frame tallies and DAT_0046dcd8; nothing reads it.
// GLOBAL: ROADRASH 0x0046dcd4
int DAT_0046dcd4 = 0;

// GLOBAL: ROADRASH 0x0046dcd8
int DAT_0046dcd8 = 74;
// Unreferenced image word after DAT_0046dcd8; its role is unknown.
// GLOBAL: ROADRASH 0x0046dcdc
int DAT_0046dcdc = 1;
