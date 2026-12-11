#if defined(_WIN64)
#include "../compat/entity_template_native.h"
#endif
#include "LIGHTBUILD.H"
#include "TRAFFICVIEW.H"
#include "ACTORNET.H"
#include <string.h>

extern ObjList *g_pTrafficLightPool, *g_pTrafficLightSetPool;
extern BYTE g_bHasJoinedNetwork, g_bIsNetworkHost;
void __fastcall SetTrafficSpacing(signed char bValue);
struct EntityTemplate;
struct Entity *__fastcall AllocateEntity(ObjList *pPool, struct EntityTemplate *pTemplate, int nLane, int nOffset, struct RoadTile *pOwner);
extern WORD g_wNextTrafficLightNumber;
extern DWORD g_dwFrameCounter;
int GetRandomInt(void);
// Declared last: any earlier, CreateTrafficLightSet swaps its clamp comparisons.
extern int g_nTrackScrollBase, g_nRenderFarClip;

// The pole palette's entry 29, which DrawTrafficLight zeroes before every draw.
#define LIGHT_POLE_CLEARED_ENTRY 29
// The template dword AllocateEntity reads as dwKind, in EntityTemplate's layout.
#define LIGHT_TEMPLATE_KIND 1

// AllocateTrafficLightPools @ 0x0041ebf0 -- no arguments; creates both traffic light pools only when neither exists.
// FUNCTION: ROADRASH 0x0041ebf0
void AllocateTrafficLightPools(void)
{
    if (!g_pTrafficLightPool && !g_pTrafficLightSetPool) {
#if defined(_WIN64)
        g_pTrafficLightPool = CreateObjectPool(sizeof(struct TrafficLight), 40, 0);
        g_pTrafficLightSetPool = CreateObjectPool(sizeof(struct TrafficLightSet), 10, 0);
#else
        g_pTrafficLightPool = CreateObjectPool(0x108, 40, 0);
        g_pTrafficLightSetPool = CreateObjectPool(0x114, 10, 0);
#endif
    }
}

// ReleaseTrafficLightPools @ 0x0041ec30 -- no arguments, declared __cdecl.
// Only when both pools exist are they destroyed and cleared; a lone pool stays.
// FUNCTION: ROADRASH 0x0041ec30
void ReleaseTrafficLightPools(void)
{
    if (g_pTrafficLightPool && g_pTrafficLightSetPool) {
        DestroyObjectPool(g_pTrafficLightPool);
        DestroyObjectPool(g_pTrafficLightSetPool);
        g_pTrafficLightPool = 0;
        g_pTrafficLightSetPool = 0;
    }
}

// ProcessTrafficZoneRecord @ 0x0041ec70 -- __fastcall(ECX = traffic-zone record, EDX = tile).
// Network play applies only negative values (traffic speeds), after creating the light set.
// FUNCTION: ROADRASH 0x0041ec70
void __fastcall ProcessTrafficZoneRecord(struct EventRecord *pRecord, struct RoadTile *pTile)
{
    CreateTrafficLightSet(pRecord, pTile);
    if (g_bIsNetworkHost | g_bHasJoinedNetwork) {
        if ((char)pRecord->bParam1 < 0) SetTrafficSpacing((char)pRecord->bParam1);
    } else {
        SetTrafficSpacing((char)pRecord->bParam1);
    }
}

// CreateTrafficLightSet @ 0x0041eca0 -- __fastcall(ECX = traffic-zone record, EDX = tile).
// Allocation failure retains the partial set; a hidden hill crossing has a zero-length amber phase.
// FUNCTION: ROADRASH 0x0041eca0
void __fastcall CreateTrafficLightSet(struct EventRecord *pRecord, struct RoadTile *pTile)
{
    char bKind = (char)pRecord->bType + 1;
    BYTE bHidden, bHill;
    int nStart, nEnd, nBase, nPosition;
    char bLength, bWidth;
    struct RoadTile *pFirst, *pLast, *pOwner;
    struct TrafficLightSet *pSet;
    struct TrafficLight **ppLights;
    int nIndex;

    if (bKind >= 4) return;
    bHidden = !pRecord->bParam2;
    bHill = pTile->pSegment->bBranchCount == 2 && pTile->bShape == 4;
    nBase = (pTile->pSegment->nPosition & ~255) - (pTile->nNodePosition & ~255);
    nStart = pRecord->nStart * 256 + nBase;
    nEnd = pRecord->nEnd * 256;
    pFirst = FindTileAtWorldZ(nStart, pTile);
    pLast = FindTileAtWorldZ(nEnd + nBase - 256, pFirst);
    bLength = (char)((char)pRecord->nEnd - (char)pRecord->nStart - 2);
    bWidth = (char)(pFirst->nLeftWidth / 256 + pFirst->nRightWidth / 256);
    nPosition = pTile->pSegment->nPosition;
    if (nPosition > g_nRenderFarClip) nPosition = g_nRenderFarClip;
    else if (nPosition < g_nTrackScrollBase) nPosition = g_nTrackScrollBase;
    pOwner = FindTileAtWorldZ(nPosition, pTile);
    pSet = (struct TrafficLightSet *)AllocateEntity(g_pTrafficLightSetPool, (struct EntityTemplate *)g_adwTrafficLightSetTemplate, pOwner->nCenter, 0, pOwner);
    if (!pSet) return;
    memcpy(&pSet->nStartZ, pRecord, LIGHT_ZONE_BYTES);
    pSet->bKind = bKind;
    pSet->nStartZ = pSet->nStartZ * 256 + nBase;
    pSet->nEndZ = pSet->nEndZ * 256 + nBase;
    ppLights = pSet->apLights;
    *ppLights = 0;
    pSet->apLights[2] = 0;
    pSet->apLights[1] = 0;
    pSet->apLights[3] = 0;
    if (bHill && bHidden) {
        pSet->anPhaseFrames[0] = 75;
        pSet->anPhaseFrames[1] = 0;
        pSet->anPhaseFrames[2] = 240;
    } else {
        pSet->anPhaseFrames[0] = 600;
        pSet->anPhaseFrames[1] = 180;
        pSet->anPhaseFrames[2] = 780;
    }
    do {
        if (pFirst->nRightWidth / 256 >= 1) {
            *ppLights = AllocateTrafficLight(0, 1, 80, pLast, bLength, pSet);
            if (!*ppLights) break;
        }
        if (pLast->nLeftWidth / 256 >= 1) {
            pSet->apLights[2] = AllocateTrafficLight(2, 0, 176, pFirst, bLength, pSet);
            if (!pSet->apLights[2]) break;
        }
        if (!bHill) {
            if (bKind == 1 || bKind == 2) {
                pSet->apLights[3] = AllocateTrafficLight(3, 0, 80, pLast, bWidth, pSet);
                if (!pSet->apLights[3]) break;
            }
            if (!bHill && (bKind == 1 || bKind == 3)) {
                pSet->apLights[1] = AllocateTrafficLight(1, 1, 176, pFirst, bWidth, pSet);
            }
        }
    } while (0);
    if (bHidden) {
        nIndex = LIGHTS_PER_SET;
        do {
            if (*ppLights) (*ppLights)->pfnDraw = 0;
            ++ppLights;
        } while (--nIndex);
    }
}

// AllocateTrafficLight @ 0x0041ef60 -- __fastcall(ECX = kind, EDX = side), four stack arguments, RET 0x10.
// Interpolates the shoulder midpoint in signed 8.8 arithmetic and publishes the kind before allocation.
// FUNCTION: ROADRASH 0x0041ef60
struct TrafficLight *__fastcall AllocateTrafficLight(DWORD dwKind, int nSide, int nOffset, struct RoadTile *pTile, char bSpan, struct TrafficLightSet *pSet)
{
    struct RoadTile *pNext = pTile->apNext[nSide];
    int nStart = (pTile->anRoadEdge[nSide] + pTile->anOuterEdge[nSide]) / 2 * 256;
    int nEnd = (pNext->anRoadEdge[nSide] + pNext->anOuterEdge[nSide]) / 2 * 256;
    struct TrafficLight *pLight;

    nEnd -= nStart;
    nEnd *= nOffset;
    nEnd /= 256;
#if defined(_WIN64)
    g_adwTrafficLightTemplate[0].dwKind = g_aTrafficLightKindFlags[dwKind];
#else
    g_adwTrafficLightTemplate[LIGHT_TEMPLATE_KIND] = g_aTrafficLightKindFlags[dwKind];
#endif
    nEnd += nStart;
    pLight = (struct TrafficLight *)AllocateEntity(g_pTrafficLightPool, (struct EntityTemplate *)g_adwTrafficLightTemplate, nEnd, nOffset, pTile);
    if (!pLight) return 0;
    pLight->pSet = pSet;
    pLight->nPhase = !(dwKind & 1) * 2;
    pLight->nPhaseTime = 780;
    pLight->dwLightKind = dwKind;
    pLight->bSpan = bSpan;
    pLight->nNetDirty = 1;
    pLight->wId = g_wNextTrafficLightNumber;
    ++g_wNextTrafficLightNumber;
    return pLight;
}

// UpdateTrafficLightPhase @ 0x0041f040 -- __fastcall(ECX = light-set entity).
// Strictly exceeds each phase duration, including zero amber duration; crossing spawns require frame bit 3.
// FUNCTION: ROADRASH 0x0041f040
void __fastcall UpdateTrafficLightPhase(struct TrafficLightSet *pSet)
{
    int nStep = pSet->nElapsed;
    char bIndex = 0, bLane, bRange;
    DWORD dwDirection;
    struct TrafficLight *pLight;
    struct RoadTile *pTile;

    do {
        pLight = pSet->apLights[bIndex];
        if (pLight) {
            pLight->nPhaseTime += nStep;
            if (g_nTrackScrollBase + 256 <= pLight->nZ &&
                pLight->nZ <= g_nRenderFarClip - 512) {
                while (pSet->anPhaseFrames[pLight->nPhase] < pLight->nPhaseTime) {
                    pLight->nPhaseTime -= pSet->anPhaseFrames[pLight->nPhase];
                    pLight->nPhase = (char)pLight->nPhase + 1;
                    if (pLight->nPhase > 2) pLight->nPhase = 0;
                    dwDirection = pLight->dwLightKind;
                    if ((dwDirection & 1) && !pLight->nPhase && (g_dwFrameCounter & 8)) {
                        bLane = 0;
                        pTile = (struct RoadTile *)pLight->pTile;
                        if (pSet->bKind == 1) {
                            bRange = (char)pSet->bLanes / 2;
                            if (dwDirection == 3) bLane = bRange;
                        } else if (pSet->bKind == 2) {
                            dwDirection = 3;
                            bRange = pSet->bLanes;
                        } else {
                            dwDirection = 1;
                            bRange = pSet->bLanes;
                        }
                        bRange = bLane + (char)(GetRandomInt() % bRange);
                        pTile = FindTileAtWorldZ((bRange + 1) * 256 + pSet->nStartZ, pTile);
                        SpawnTrafficVehicle(dwDirection, bRange, dwDirection == 3 ? 0x78000 : -0x78000, pLight, pTile);
                    }
                }
            }
        }
        ++bIndex;
    } while (bIndex < LIGHTS_PER_SET);
}

// HandleTrafficLightDespawnNull @ 0x0041f1e0 -- __cdecl; retail is a single RET.
// FUNCTION: ROADRASH 0x0041f1e0
void HandleTrafficLightDespawnNull(void) {}

// RetireTrafficLightSet @ 0x0041f1f0 -- __fastcall(ECX = light-set entity).
// The four non-null children are marked in slot order, then the set itself; pointers are not cleared.
// FUNCTION: ROADRASH 0x0041f1f0
void __fastcall RetireTrafficLightSet(struct TrafficLightSet *pSet)
{
    char nIndex = 0;
    struct Entity *pLight;

    do {
        pLight = (struct Entity *)pSet->apLights[nIndex];
        if (pLight) ScheduleEntityPoolReturn(pLight);
        ++nIndex;
    } while (nIndex < LIGHTS_PER_SET);
    ScheduleEntityPoolReturn((struct Entity *)pSet);
}

// DrawTrafficLight @ 0x0041f220 -- __fastcall(ECX = light entity, EDX = tile view).
// The lamp follows the first light in the owning set, not the drawing light's own phase.
// FUNCTION: ROADRASH 0x0041f220
void __fastcall DrawTrafficLight(void *pEntity, struct TileView *pView)
{
    enum { LIGHT_OPPOSITE_SIDE = 0x2 };
    struct TrafficLight *pLight = pEntity;
    char bMirror = !(pLight->dwLightKind & LIGHT_OPPOSITE_SIDE);
    struct SpriteState *pSprite;
    struct TrafficLight *pFirstLight;
    int nSize;

    if (!g_pTrafficLightPoleShape) return;
#if defined(_WIN64)
    struct RenderNode *pole = g_pTrafficLightPoleShape; if (pole->pPalette && pole->dwPaletteCount > LIGHT_POLE_CLEARED_ENTRY) pole->pPalette[LIGHT_POLE_CLEARED_ENTRY] = 0;
#else
    ((WORD *)((struct RenderNode *)g_pTrafficLightPoleShape)->dwPlut)[LIGHT_POLE_CLEARED_ENTRY] = 0;
#endif
    pSprite = (struct SpriteState *)&pLight->pSpriteShape;
    pSprite->pShape = g_pTrafficLightPoleShape;
    nSize = pSprite->pShape->nWidth;
    pLight->nAnchorX = CEL_SIZE(nSize) / 2;
    nSize = pSprite->pShape->nHeight;
    pLight->nAnchorY = CEL_SIZE(nSize);
    pLight->dwSpriteFlags = 0;
    if (bMirror) pLight->dwSpriteFlags = SPRITE_MIRROR_X;
    EmitTrackSpriteQuad(pView, pSprite, SPRITE_SCALE_DEFAULT, pLight->nDrawLane / 256,
                        (pLight->nDrawRise >> 8) + pLight->nDrawHeight,
                        pLight->nDrawZ, 1);
    pFirstLight = pLight->pSet->apLights[0];
    if (pFirstLight) {
        pSprite->pShape = g_apTrafficLightLampShape[pFirstLight->nPhase];
        if (pSprite->pShape) {
            EmitTrackSpriteQuad(pView, pSprite, SPRITE_SCALE_DEFAULT, pLight->nDrawLane / 256,
                                (pLight->nDrawRise >> 8) + pLight->nDrawHeight,
                                pLight->nDrawZ, 1);
        }
    }
}

// FindTrafficLightById @ 0x0041f350 -- __fastcall(CX = light id, EDX = output pointer).
// A null first link and the tail sentinel both mean absent; failure leaves the output untouched.
// FUNCTION: ROADRASH 0x0041f350
int __fastcall FindTrafficLightById(short nId, struct TrafficLight **ppEntity)
{
    struct Entity *pEntity = (struct Entity *)g_pEntityList->pHead->pNext;
    DWORD dwMask = ACTOR_LIGHT_MASK;

    if (!pEntity) return 1;
    while (pEntity->pNext) {
        if ((pEntity->dwKind & dwMask) && (short)((struct TrafficLight *)pEntity)->wId == nId) {
            *ppEntity = (struct TrafficLight *)pEntity;
            return 0;
        }
        pEntity = (struct Entity *)pEntity->pNext;
    }
    return 1;
}

// ApplyTrafficLightPacket @ 0x0041f3a0 -- __fastcall(ECX = tag-7 record).
// The two ids can select the same light; the high-nibble phase is then written last.
// FUNCTION: ROADRASH 0x0041f3a0
void __fastcall ApplyTrafficLightPacket(const struct LightReplicationPacket *pRecord)
{
    struct TrafficLight *pEntity;

    if (!FindTrafficLightById(pRecord->wId, &pEntity)) {
        pEntity->nPhase = pRecord->bPhase;
        pEntity->nPhaseTime = pRecord->nPhaseTime;
        pEntity->nNetDirty = 1;
    }
    if (!FindTrafficLightById(pRecord->wFirstId, &pEntity)) {
        pEntity->nPhase = pRecord->bFirstPhase;
        pEntity->nPhaseTime = pRecord->nPhaseTime;
        pEntity->nNetDirty = 1;
    }
}

// Traffic-light resources and set template, in retail's initialized-data order.
// AllocateTrafficLightPools @ 0x0041ebf0 owns the two pools; COURSETABLES.C's
// CEL table publishes the pole and three lamp-phase shapes used by DrawTrafficLight
// @ 0x0041f220. The eight-aligned lamp array preserves the gap at 0x00468eec.
// GLOBAL: ROADRASH 0x00468ee0
ObjList *g_pTrafficLightPool = 0;
// GLOBAL: ROADRASH 0x00468ee4
ObjList *g_pTrafficLightSetPool = 0;
// GLOBAL: ROADRASH 0x00468ee8
void *g_pTrafficLightPoleShape = 0;
// GLOBAL: ROADRASH 0x00468ef0
void *g_apTrafficLightLampShape[3] = {0};

// AllocateTrafficLight @ 0x0041ef60 selects the direction's entity-kind bit.
// UpdateTrafficVehicle and GetNearbyTrafficLightPhase also read this shared table.
// GLOBAL: ROADRASH 0x00468f00
DWORD g_aTrafficLightKindFlags[4] = {0x40, 0x80, 0x100, 0x200};

// CreateTrafficLightSet @ 0x0041eca0 passes this template to AllocateEntity.
// The light template below follows it at 0x00468f30.
// GLOBAL: ROADRASH 0x00468f10
#if defined(_WIN64)
EntityTemplate g_adwTrafficLightSetTemplate[1] = {
    0, 0x400, 30, 0, (RR95EntityUpdate)UpdateTrafficLightPhase, 0, (RR95EntityLeave)RetireTrafficLightSet
#else
DWORD g_adwTrafficLightSetTemplate[7] = {
    0, 0x400, 30, 0, (DWORD)UpdateTrafficLightPhase, 0, (DWORD)RetireTrafficLightSet
#endif
};

// GLOBAL: ROADRASH 0x00468f30
#if defined(_WIN64)
EntityTemplate g_adwTrafficLightTemplate[1] = {
    0, 0x40, 30, (RR95EntityDraw)DrawTrafficLight, 0, 0, (RR95EntityLeave)HandleTrafficLightDespawnNull
#else
DWORD g_adwTrafficLightTemplate[7] = {
    0, 0x40, 30, (DWORD)DrawTrafficLight, 0, 0, (DWORD)HandleTrafficLightDespawnNull
#endif
};
