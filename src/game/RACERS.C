#if defined(_WIN64)
#include "../compat/entity_template_native.h"
#include "../compat/racer_data_native.h"
#endif
#include "../compat/fork_cop_fix_bridge.h"
#include "../compat/opponents_bridge.h"
#include "../compat/rider_colors_bridge.h"
#include "../compat/achievements_bridge.h"
#include <windows.h>
#include "RECORDS.H"
#include <stdlib.h>
#include <string.h>
#include "ANIMCHAN.H"
#include "ASSETTAB.H"
#include "OBJPOOL.H"
#include "RACEWIRE.H"
#include "RACEINIT.H"
#include "RENDERREC.H"
#include "SAVEGAME.H"
#include "NETSESSION.H"
#include "MENUINPUT.H"

// Racer bike and rider templates handed to CreateBikeRiderPair; definitions follow the functions.
#if defined(_WIN64)
extern EntityTemplate g_adwAiBikeTemplate[1];
extern EntityTemplate g_adwAiRiderTemplate[1];
extern EntityTemplate g_adwHumanBikeTemplate[1];
extern EntityTemplate g_adwHumanRiderTemplate[1];
#else
extern DWORD g_adwAiBikeTemplate[26];
extern DWORD g_adwAiRiderTemplate[26];
extern DWORD g_adwHumanBikeTemplate[26];
extern DWORD g_adwHumanRiderTemplate[26];
#endif

// Start grids, the pace frame, bike types and AI power, in the race data owners.
extern RacerStart g_aAiStartGrid[RACER_SLOT_COUNT];
extern RacerStart g_aAiStartGridLevel5[RACER_SLOT_COUNT];
extern RacerStart g_aHumanStartGrid[NETWORK_CLIENT_COUNT];
extern RacerStart g_aHumanStartGridOver4[NETWORK_CLIENT_COUNT];
extern RacerStart *g_pHumanStartGrid;
extern int g_nNextPaceFrame;
extern signed char DAT_00464078[RACER_SLOT_COUNT];
extern int g_anAiThrottlePercent[LEVEL_COUNT];

extern struct RingSegment *g_pSegmentTable[RACER_SEGMENT_COUNT]; // common/TILEBUILDCOMMON.C

// The trailing data block keeps the pool pointers ahead of the four templates.
// The bike-spec archive pointer retains its independent RACERSBSS allocation.
extern ObjList *g_pBikePool;
extern ObjList *g_pRiderPool;
extern void *g_pBikeSpecArchive;
extern char g_bCopNameIndex;                  // 0x004642e0, RACESETUPSTATE.C
#include "RACESELECT.H"
extern DWORD g_dwGameMode;                    // 0x004753b0, RANDOM.C
extern CRITICAL_SECTION g_RaceStateCritSec;      // 0x004b88a0, GAMEFREE.C

void __fastcall SelectPackRiderNameSet(int nRoll);                                    // 0x00402e10
void LoadBikeSpec(void);                                                              // 0x00405e30
void __fastcall UpdateRemoteRider(struct Rider *pRider);                              // 0x00407d40
void __fastcall PublishNitroParamsToGlobals(DWORD *pParams);                          // 0x0040b0e0
char __fastcall GetRiderDataByte(int nClient);                                        // 0x0042fb40
void ResetForkCommandIndex(void);                                                     // 0x00432b90
void InitializeEntitySystem(void);                                                    // 0x00437b20
void MarkRacerTableReady(void);                                                       // 0x00440630

void *__fastcall OpenIndexedArchive(const char *pszPath, int nMode, char bPreferVxd); // 0x00414ef0
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName,
                               const char *pszExtension);                             // 0x00443380

DWORD *__fastcall LoadTaggedChunk(DWORD dwTag, int nId, DWORD dwFlags);               // 0x004153a0

void __fastcall PoolFree(void *pAllocation);                                          // 0x00414980
void __fastcall SetRacerTableReady(BYTE bMode);                                       // 0x0043c480
void ClearRacerAnimChunks(void);                                                      // 0x00446030
void FreeBikeSpec(void);                                                              // 0x00405e80

DWORD __fastcall FreeAssetCache(void *pCache);                                        // 0x004152a0

extern BYTE g_abRiderStatsTable[1024];
extern BYTE g_abBikeTypeTable[RACER_SLOT_COUNT * LEVEL_COUNT];
DWORD *__fastcall PoolAlloc(unsigned int nBytes);                              // 0x00414910
#include "TRACKCURSOR.H"
void __fastcall ClearRiderCommands(struct Racer *);                                   // 0x00432b40
struct EntityTemplate;
struct Entity *__fastcall CreateEntity(ObjList *, struct EntityTemplate *pTemplate, int nLane, int nOffset,
                              struct RoadTile *pOwner);                                          // 0x004387a0
int GetRandomInt(void);                                                               // 0x00441750
int __fastcall ReleaseGameResources(int nCode);                                       // 0x00448080
void __fastcall PlaceNodeAtNativeScale(struct RenderNode *pNode, int nX, int nY);                  // 0x0044ffc0

// AllocateBikePool @ 0x00405470 -- no arguments; the bike pool, one 0x32c-byte node per racer.
// FUNCTION: ROADRASH 0x00405470
void AllocateBikePool(void)
{
    g_pBikePool = CreateObjectPool(sizeof(struct Racer), rr95_opponents_count(g_nMaxRacerCount), 0);
}

// AllocateRiderPool @ 0x00405490 -- no arguments; the rider pool, one 0x208-byte node per racer.
// FUNCTION: ROADRASH 0x00405490
void AllocateRiderPool(void)
{
    g_pRiderPool = CreateObjectPool(sizeof(struct Rider), rr95_opponents_count(g_nMaxRacerCount), 0);
}

// ReleaseNetworkRiderBuffers @ 0x004054b0 -- no arguments, declared __cdecl.
// Networked races only: free each rider's two pooled buffers (pOwnedSpec at +0x1dc, pOwnedStats at +0x1e4)
// across the sixteen rider slots and clear the pointers.
// FUNCTION: ROADRASH 0x004054b0
void ReleaseNetworkRiderBuffers(void)
{
    struct Rider **ppRider;

    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        ppRider = g_apRacers.apRiders;
        do {
            if (*ppRider) {
                if ((*ppRider)->pOwnedSpec) {
                    PoolFree((*ppRider)->pOwnedSpec);
                    (*ppRider)->pOwnedSpec = 0;
                }
                if ((*ppRider)->pOwnedStats) {
                    PoolFree((*ppRider)->pOwnedStats);
                    (*ppRider)->pOwnedStats = 0;
                }
            }
            ppRider++;
        } while (ppRider < g_apRacers.apRiders + RACER_SLOT_COUNT);
    }
}

// DestroyRacers @ 0x00405510 -- no arguments, declared __cdecl.
// Holds g_RaceStateCritSec while networked, destroys both racer pools, forgets the
// player and cop, and clears the rider then bike halves of the racer table.
// FUNCTION: ROADRASH 0x00405510
void DestroyRacers(void)
{
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        EnterCriticalSection(&g_RaceStateCritSec);
    }
    SetRacerTableReady(0);
    ReleaseNetworkRiderBuffers();
    ClearRacerAnimChunks();
    DestroyObjectPool(g_pBikePool);
    DestroyObjectPool(g_pRiderPool);
    g_pPlayerRacer = 0;
    g_pCopRacer = 0;
    g_pBikePool = 0;
    g_pRiderPool = 0;
    FreeBikeSpec();
    memset(rr95_field.apRiders, 0, RR95_FIELD_BYTES);
    memset(rr95_field.apBikes, 0, RR95_FIELD_BYTES); rr95_opponents_end(); rr95_rider_colors_race_end();
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        LeaveCriticalSection(&g_RaceStateCritSec);
    }
}

// CopyRacerSnapshotToSpec @ 0x004055b0 -- __fastcall(ECX = racer).
// Copies six of the racer's fields into its rider's spec record,
// nSnapLateral through nSnapRise.
// FUNCTION: ROADRASH 0x004055b0
void __fastcall CopyRacerSnapshotToSpec(struct Racer *pRacer)
{
    struct RacerSpec *pSpec = pRacer->pRider->pSpec;

    pSpec->nSnapForward = pRacer->nZ;
    pSpec->nSnapLateral = pRacer->nLane;
    pSpec->nSnapSpeed = pRacer->nSpeed;
    pSpec->nSnapLateralSpeed = pRacer->nLateralSpeed;
    pSpec->nSnapVerticalSpeed = pRacer->nVerticalSpeed;
    pSpec->nSnapRise = pRacer->nRise;
}

// InitializeRace @ 0x00405600 -- no arguments, declared __cdecl.
// Builds the player and every opponent; in a network race it then leaves g_RaceStateCritSec, which LoadRace entered.
// FUNCTION: ROADRASH 0x00405600
void InitializeRace(void)
{
    int i;
    RosterEntry aRoster[RACER_SLOT_COUNT];
    struct Racer *pRacer;
    RacerStart *pStart;
    int nSlotOffset;

    LoadBikeSpec();
    InitializeEntitySystem();
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        switch (g_nNetworkBikerMode) {
        case 1:
            g_nMaxRacerCount = 9;
            break;
        case 2:
            g_nMaxRacerCount = RACER_SLOT_COUNT;
            break;
        default:
            g_nMaxRacerCount = GetNetworkClientCount() + 1;
            break;
        }
    } else {
        g_nMaxRacerCount = RACER_SLOT_COUNT;
    }
    rr95_opponents_prepare(); AllocateBikePool();
    AllocateRiderPool();
    g_pCopRacer = 0;
    memset(rr95_field.apRiders, 0, RR95_FIELD_BYTES);
    memset(rr95_field.apBikes, 0, RR95_FIELD_BYTES);
    g_bCopNameIndex = 0;
    g_nNextPaceFrame = 0;
    memset(aRoster, 0, sizeof(aRoster));
    BuildRosterTable(aRoster);
    if ((g_bHasJoinedNetwork | g_bIsNetworkHost) && CountRiderDataEntries() > 4) g_pHumanStartGrid = g_aHumanStartGridOver4;
    else g_pHumanStartGrid = g_aHumanStartGrid;

    pStart = rr95_opponents_player_start(&g_pHumanStartGrid[g_abLocalPlayer[PLAYER_CLIENT]]);
    g_pPlayerRacer = (struct Racer *)CreateBikeRiderPair((BYTE *)g_adwHumanBikeTemplate, (BYTE *)g_adwHumanRiderTemplate,
        (BYTE *)g_pSegmentTable[TILE_RING_INDEX(pStart->dwRoadPos)]->apTiles[2],
        pStart->nRoadX, 0, g_bSelectedRacerIndex, g_abLocalPlayer[PLAYER_CLIENT]);
    g_pPlayerRacer->bSlot = g_abLocalPlayer[PLAYER_CLIENT];
    rr95_field.apBikes[0] = g_pPlayerRacer;
    rr95_field.apRiders[0] = g_pPlayerRacer->pRider;
    PublishNitroParamsToGlobals(g_apBikeTypeSpecChunks[g_pPlayerRacer->pRider->pStats->bBikeType]->adwNitro);

    for (i = 1; i < RACERS_BELOW_COP; i++) {
        nSlotOffset = i * sizeof(struct Racer *);
        if ((g_dwGameMode == GAME_MODE_BIG_GAME && g_bSelectedRacerIndex == i) || rr95_opponents_skip(i)) {
            *(struct Racer **)((BYTE *)rr95_field.apBikes + nSlotOffset) = 0;
            *(struct Rider **)((BYTE *)rr95_field.apRiders + nSlotOffset) = 0;
            continue;
        }
        if (aRoster[i].nKind == -1) {
            pStart = &g_pHumanStartGrid[aRoster[i].bClient];
            pRacer = (struct Racer *)CreateBikeRiderPair((BYTE *)g_adwHumanBikeTemplate, (BYTE *)g_adwHumanRiderTemplate,
                (BYTE *)g_pSegmentTable[TILE_RING_INDEX(pStart->dwRoadPos)]->apTiles[2],
                pStart->nRoadX, -1, aRoster[i].bRacer, aRoster[i].bClient);
            pRacer->pRider->pfnUpdate = (void (__fastcall *)(struct Entity *))UpdateRemoteRider;
        } else {
            if (g_abLocalPlayer[PLAYER_LEVEL] > 3) {
                pRacer = (struct Racer *)CreateBikeRiderPair((BYTE *)g_adwAiBikeTemplate, (BYTE *)g_adwAiRiderTemplate,
                    (BYTE *)g_pSegmentTable[TILE_RING_INDEX(RR95_START(g_aAiStartGridLevel5, i).dwRoadPos)]->apTiles[2],
                    RR95_START(g_aAiStartGridLevel5, i).nRoadX, 1, (char)i, aRoster[i].bClient);
            } else {
                pRacer = (struct Racer *)CreateBikeRiderPair((BYTE *)g_adwAiBikeTemplate, (BYTE *)g_adwAiRiderTemplate,
                    (BYTE *)g_pSegmentTable[TILE_RING_INDEX(RR95_START(g_aAiStartGrid, i).dwRoadPos)]->apTiles[2],
                    RR95_START(g_aAiStartGrid, i).nRoadX, 1, (char)i, aRoster[i].bClient);
            }
        }
        if (pRacer) {
            *(struct Racer **)((BYTE *)rr95_field.apBikes + nSlotOffset) = pRacer;
            *(struct Rider **)((BYTE *)rr95_field.apRiders + nSlotOffset) = pRacer->pRider;
        }
    }

    for (i = 1; i < RACERS_BELOW_COP; i++) {
        pRacer = rr95_field.apBikes[i];
        if (pRacer) {
            if (RACER_IS_REMOTE(pRacer)
                || ((pRacer->nRacerKind == 1 || (g_pCopRacer && g_pCopRacer == pRacer))
                    && !((pRacer->nRacerKind == 1 || (g_pCopRacer && g_pCopRacer == pRacer))
                         && g_abNetworkRacerOwner[pRacer->bSlot] == g_pPlayerRacer->bSlot)
                    && g_abNetworkRacerOwner[pRacer->bSlot] != -1)) {
                CopyRacerSnapshotToSpec(pRacer);
            }
        }
    }

    rr95_opponents_spawn(); MarkRacerTableReady();
    rr95_rider_colors_race_begin(); rr95_achievements_race_begin(); ResetForkCommandIndex();
    SelectPackRiderNameSet(rand() % 100);
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        for (i = 1; i < GetNetworkClientCount(); i++) {
            if (rr95_field.apBikes[i] && !GetRiderDataByte(rr95_field.apBikes[i]->bSlot)) {
                DeactivateNetworkRacer(rr95_field.apBikes[i]->bSlot);
            }
        }
        LeaveCriticalSection(&g_RaceStateCritSec);
    }
}

void __fastcall LoadRacerSpecs(struct Racer *pBike, int nWeight, int nType);          // 0x00405ea0

// CreateBikeRiderPair @ 0x00405990 -- __fastcall(ECX = bike template, EDX = rider template),
// stack = track node, road x, kind, racer index, racer id, RET 0x14; EAX = the bike, or null
// if either pool is exhausted. Links the bike and rider, binds the racer's AI and spec records,
// and loads the bike's handling.
// FUNCTION: ROADRASH 0x00405990
struct Racer *__fastcall CreateBikeRiderPair(BYTE *pBikeTemplate, BYTE *pRiderTemplate, BYTE *pOwner, int nRoadX, int nKind, char bRacer, BYTE bSlot)
{
    struct RoadTile *pTile = (struct RoadTile *)pOwner;
    struct Racer *pBike = (struct Racer *)CreateEntity(g_pBikePool, (struct EntityTemplate *)pBikeTemplate, rr95_fork_cop_fix_x(pTile->nCenter, nRoadX), 0, pTile);
    struct Rider *pRider = (struct Rider *)CreateEntity(g_pRiderPool, (struct EntityTemplate *)pRiderTemplate, rr95_fork_cop_fix_x(pTile->nCenter, nRoadX), 0, pTile);

    if (!pBike || !pRider) return 0;
    pBike->bSlot = bSlot;
    pBike->nRacerKind = nKind;
    ClearRiderCommands(pBike);
    pBike->pRider = pRider;
    pBike->pPartner = (struct Entity *)pRider;
    pBike->nMountState = 0;
    pBike->bInWorld = 1;
#if defined(_WIN64)
    pBike->pCourseNode = pTile->pNode; pBike->nCourseOffset = pTile->nNodePosition;
#else
    *(struct TrackCursor *)&pBike->pCourseNode = *(struct TrackCursor *)pBike->pTile;
#endif
    pBike->nPaceTicks = 0;
    pBike->nPaceDistance = 0;
    pBike->nHiddenSpeed = 0;
    pRider->pBike = pBike;
    pRider->pPartner = (struct Entity *)pBike;
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        SetupOpponentAI(pRider, 0, nRoadX, bRacer);
    } else {
        SetupOpponentAI(pRider, rr95_opponents_lane_style(pOwner, GetRandomInt() % 3), nRoadX, bRacer);
    }
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        pRider->pOwnedStats = (struct RiderStats *)PoolAlloc(sizeof(struct RiderStats));
        if (pRider->pOwnedStats) {
#if defined(_WIN64)
            memcpy(pRider->pOwnedStats, &rr95_rider_stats[(unsigned char)bRacer], sizeof(struct RiderStats));
#else
            memcpy(pRider->pOwnedStats, (struct RiderStats *)g_abRiderStatsTable + bRacer, sizeof(struct RiderStats));
#endif
            pRider->pStats = pRider->pOwnedStats;
        } else {
            ReleaseGameResources(-1);
        }
    } else {
#if defined(_WIN64)
        pRider->pStats = &rr95_rider_stats[(unsigned char)bRacer];
#else
        pRider->pStats = (struct RiderStats *)g_abRiderStatsTable + bRacer;
#endif
    }
    // Retail clears the sprite node and then tests it, so the placement never runs.
    pRider->pStats->pSprite = 0;
    if (pRider->pStats->pSprite) {
        PlaceNodeAtNativeScale((struct RenderNode *)pRider->pStats->pSprite, 234, 200);
    }
    pRider->pStats->dwFinishFrame = 0;
    pRider->bContactFrame = 0;
    pRider->nContactTile = 0;
    if (nKind == 0 && g_dwGameMode != GAME_MODE_THRASH) {
        pRider->pStats->bBikeType = g_abLocalPlayer[PLAYER_BIKE];
    } else {
        pRider->pStats->bBikeType = g_abBikeTypeTable[bRacer * LEVEL_COUNT + g_abLocalPlayer[PLAYER_LEVEL]];
    }
    InitializeRacerState(pBike);
    LoadRacerSpecs(pBike, pRider->pStats->nWeight / 2, pRider->pStats->bBikeType);
    if (nKind == 1 || nKind == 2) {
        pBike->nThrottleMax = g_anAiThrottlePercent[g_abLocalPlayer[PLAYER_LEVEL]] * pBike->nThrottleMax / 100;
        pBike->aanGear[0][1] -= 25;
        pBike->aanGear[1][1] -= 15;
        pBike->aanGear[2][1] -= 8;
        pBike->aanGear[3][1] -= 4;
    }
    InitRacerAnimChannel((AnimChannel *)&pBike->dwAnimCans, nKind);
    InitRacerAnimChannel((AnimChannel *)&pRider->dwAnimCans, nKind);
    TickAnimSequenceState((AnimChannel *)&pBike->dwAnimCans);
    // Retail stores the same two zeros on all three paths, after comparing with the player's bike type.
    if (nKind != 2) {
        if (nKind == 0) {
#if defined(_WIN64)
            pRider->pShapePalette = 0;
            pBike->pShapePalette = 0;
#else
            pRider->dwShapePlut = 0;
            pBike->dwShapePlut = 0;
#endif
            return pBike;
        }
        if (g_pPlayerRacer->pRider->pStats->bBikeType != DAT_00464078[bRacer]) {
#if defined(_WIN64)
            pRider->pShapePalette = 0;
            pBike->pShapePalette = 0;
#else
            pRider->dwShapePlut = 0;
            pBike->dwShapePlut = 0;
#endif
            return pBike;
        }
#if defined(_WIN64)
        pRider->pShapePalette = 0;
        pBike->pShapePalette = 0;
#else
        pRider->dwShapePlut = 0;
        pBike->dwShapePlut = 0;
#endif
    }
    return pBike;
}

int __fastcall CalculateRacerFinishDistance(struct Rider *pRacer);                   // 0x00407410
void __fastcall UpdateOpponentBehavior(struct Racer *pRacer);                         // 0x004082f0
#include "AISTEER.H"

// InitializeRacerState @ 0x00405c80 -- __fastcall(ECX = racer); resets a racer for the start line.
// Seeds the rider's nAttack/nWeapon from its pStats record's level row, clears the rival AI's
// target and neighbor slots, sets the steering targets and road distance, then runs one AI pass.
// FUNCTION: ROADRASH 0x00405c80
void __fastcall InitializeRacerState(struct Racer *pRacer)
{
    struct Rider *pRider;

    pRacer->pRider->pStats->nHealthCap =
        pRacer->pRider->pStats->nHealthMax;
    pRacer->pRider->pStats->nHealth =
        pRacer->pRider->pStats->nHealthCap;
    pRacer->pRider->nAttack =
        pRacer->pRider->pStats->anWeaponByLevel[g_abLocalPlayer[PLAYER_LEVEL]];
    pRacer->pRider->nWeapon = pRacer->pRider->nAttack;
    pRacer->pRider->dwWeaponGuard = 0;
    pRacer->pRider->dwHitGuard = 0;
    pRacer->pRider->pSpec->nState = 0;
    pRacer->pRider->pSpec->bUnused164 = 0;
    pRacer->pRider->pSpec->pTarget = 0;
    pRacer->pRider->pSpec->pAhead = 0;
    pRacer->pRider->pSpec->pBehind = 0;
    pRacer->pRider->pSpec->nTargetGrade = 0;
    pRacer->pRider->pSpec->nAheadGrade = 0;
    pRacer->pRider->pSpec->nBehindGrade = 0;
    pRacer->pRider->pSpec->pObstacle = 0;
    pRacer->nBikeHealth = pRacer->nBikeHealthMax;
    SetLaneCruiseTargets(pRacer);
    pRider = pRacer->pRider;
    pRacer->nLane = pRider->pSpec->nTargetLateral;
    pRacer->nPaceTicks = 600;
    pRacer->nPaceDistance = ((g_abLocalPlayer[PLAYER_LEVEL] * 5 + 45) * 200 >> 8) * 600;
    pRacer->nHiddenSpeed = 0;
    pRider->nFinishDistance = CalculateRacerFinishDistance(pRider);
    pRacer->pRider->nPlace = 0;
    pRacer->pRider->nPlaceRefresh = pRacer->pRider->nWakeFrame;
    UpdateOpponentBehavior(pRacer);
}

// LoadBikeSpec @ 0x00405e30 -- no arguments; opens BikeSpec.RSC and caches its fifteen SPEC chunks.
// Retail passes the pooled literals at 0x004642b4 / 0x004642bc / 0x004642c8.
// Named arrays force eight-byte alignment; native four-byte string COMDATs
// preserve this sequence immediately after the throttle percentages at the end of this file.
// Later archive loaders share the same Data/ and .RSC literals through LINK.
// FUNCTION: ROADRASH 0x00405e30
void LoadBikeSpec(void)
{
    int i;

    g_pBikeSpecArchive = OpenIndexedArchive(BuildAssetPath("Data/", "BikeSpec", ".RSC"), 0, 0);
    if (g_pBikeSpecArchive) {
        for (i = 0; i < BIKE_SPEC_COUNT; i++) g_apBikeTypeSpecChunks[i] = (BikeSpec *)LoadTaggedChunk(ASSET_TAG_SPEC, i + 1, ASSET_CHUNK_FLAGS);
    }
}

// FreeBikeSpec @ 0x00405e80 -- no arguments, declared __cdecl.
// Releases the cached asset node through the FreeAssetCache thunk; the pointer
// is cleared on both paths.
// FUNCTION: ROADRASH 0x00405e80
void FreeBikeSpec(void)
{
    if (g_pBikeSpecArchive) {
        FreeAssetCache(g_pBikeSpecArchive);
    }
    g_pBikeSpecArchive = 0;
}

// LoadRacerSpecs @ 0x00405ea0 -- __fastcall(ECX = bike, EDX = rider weight), stack = bike type, RET 4.
// Copies the bike type's SPEC block into the bike, then scales power, braking and lean by mass and rider weight.
// FUNCTION: ROADRASH 0x00405ea0
void __fastcall LoadRacerSpecs(struct Racer *pBike, int nWeight, int nType)
{
    BikeSpec *pSpec = g_apBikeTypeSpecChunks[nType];
    int nMass;
    int nLoad;

    if (!pSpec && !(pSpec = g_apBikeTypeSpecChunks[nType] =
                        (BikeSpec *)LoadTaggedChunk(ASSET_TAG_SPEC, nType + 1, ASSET_CHUNK_FLAGS))) {
        return;
    }
    pBike->bBikeClass = pSpec->bClass;
    pBike->nBounceSpeed = pSpec->nBounceSpeed;
    pBike->nContactSlack = pSpec->nContactSlack;
    pBike->nBounceScale = pSpec->nBounceScale;
    pBike->nGravity = pSpec->nGravity;
    pBike->nRiseLimit = pSpec->nRiseLimit;
    nMass = pSpec->nMass;
    *(BikeHandling *)&pBike->nUnused1C4 = pSpec->handling;

    pBike->nThrottlePower = pBike->nThrottlePower * (nMass + 75) << 8;
    pBike->nBrakePower = pBike->nBrakePower * (nMass + 75) << 8;
    nLoad = nMass + nWeight / 4;
    pBike->nLeanInTime = pBike->nLeanInTime * (nMass + 75) / nLoad;
    pBike->nLeanOutTime = pBike->nLeanOutTime * (nMass + 75) / nLoad;
    pBike->nLeanLimit = 0x2e00;
    pBike->nLeanInStep = 0x2e00 / pBike->nLeanInTime;
    pBike->nLeanOutStep = 0x2e00 / pBike->nLeanOutTime;
    nLoad = nMass + (nWeight - 75) / 8 + 75;
    pBike->nThrottleMax = pBike->nThrottlePower / nLoad;
    pBike->nBrakeMax = pBike->nBrakePower / nLoad;
    pBike->nThrottleRiseStep = pBike->nThrottleMax / (pBike->nThrottleRiseTime < 15 ? pBike->nThrottleRiseTime : 15);
    pBike->nThrottleFallStep = pBike->nThrottleMax / (pBike->nThrottleFallTime < 15 ? pBike->nThrottleFallTime : 15);
    pBike->nBrakeFallStep = pBike->nBrakeMax / (pBike->nBrakeFallTime < 15 ? pBike->nBrakeFallTime : 15);
    pBike->nBrakeRiseStep = pBike->nBrakeMax / (pBike->nBrakeRiseTime < 15 ? pBike->nBrakeRiseTime : 15);
    pBike->nUnused2C4 = 20;
    pBike->nUnusedIdleRpm = 0x2000;
    pBike->nRpm = 0x2000;
}

// Racer pool pointers @ 0x00463ad0 / 0x00463ad4 precede the racer templates below.
// AllocateBikePool @ 0x00405470 and AllocateRiderPool @ 0x00405490 initialize
// them; DestroyRacers @ 0x00405510 clears both. The retail image contains zeros.
// All racer initialization data follows the functions in native order; the
// public name-ID seam and path literals retain their existing addresses.
// GLOBAL: ROADRASH 0x00463ad0
ObjList *g_pBikePool = 0;
// GLOBAL: ROADRASH 0x00463ad4
ObjList *g_pRiderPool = 0;

#include "RACERFLOW.H"
#include "RACERLIFE.H"
#include "RACERCONTACT.H"
#include "RACERVIS.H"

void __fastcall UpdateBikeAnimation(struct Racer *pBike);
void __fastcall HandlePlayerRacerInput(struct Rider *pRider);

// InitializeRace @ 0x00405600 passes these four 0x68-byte records to
// CreateBikeRiderPair @ 0x00405990. Their native data owner follows RACERS's
// two pool pointers, not the much later HandlePlayerRacerInput code.
// Racer templates @ 0x00463ad8 / 0x00463b40 / 0x00463ba8 / 0x00463c10: bike then rider,
// computer racers then humans. The computer pair matches the cop templates in NETCOP.C;
// the human pair has update interval 1 and the rider updates from the input mask.
// GLOBAL: ROADRASH 0x00463ad8
#if defined(_WIN64)
EntityTemplate g_adwAiBikeTemplate[1] = {
#else
DWORD g_adwAiBikeTemplate[26] = {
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
// GLOBAL: ROADRASH 0x00463b40
#if defined(_WIN64)
EntityTemplate g_adwAiRiderTemplate[1] = {
#else
DWORD g_adwAiRiderTemplate[26] = {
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
// GLOBAL: ROADRASH 0x00463ba8
#if defined(_WIN64)
EntityTemplate g_adwHumanBikeTemplate[1] = {
#else
DWORD g_adwHumanBikeTemplate[26] = {
#endif
    3, 4, 1,                                // 0x00: flags, entity kind, update interval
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
// GLOBAL: ROADRASH 0x00463c10
#if defined(_WIN64)
EntityTemplate g_adwHumanRiderTemplate[1] = {
#else
DWORD g_adwHumanRiderTemplate[26] = {
#endif
    0, 8, 1,                                // 0x00
#if defined(_WIN64)
    (RR95EntityDraw)DrawRiderSpriteAndHazardEffect,    // 0x0c
    (RR95EntityUpdate)HandlePlayerRacerInput,            // 0x10
    (RR95EntityUpdate)UpdateRacerPhysicsFrame,           // 0x14
    (RR95EntityLeave)ClampRiderToWorldEdge,             // 0x18
#else
    (DWORD)DrawRiderSpriteAndHazardEffect,    // 0x0c
    (DWORD)HandlePlayerRacerInput,            // 0x10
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


// Rider stats @ 0x00463c78 -- sixteen mutable 0x40-byte records immediately
// after the four racer templates. CreateBikeRiderPair @ 0x00405990 uses a row
// directly offline and copies 0x40 bytes online; SwitchScreen @ 0x00421df0
// reads height/weight at row+0x08/+0x0c. Keep this initialized image beside
// the racer templates, not the much later screen-state code.
#include "OPPONENTDATA.H"


// Per-racer identity map @ 0x00464078. CreateBikeRiderPair @ 0x00405990
// reads one signed byte by racer index at 0x00405c32. It follows the rider-stat
// table and precedes the AI start grids, as in retail. The map retains public
// linkage; the initialization functions and tables now share this owner.
// GLOBAL: ROADRASH 0x00464078
signed char DAT_00464078[RACER_SLOT_COUNT] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };

// AI start grids @ 0x00464088/0x00464108 -- InitializeRace @ 0x00405600
// (__cdecl, no arguments) reads paired road-X/position dwords at slot * 8.
// The racer-name IDs and level-bike table follow these grids, before the human
// grids below. The shared name IDs keep their external users; no code moves.

// Computer rider grid, indexed by roster slot; the second table is used at the fifth level, where the 0-based
// g_abLocalPlayer[PLAYER_LEVEL] is above 3.
// GLOBAL: ROADRASH 0x00464088
RacerStart g_aAiStartGrid[RACER_SLOT_COUNT] = {
    {0x4000, 0x3200}, {0x4000, 0x7b00}, {0x4000, 0x3600}, {0x4000, 0x3800},
    {0xa000, 0x3400}, {0x4000, 0x6200}, {0x2000, 0x6c00}, {0x9000, 0x7600},
    {0x5000, 0x5800}, {0xa000, 0x3300}, {0xa000, 0x3500}, {0xa000, 0x3700},
    {0xa000, 0x3900}, {0x4000, 0x5300}, {0xa000, 0x5d00}, {0x0000, 0x5800}
};
// GLOBAL: ROADRASH 0x00464108
RacerStart g_aAiStartGridLevel5[RACER_SLOT_COUNT] = {
    {0x4000, 0x3200}, {0x4000, 0x7600}, {0x4000, 0x4400}, {0x4000, 0x4e00},
    {0xa000, 0x3600}, {0x4000, 0x6700}, {0x2000, 0x6c00}, {0x9000, 0x7100},
    {0x5000, 0x5d00}, {0xa000, 0x3400}, {0xa000, 0x3800}, {0xa000, 0x4900},
    {0xa000, 0x5300}, {0x4000, 0x5800}, {0xa000, 0x6200}, {0x0000, 0x5800}
};

#include "SESSIONROSTER.H"

// Racer-name IDs @ 0x00464188 -- sixteen dwords between the AI grids and the
// level-bike table. RecordRacerFinish @ 0x00437860 (__fastcall: ECX = rider,
// EDX = finish frame) indexes these with the signed biker ID at spec+0x165.
// The HUD's LookupRacerName @ 0x00446bf0 reads the same table. CHEATS and
// NETCOP also write it; this placement does not make it initialization-private.
// GLOBAL: ROADRASH 0x00464188
int g_anRacerNameLocaleIds[RACER_SLOT_COUNT] = {
    191, 365, 360, 364, 362, 361, 363, 359, 358,
    0, 0, 0, 0, 0, 0, 0
};

// Level-bike table @ 0x004641c8 -- CreateBikeRiderPair @ 0x00405990 and
// SelectPlayerLevel @ 0x004453f0 (__fastcall: ECX = 1-based level) use the
// same [biker * 5 + level] byte. The image puts these eighty bytes after the
// racer-name IDs, not beside the later level-selection callback.

// Bike type per biker and player level, indexed [biker * LEVEL_COUNT + level].
// GLOBAL: ROADRASH 0x004641c8
BYTE g_abBikeTypeTable[RACER_SLOT_COUNT * LEVEL_COUNT] = {
    1, 0, 12, 6, 9,   1, 3, 12, 8, 7,   2, 14, 10, 9, 7,  4, 14, 6, 5, 7,
    4, 3, 12, 8, 7,   1, 3, 10, 5, 7,   1, 3, 12, 8, 7,   2, 14, 6, 9, 7,
    1, 3, 12, 8, 7,   4, 0, 13, 6, 9,   1, 3, 12, 8, 7,   4, 0, 12, 6, 9,
    1, 3, 12, 8, 7,   4, 0, 13, 6, 9,   1, 3, 12, 8, 7,   4, 0, 13, 6, 9
};

// Human grids and opponent tuning @ 0x00464218..0x004642b4 follow the AI grids,
// shared name IDs and level-bike table above in this allocation. Keep the selected
// grid pointer before the throttle array: native array alignment supplies the
// four-byte gap at 0x0046429c without an extra storage definition.

// Human player grid, indexed by network client; the second table is for more than four players.
// GLOBAL: ROADRASH 0x00464218
RacerStart g_aHumanStartGrid[NETWORK_CLIENT_COUNT] = {
    {0x4000, 0x3200}, {-0xe20, 0x3200}, {-0x5c40, 0x3200}, {-0xaa60, 0x3200},
    {0x4000, 0x3300}, {-0xe20, 0x3300}, {-0x5c40, 0x3300}, {-0xaa60, 0x3300}
};
// GLOBAL: ROADRASH 0x00464258
RacerStart g_aHumanStartGridOver4[NETWORK_CLIENT_COUNT] = {
    {0x4000, 0x3300}, {-0xe20, 0x3300}, {-0x5c40, 0x3300}, {-0xaa60, 0x3300},
    {0x4000, 0x3200}, {-0xe20, 0x3200}, {-0x5c40, 0x3200}, {-0xaa60, 0x3200}
};
// GLOBAL: ROADRASH 0x00464298
RacerStart *g_pHumanStartGrid = g_aHumanStartGrid;
// Opponent power percentage per player level.
// GLOBAL: ROADRASH 0x004642a0
int g_anAiThrottlePercent[LEVEL_COUNT] = { 116, 116, 114, 114, 114 };
// The pooled Data/, BikeSpec and .RSC strings of LoadBikeSpec follow this last dword.
// The pace frame remains in RACESETUPSTATE.C, after these path literals;
// the identity map is part of the trailing initialization data above.
