#if defined(_WIN64)
#include "../compat/entity_template_native.h"
#endif
#include "../compat/race_detail_bridge.h"
#include "../compat/native_120hz_bridge.h"
#include "../compat/upstream_declarations.h"
#include "RACEWIRE.H"

extern int g_nOncomingTrafficSpeed;
extern int g_nOncomingSpawnGap;
extern signed char g_bTrafficSpeed;
extern int g_nOncomingSpawnTimer;
// Declared after g_nOncomingSpawnTimer: first, it swaps a compare in UpdateTrafficSpawnTimers.
extern int g_nBehindSpawnTimer;
extern int g_nAheadSpawnTimer;
extern int g_nForwardSpawnPeriod;
extern signed char g_bTrafficSpacingSetting;
extern int g_nForwardTrafficSpeed;

// Included after the timing globals, which keeps retail's store order in SetTrafficSpacing.
#include "OBJPOOL.H"
#include "TRAFFICART.H"
#include "TRAFFICCONTROL.H"
#include "ACTORNET.H"
#include "LIGHTBUILD.H"
#include "GAMEEVENT.H"
#include "TRAFFICBUILD.H"
#include "TRAFFICVIEW.H"
#include "NEARBYNET.H"
// Declared first and in this order on purpose: otherwise CheckTrafficVehicleInZone swaps a compare.
extern int g_nRenderFarClip, g_nTrackScrollBase;

extern int g_nNetworkTrafficEnabled; // ASSETPATH.C
extern ObjList *g_pTrafficPool;      // bss/HUDDRAWBSS.CPP
void ClearTrafficArtSlots(void);
#define NEARBY_HAZARD_RANGE 512

// InitializeTrafficSystem @ 0x0044db80 -- no arguments, declared __cdecl.
// Network races without the traffic option get no vehicle pool at all; otherwise
// sixteen 0x210-byte vehicles, the course's .CAR art, traffic speed 25 and spacing 6.
// FUNCTION: ROADRASH 0x0044db80
void InitializeTrafficSystem(void)
{
    if ((g_bHasJoinedNetwork | g_bIsNetworkHost) && !g_nNetworkTrafficEnabled) {
        g_pTrafficPool = 0;
        return;
    }
#if defined(_WIN64)
    g_pTrafficPool = CreateObjectPool(sizeof(struct TrafficVehicle), 16, 0);
#else
    g_pTrafficPool = CreateObjectPool(0x210, 16, 0);
#endif
    LoadCourseTrafficArt();
    SetTrafficSpacing(-25);
    SetTrafficSpacing(6);
    g_nAheadSpawnTimer = 0;
    g_nBehindSpawnTimer = -g_nForwardSpawnPeriod;
}

// ReleaseTrafficSystem @ 0x0044dbf0 -- no arguments, declared __cdecl.
// With a live pool, destroy it and clear the art slots; the pool pointer is
// forgotten on both paths.
// FUNCTION: ROADRASH 0x0044dbf0
void ReleaseTrafficSystem(void)
{
    if (g_pTrafficPool) {
        DestroyObjectPool(g_pTrafficPool);
        ClearTrafficArtSlots();
    }
    g_pTrafficPool = 0;
}

// CheckTrafficVehicleInZone @ 0x0044dc10 -- __fastcall(ECX = traffic vehicle), boolean result in AL.
// Side-boundary retirement does not change the return flag; only the loaded-window test does.
// FUNCTION: ROADRASH 0x0044dc10
char __fastcall CheckTrafficVehicleInZone(struct TrafficVehicle *pEntity)
{
    char bInWindow = 0;
    struct RoadTile *pTile;
    struct RingSegment *pSegment;
    int nKind;
    int nPosition;

    if (pEntity->dwDirection & 1) {
        nPosition = pEntity->nZ;
        if (nPosition < g_nRenderFarClip && g_nTrackScrollBase <= nPosition) {
            if (!(((struct RoadTile *)pEntity->pTile)->bEventFlags & 0x20)) bInWindow = 1;
            else if (!pEntity->nZoneEndZ) bInWindow = 1;
            else if (!pEntity->bZoneLanes) bInWindow = 1;
        }
        if (bInWindow) ScheduleEntityPoolReturn((struct Entity *)pEntity);
        pTile = (struct RoadTile *)pEntity->pTile;
        pSegment = pTile->pSegment;
        if (pSegment->bBranchCount == 2) {
            nKind = (int)pEntity->dwDirection;
            if (nKind == 1 && (pTile->bLaneFlags & 1)) {
                if (pTile->anRoadEdge[1] + pSegment->nBranchGap / 2 <
                    pEntity->nLane / 256) ScheduleEntityPoolReturn((struct Entity *)pEntity);
            } else if (nKind == 3 && (pTile->bLaneFlags & 2) &&
                       pEntity->nLane / 256 <
                       pTile->anRoadEdge[0] - pSegment->nBranchGap / 2) {
                ScheduleEntityPoolReturn((struct Entity *)pEntity);
            }
        }
    }
    return !bInWindow;
}

// SetTrafficSpacing @ 0x0044dd00 -- __fastcall(CL = signed value).
// A negative value sets the traffic speed (x100). Otherwise zero means 6, network races quadruple the
// value, and it scales both spawn periods, so a larger value spaces the traffic out.
// FUNCTION: ROADRASH 0x0044dd00
void __fastcall SetTrafficSpacing(signed char bValue)
{
    if (bValue < 0) {
        bValue = -bValue;
        g_bTrafficSpeed = bValue;
        g_nOncomingTrafficSpeed = bValue * 100;
        g_nForwardTrafficSpeed = g_nOncomingTrafficSpeed;
        return;
    }
    if (bValue == 0) {
        bValue = 6;
    }
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        bValue <<= 2;
    }
    g_bTrafficSpacingSetting = bValue;
    g_nOncomingSpawnGap = g_nOncomingTrafficSpeed * bValue * 60 / 256;
    g_nOncomingSpawnTimer = g_nOncomingSpawnGap;
    g_nForwardSpawnPeriod = g_nForwardTrafficSpeed * bValue * 60 / 256;
}

// TILEBUILD.H's value; including that header moves UpdateTrafficSpawnTimers.
#define TILE_RING_COUNT 128
extern struct RingSegment *g_pSegmentTable[TILE_RING_COUNT];
int GetRandomInt(void);

// UpdateTrafficSpawnTimers @ 0x0044dd90 -- __fastcall(ECX = distance/time step).
// Each gate spawns at most once; the reverse-lane random remainder uses unsigned DIV, the others signed IDIV.
// FUNCTION: ROADRASH 0x0044dd90
void __fastcall UpdateTrafficSpawnTimers(int nStep)
{
    struct RoadTile *pTile;
    char bLanes;
    char bLane;

    g_nOncomingSpawnTimer -= (rr95_native120_legacy_tick() ? g_nOncomingTrafficSpeed / 256 : 0) + nStep;
    if (g_nOncomingSpawnTimer < 0) {
        pTile = g_pSegmentTable[TILE_RING_INDEX(g_nRenderFarClip - 256)]->apTiles[0];
        bLanes = (char)(pTile->nLeftWidth / 256);
        if (bLanes > 0) {
            bLane = (char)(-1 - (char)((DWORD)GetRandomInt() % (DWORD)bLanes));
            SpawnTrafficVehicle(TRAFFIC_DIRECTION_REVERSE, bLane, 0, 0, pTile);
        }
        g_nOncomingSpawnTimer += g_nOncomingSpawnGap;
    }
    g_nAheadSpawnTimer -= nStep;
    if (rr95_native120_legacy_tick()) g_nAheadSpawnTimer += g_nForwardTrafficSpeed / 256;
    if (g_nAheadSpawnTimer < 0) {
        pTile = g_pSegmentTable[TILE_RING_INDEX(g_nRenderFarClip - 256)]->apTiles[0];
        bLanes = (char)(pTile->nRightWidth / 256);
        if (bLanes > 0) {
            bLane = (char)(GetRandomInt() % bLanes);
            SpawnTrafficVehicle(TRAFFIC_DIRECTION_FORWARD, bLane, 0, 0, pTile);
        }
        g_nAheadSpawnTimer += g_nForwardSpawnPeriod;
    } else if (g_nAheadSpawnTimer > g_nForwardSpawnPeriod * 2) {
        g_nAheadSpawnTimer = g_nForwardSpawnPeriod * 2;
    }
    g_nBehindSpawnTimer -= nStep;
    if (rr95_native120_legacy_tick()) g_nBehindSpawnTimer += g_nForwardTrafficSpeed / 256;
    if (g_nBehindSpawnTimer > 0) {
        pTile = g_pSegmentTable[TILE_RING_INDEX(g_nTrackScrollBase + 256)]->apTiles[0];
        bLanes = (char)(pTile->nRightWidth / 256);
        if (bLanes > 0) {
            bLane = (char)(GetRandomInt() % bLanes);
            SpawnTrafficVehicle(TRAFFIC_DIRECTION_FORWARD, bLane, 0, 0, pTile);
        }
        g_nBehindSpawnTimer -= g_nForwardSpawnPeriod;
    } else if (g_nBehindSpawnTimer < g_nForwardSpawnPeriod * -2) {
        g_nBehindSpawnTimer = g_nForwardSpawnPeriod * -2;
    }
}

extern int g_nTrafficCarNumber;
struct EntityTemplate;
// Retail keeps nOffset in EBP; its dword in this record is reserved on the stack but never touched.
typedef struct TrafficPlace {
    int nLane;           // 0x00, lateral position passed to CreateEntity
    int nOffset;         // 0x04, track offset passed to CreateEntity
} TrafficPlace;
STATIC_ASSERT(sizeof(TrafficPlace) == 8, TrafficPlaceSize);

enum { TRAFFIC_ART_CROSSING = 0x40000, TRAFFIC_ART_REVERSE = 0x80000,
       TRAFFIC_ART_FORWARD = 0x100000, TRAFFIC_ART_DIRECTIONS = 0x1c0000 };

// SpawnTrafficVehicle @ 0x0044df60 -- __fastcall(ECX = direction, DL = signed lane), lane offset/light/tile on stack.
// The last loaded art type is excluded; selection uses rand before the four GetRandomInt draws.
// FUNCTION: ROADRASH 0x0044df60
void __fastcall SpawnTrafficVehicle(DWORD dwDirection, char bLane, int nLaneOffset, struct TrafficLight *pLight, struct RoadTile *pTile)
{
    int nCrossing;
    TrafficPlace place;
    DWORD dwMask, dwFlags;
    char bType, bCount;
    char abCandidates[52];
    struct TrafficVehicle *pEntity;

    if (!g_pTrafficPool) return;
    if (dwDirection & 1) {
        if (g_bHasJoinedNetwork | g_bIsNetworkHost) return;
        nCrossing = 1;
        place.nLane = nLaneOffset + pTile->nCenter;
        place.nOffset = 128;
    } else {
        place.nLane = (pTile->nCenter + bLane * 250 + 125) * 256;
        place.nOffset = 0;
        nCrossing = 0;
    }
    if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
        if (g_nNetworkRiderAhead && pTile->pSegment->nPosition + place.nOffset > g_pPlayerRacer->nZ) return;
        if (g_nNetworkRiderBehind && pTile->pSegment->nPosition + place.nOffset < g_pPlayerRacer->nZ) return;
    }
    dwMask = TRAFFIC_ART_CROSSING;
    if (!(dwDirection & 1)) dwMask = dwDirection == 2 ? TRAFFIC_ART_REVERSE : TRAFFIC_ART_FORWARD;
    bCount = 0;
    for (bType = 0; bType < g_nTrafficTypeCount - 1; ++bType) {
        dwFlags = GetTrafficVehicleFlags(bType);
        if (!(dwFlags & TRAFFIC_ART_DIRECTIONS) || (dwMask & dwFlags)) abCandidates[bCount++] = bType;
    }
    if (bCount <= 0) return;
    bType = abCandidates[rand() % bCount];
#if defined(_WIN64)
    rr95_apply_traffic_tuning(g_adwTrafficEntityTemplate, &g_aTrafficTypeTemplateRows[dwDirection]);
#else
    memcpy(g_adwTrafficEntityTemplate + TRAFFIC_TEMPLATE_ROW, g_aTrafficTypeTemplateRows[dwDirection],
           sizeof(g_aTrafficTypeTemplateRows[0]));
#endif
    pEntity = (struct TrafficVehicle *)CreateEntity(g_pTrafficPool, (struct EntityTemplate *)g_adwTrafficEntityTemplate, place.nLane, place.nOffset, pTile);
    if (!pEntity) return;
    pEntity->nSnapshotDue = nCrossing;
    pEntity->nCruiseSpeed = (GetRandomInt() & 0x7f) + 192;
    pEntity->bUnusedRandomA = (BYTE)GetRandomInt();
    pEntity->bUnusedRandomB = (BYTE)GetRandomInt();
    pEntity->bUnusedRandomC = (BYTE)GetRandomInt();
    ++g_nTrafficCarNumber;
    pEntity->nNetId = g_nTrafficCarNumber;
    pEntity->nNetAge = 0;
    pEntity->dwDirection = dwDirection;
    if (pLight) {
        memcpy(&pEntity->nZoneStartZ, &pLight->pSet->nStartZ, LIGHT_ZONE_BYTES);
    } else {
        pEntity->nZoneStartZ = 0;
        pEntity->nZoneEndZ = 0;
        pEntity->bZoneKind = 0;
        pEntity->bZoneLanes = 0;
        pEntity->bZoneDensity = 0;
        pEntity->bZoneVisible = 0;
    }
    pEntity->nSteerLateral = 0;
    pEntity->nSteerForward = 0;
    pEntity->bLane = bLane;
    pEntity->pLight = pLight;
    pEntity->pLeader = 0;
    pEntity->bHit = 0;
    pEntity->nStallTimer = 0;
    pEntity->bArtType = bType;
    pEntity->nStoredZ = pEntity->nZ;
    InitializeTrafficVehicleAnim((AnimChannel *)&pEntity->dwAnimCans, pEntity->bArtType);
    CheckTrafficVehicleInZone(pEntity);
}

extern DWORD g_dwNextHazardActorNum;

// Synchronization @ 0x0044e5a0 follows the packet receivers below, then the vehicle update and the
// collision/replication tail from 0x0044efa0.

// Initialized traffic state, 0x00475688..0x00475727. ReplicateNearbyRiders sets the two network-rider gates
// that SpawnTrafficVehicle tests.
// GLOBAL: ROADRASH 0x00475688
int g_nNetworkRiderAhead = 0;
// GLOBAL: ROADRASH 0x0047568c
int g_nNetworkRiderBehind = 0;

// Unreferenced four-byte image table before g_aTrafficTypeSpeedSign at 0x00475694.
// Its role is unknown; it is separate from that live table.
// GLOBAL: ROADRASH 0x00475690
unsigned char DAT_00475690[4] = {0, 1, 0, 0xff};
// Retail keeps TRAFFICSTEP.C's speed signs right after the unreferenced table.
// GLOBAL: ROADRASH 0x00475694
signed char g_aTrafficTypeSpeedSign[4] = {1, 0, -1, 0};


// Retail keeps the spawn code's entity template and rows right after TRAFFICSTEP's speed signs.
// GLOBAL: ROADRASH 0x00475698
#if defined(_WIN64)
EntityTemplate g_adwTrafficEntityTemplate[1] = {
    3, 0x10, 10, (RR95EntityDraw)DrawTrafficVehicleSprite,
    (RR95EntityUpdate)UpdateTrafficVehicle, (RR95EntityUpdate)UpdatePassiveEntityMotion, 0,
#else
DWORD g_adwTrafficEntityTemplate[0x68 / 4] = {
    3, 0x10, 10, (DWORD)DrawTrafficVehicleSprite,
    (DWORD)UpdateTrafficVehicle, (DWORD)UpdatePassiveEntityMotion, 0,
#endif
    232, 188, 50, 10, 111, (DWORD)-3840, 1024, 74, 1, 128,
#if defined(_WIN64)
    0x4000, 64, 0x2300, 192, 1800, (RR95EntityUpdate)HandleTrafficVehicleCollision,
#else
    0x4000, 64, 0x2300, 192, 1800, (DWORD)HandleTrafficVehicleCollision,
#endif
    0, 0, 0
};
// Traffic rows, one per spawn direction, copied over the template from nHalfWidth: odd directions
// cross the road, so their lateral nHalfWidth is 0xa000 instead of 0x4000.
// GLOBAL: ROADRASH 0x00475700
#if defined(_WIN64)
RR95TrafficTuning g_aTrafficTypeTemplateRows[4] = {
    {0x4000, 64, 0x2300, 192, 1800, (RR95EntityUpdate)HandleTrafficVehicleCollision},
    {0xa000, 64, 0x2300, 192, 1800, (RR95EntityUpdate)HandleTrafficVehicleCollision},
    {0x4000, 64, 0x2300, 192, 1800, (RR95EntityUpdate)HandleTrafficVehicleCollision},
    {0xa000, 64, 0x2300, 192, 1800, (RR95EntityUpdate)HandleTrafficVehicleCollision}
#else
DWORD g_aTrafficTypeTemplateRows[4][6] = {
    {0x4000, 64, 0x2300, 192, 1800, (DWORD)HandleTrafficVehicleCollision},
    {0xa000, 64, 0x2300, 192, 1800, (DWORD)HandleTrafficVehicleCollision},
    {0x4000, 64, 0x2300, 192, 1800, (DWORD)HandleTrafficVehicleCollision},
    {0xa000, 64, 0x2300, 192, 1800, (DWORD)HandleTrafficVehicleCollision}
#endif
};



// TILEBUILD.H's value; including that header moves RebuildTrafficVehicleFromPacket.
#define TILE_RING_COUNT 128
struct EntityTemplate;


// ReceiveTrafficPacket @ 0x0044e220 -- __fastcall(ECX = tag-6 record); first matching traffic entity is synchronized, otherwise created.
// FUNCTION: ROADRASH 0x0044e220
void __fastcall ReceiveTrafficPacket(const struct TrafficReplicationPacket *pRecord)
{
    struct TrafficVehicle *pEntity;
    int nId;

    if (!pRecord) return;
    nId = pRecord->nNetId;
    pEntity = (struct TrafficVehicle *)g_pEntityList->pHead->pNext;
    while (pEntity->pNext) {
        if (pEntity->dwKind == 0x10 && pEntity->nNetId == nId) {
            SyncTrafficVehicleFromPacket(pEntity, pRecord);
            return;
        }
        pEntity = (struct TrafficVehicle *)pEntity->pNext;
    }
    RebuildTrafficVehicleFromPacket(pRecord);
}

// RebuildTrafficVehicleFromPacket @ 0x0044e270 -- __fastcall(ECX = tag-6 record); allocates a missing vehicle.
// The x87 curve uses separate 0.25f and 54.0f multiplies; template tuning is copied even when the pool is empty.
// FUNCTION: ROADRASH 0x0044e270
void __fastcall RebuildTrafficVehicleFromPacket(const struct TrafficReplicationPacket *pRecord)
{
    BYTE bKind;
    int nPosition, nAge, nAgedVelocity, nId;
    // Retail keeps the offset in EAX; its dword in this pair is reserved on the stack but never touched.
    struct { int nLane; int nOffset; } place;
    int nCrossing, nTime, nCurve, nLinear, nStep;
    struct TrafficLight *pLight;
    struct RoadTile *pTile;
    struct TrafficVehicle *pEntity;
    struct TrafficLightSet *pLightData;
    float fCurve;

    bKind = pRecord->bDirection;
    nAge = g_dwFrameCounter - pRecord->dwFrame;
    nPosition = pRecord->nPosition;
    if (bKind == 1) nAgedVelocity = ((nAge - 4) / 2) * 54 + pRecord->nVelocity;
    else nAgedVelocity = ((4 - nAge) / 2) * 54 + pRecord->nVelocity;
    nId = pRecord->nNetId;
    pLight = 0;
    if (!g_pTrafficPool) return;
    if (bKind & 1) {
        nTime = nAge - 2;
        nLinear = ((abs(nAgedVelocity + pRecord->nVelocity) * nTime < 0) - 1) & nTime;
        if (nTime >= 0) nCurve = ((nTime * nTime < 0) - 1) & nTime;
        else nCurve = 0;
        if (nTime >= 0) nStep = nTime * 2;
        else nStep = 0;
        fCurve = (nCurve + nStep) * 0.25f;
        nStep = (int)(fCurve * 54.0f + nLinear);
        if (bKind == 3) nStep = -nStep;
        pTile = g_pSegmentTable[TILE_RING_INDEX(nPosition)]->apTiles[0];
        place.nLane = nStep + pRecord->nLane + pTile->nCenter;
        nCrossing = 1;
        place.nOffset = 128;
    } else {
        nPosition += (pRecord->nVelocity * nAge) / 480;
        pTile = g_pSegmentTable[TILE_RING_INDEX(nPosition)]->apTiles[0];
        place.nLane = (pTile->nCenter + pRecord->bLane * 250 + 125) * 256;
        place.nOffset = abs(nPosition - pTile->pSegment->nPosition);
        nCrossing = 0;
    }
#if defined(_WIN64)
    rr95_apply_traffic_tuning(g_adwTrafficEntityTemplate, &g_aTrafficTypeTemplateRows[(signed char)bKind]);
#else
    memcpy(g_adwTrafficEntityTemplate + TRAFFIC_TEMPLATE_ROW, g_aTrafficTypeTemplateRows[(signed char)bKind],
           sizeof(g_aTrafficTypeTemplateRows[0]));
#endif
    pEntity = (struct TrafficVehicle *)(CreateEntity(g_pTrafficPool, (struct EntityTemplate *)g_adwTrafficEntityTemplate, place.nLane, place.nOffset, pTile));
    if (!pEntity) return;
    pEntity->nSnapshotDue = nCrossing;
    pEntity->nCruiseSpeed = (GetRandomInt() & 0x7f) + 192;
    pEntity->bUnusedRandomA = (BYTE)GetRandomInt();
    pEntity->bUnusedRandomB = (BYTE)GetRandomInt();
    pEntity->bUnusedRandomC = (BYTE)GetRandomInt();
    *(int *)&pEntity->dwDirection = (signed char)bKind;
    pEntity->nZoneStartZ = 0;
    pEntity->nZoneEndZ = 0;
    pEntity->bZoneKind = 0;
    pEntity->bZoneLanes = 0;
    pEntity->bZoneDensity = 0;
    pEntity->bZoneVisible = 0;
    pEntity->pLight = 0;
    // Two identical copies: VC4 merges them and keeps pLight in retail's stack slot.
    if (pRecord->nLightId != -1) {
        if (!pLight) {
            if (!FindTrafficLightById(pRecord->nLightId, &pLight)) {
                pLightData = pLight->pSet;
                memcpy(&pEntity->nZoneStartZ, &pLightData->nStartZ, LIGHT_ZONE_BYTES);
                pEntity->pLight = pLight;
            }
        } else {
            pLightData = pLight->pSet;
            memcpy(&pEntity->nZoneStartZ, &pLightData->nStartZ, LIGHT_ZONE_BYTES);
            pEntity->pLight = pLight;
        }
    }
    pEntity->bLane = pRecord->bLane;
#if defined(_WIN64)
    pEntity->pLeader = 0;
#else
    *(int *)&pEntity->pLeader = 0;
#endif
    pEntity->bHit = 0;
    pEntity->nStallTimer = 0;
    pEntity->bArtType = pRecord->bArtType;
    pEntity->nStoredZ = pEntity->nZ;
    pEntity->nNetId = nId;
    pEntity->nNetAge = nAge;
    if (bKind & 1) {
        nStep = pRecord->nVelocity + nAgedVelocity;
        pEntity->nVelLateral = nStep;
        pEntity->nLateralSpeed = abs(nStep);
    } else {
        pEntity->nVelForward = pRecord->nVelocity;
        pEntity->nSpeed = abs(pRecord->nVelocity);
    }
    InitializeTrafficVehicleAnim((AnimChannel *)&pEntity->dwAnimCans, pEntity->bArtType);
    CheckTrafficVehicleInZone(pEntity);
}

// SyncTrafficVehicleFromPacket @ 0x0044e5a0 -- __fastcall(ECX = traffic vehicle, EDX = tag-6 record).
// The signed-product gates and the x87 multiplies by 0.25f and 54.0f are retail's.
// FUNCTION: ROADRASH 0x0044e5a0
void __fastcall SyncTrafficVehicleFromPacket(struct TrafficVehicle *pEntity, const struct TrafficReplicationPacket *pRecord)
{
    int nAge;
    int nPosition;
    BYTE bKind;
    int nAgedVelocity;
    int nTime;
    int nLinear;
    int nCurve;
    int nStep;
    float fCurve;

    if (pEntity && pRecord) {
        nAge = g_dwFrameCounter - pRecord->dwFrame;
        if (pEntity->nNetAge && abs(pEntity->nNetAge) > abs(nAge)) {
            nPosition = pRecord->nPosition;
            bKind = pRecord->bDirection;
            if (bKind == 1) nAgedVelocity = ((nAge - 4) / 2) * 54 + pRecord->nVelocity;
            else nAgedVelocity = ((4 - nAge) / 2) * 54 + pRecord->nVelocity;
            if (bKind & 1) {
                nTime = nAge - 2;
                nLinear = ((abs(nAgedVelocity + pRecord->nVelocity) * nTime < 0) - 1) & nTime;
                if (nTime >= 0) nCurve = ((nTime * nTime < 0) - 1) & nTime;
                else nCurve = 0;
                if (nTime >= 0) nStep = nTime * 2;
                else nStep = 0;
                // A separate float expression preserves both retail FMULs instead of folding 13.5f.
                fCurve = (nCurve + nStep) * 0.25f;
                nStep = (int)(fCurve * 54.0f + nLinear);
                if (bKind == 3) nStep = -nStep;
                pEntity->nLane = pRecord->nLane + nStep;
                nStep = pRecord->nVelocity + nAgedVelocity;
                pEntity->nVelLateral = nStep;
                pEntity->nLateralSpeed = abs(nStep);
                return;
            }
            pEntity->nZ = (pRecord->nVelocity * nAge) / 480 + nPosition;
            pEntity->nVelForward = pRecord->nVelocity;
            pEntity->nSpeed = abs(pRecord->nVelocity);
        }
    }
}

#include "CAMERAFRAME.H"

extern int g_nTrackPosition;

// UpdateTrafficVehicle @ 0x0044e710 -- __fastcall(ECX = traffic vehicle), the update callback in g_adwTrafficEntityTemplate.
// The second lane retry observes the first retry's byte write; it is not an alternative branch.
// FUNCTION: ROADRASH 0x0044e710
void __fastcall UpdateTrafficVehicle(struct TrafficVehicle *pEntity)
{
    // The FORK_EVENT_* pair is TILEFORK.H's; including that header moves this function.
    enum { TRAFFIC_TYPES = 0x3f, VEHICLE_TYPE = 0x10, RACER_TYPES = 0x0c,
           LIGHT_CAUTION = 1, LIGHT_STOP = 2, FORK_EVENT_BEFORE_SPLIT = 3, FORK_EVENT_AFTER_MERGE = 1 };
    char bLimited = 0, bChangingLane = 0, bAccelerate = 0;
    char bLane;
    int nMaximum, nAcceleration, nLightSpan, nTargetDistance, nDelta, nFollowDistance, nDistance;
    int nTargetSpeed, nDesired, nSpeed, nValid, nGap, nStoppingDistance, nPhase;
    int nBoundary, nDirection, nRange, nLightDistance, nCandidate;
    struct RoadTile *pLaneTile;
    struct TrafficLight *pLight;
    int *pOffset;
    AnimChannel *pChannel;

    if (!CheckTrafficVehicleInZone(pEntity)) return;
    if (pEntity->nStallTimer) {
        pEntity->nStallTimer -= pEntity->nElapsed;
        if (pEntity->nStallTimer < 0) pEntity->nStallTimer = 0;
    }
    if (pEntity->dwDirection & 1) {
        if ((DWORD)(pEntity->nZ - g_nTrackPosition) + 0x400 > 0x2800) pEntity->bFlags &= ~3;
        else pEntity->bFlags |= 3;
    }

    nMaximum = (int)g_bTrafficSpeed * pEntity->nCruiseSpeed >> 8;
    nDesired = nMaximum;
    nSpeed = pEntity->nSpeed;
    nSpeed = (nSpeed >> 9) + ((nSpeed >> 12) + (nSpeed >> 7));
    nStoppingDistance = nSpeed * 0x300 >> 8;
    nGap = nStoppingDistance > 20 ? nStoppingDistance : 20;
    nFollowDistance = nGap * 2;
    nTargetDistance = 1000;
    if (!pEntity->pLight && !(*(int *)&pEntity->dwDirection & 1)) {
        nDirection = *(int *)&pEntity->dwDirection;
        pEntity->pLight = (struct TrafficLight *)FindEntityOfKindToward((struct Entity *)pEntity, g_aTrafficLightKindFlags[nDirection],
            nDirection, (nFollowDistance + 0x80) * 16);
    }
    pEntity->pLeader = FindEntityOfKindInLane((struct Entity *)pEntity, (char)(BYTE)pEntity->bLane, pEntity->dwDirection,
        TRAFFIC_TYPES, nFollowDistance * 16);
    if (pEntity->pLeader) {
        nTargetDistance = GetDistanceToward(&pEntity->nZ, &pEntity->pLeader->nZ,
            pEntity->dwDirection);
        if ((nFollowDistance + nGap) / 2 > nTargetDistance &&
            !(pEntity->pLeader->dwKind & VEHICLE_TYPE)) {
            nDirection = *(int *)&pEntity->dwDirection;
            if (nDirection == TRAFFIC_DIRECTION_FORWARD) {
                if (pEntity->nVelForward > pEntity->pLeader->nVelForward) {
                    bLane = (BYTE)pEntity->bLane;
                    if (bLane) {
                        pEntity->bLane = --bLane;
                    } else if (((struct RoadTile *)pEntity->pStepToTile)->nRightWidth / 256 > bLane + 1) {
                        pEntity->bLane = ++bLane;
                    } else goto follow;
                    bChangingLane = 1;
                }
            } else if (nDirection == TRAFFIC_DIRECTION_REVERSE &&
                       !(pEntity->pLeader->dwKind & RACER_TYPES)) {
                bLane = (BYTE)pEntity->bLane;
                if (bLane < -1) {
                    pEntity->bLane = ++bLane;
                    bChangingLane = 1;
                } else if (((struct RoadTile *)pEntity->pStepToTile)->nLeftWidth / 256 > -bLane) {
                    pEntity->bLane = --bLane;
                    bChangingLane = 1;
                }
            }
        }
follow:
        if (!bChangingLane && nTargetDistance < nFollowDistance) {
            nDirection = *(int *)&pEntity->dwDirection;
            switch (nDirection) {
            case TRAFFIC_DIRECTION_FORWARD: nTargetSpeed = pEntity->pLeader->nVelForward; break;
            case TRAFFIC_DIRECTION_POSITIVE: nTargetSpeed = pEntity->pLeader->nVelLateral; break;
            case TRAFFIC_DIRECTION_REVERSE: nTargetSpeed = -pEntity->pLeader->nVelForward; break;
            default: nTargetSpeed = -pEntity->pLeader->nVelLateral; break;
            }
            nDesired = CalculateFollowSpeed(&pEntity->nZ, nSpeed, nMaximum, 0,
                &pEntity->pLeader->nZ, (nTargetSpeed >> 9) + (nTargetSpeed >> 12) + (nTargetSpeed >> 7),
                300, nFollowDistance, -nGap, nDirection);
            bLimited = 1;
        }
    }

    nDirection = *(int *)&pEntity->dwDirection;
    if (!(nDirection & 1)) {
        if (nDirection == TRAFFIC_DIRECTION_FORWARD) {
            bLane = (BYTE)pEntity->bLane;
            nValid = bLane >= 0 && ((struct RoadTile *)pEntity->pStepToTile)->nRightWidth / 256 > bLane;
        } else {
            bLane = (BYTE)pEntity->bLane;
            nValid = bLane < 0 && ((struct RoadTile *)pEntity->pStepToTile)->nLeftWidth / 256 >= -bLane;
        }
        if (!nValid) {
            pLaneTile = (struct RoadTile *)pEntity->pStepToTile;
            if (nDirection == TRAFFIC_DIRECTION_FORWARD) {
                if (pLaneTile->pSegment->nForkEvent != FORK_EVENT_BEFORE_SPLIT) pLaneTile = pLaneTile->apNext[0];
            } else if (pLaneTile->pSegment->nForkEvent != FORK_EVENT_AFTER_MERGE) pLaneTile = pLaneTile->apPrev[0];
            if (nDirection == TRAFFIC_DIRECTION_FORWARD) {
                bLane = (BYTE)pEntity->bLane;
                nValid = bLane >= 0 && pLaneTile->nRightWidth / 256 > bLane;
            } else {
                bLane = (BYTE)pEntity->bLane;
                nValid = bLane < 0 && -bLane <= pLaneTile->nLeftWidth / 256;
            }
            if (!nValid) {
                nDelta = nDirection == TRAFFIC_DIRECTION_FORWARD ? -1 : 1;
                if (nDirection == TRAFFIC_DIRECTION_FORWARD) {
                    nCandidate = (char)(BYTE)pEntity->bLane + nDelta;
                    nValid = nCandidate >= 0 && pLaneTile->nRightWidth / 256 > nCandidate;
                } else {
                    nCandidate = (char)(BYTE)pEntity->bLane + nDelta;
                    nValid = nCandidate < 0 && pLaneTile->nLeftWidth / 256 >= -nCandidate;
                }
                if (nValid) *(char *)&pEntity->bLane += (char)nDelta;
                if (pEntity->dwDirection == TRAFFIC_DIRECTION_FORWARD) {
                    nCandidate = (char)(BYTE)pEntity->bLane - nDelta;
                    nValid = nCandidate >= 0 && nCandidate < pLaneTile->nRightWidth / 256;
                } else nValid = (char)(BYTE)pEntity->bLane - nDelta < 0 && nDelta - (char)(BYTE)pEntity->bLane <= pLaneTile->nLeftWidth / 256;
                if (nValid) *(char *)&pEntity->bLane -= (char)nDelta;
                else {
                    bLimited = 1;
                    nDesired = 0;
                    nTargetDistance = 0;
                }
            }
        }
    }

    pLight = pEntity->pLight;
    if (pLight && nDesired > 0) {
        nDirection = pEntity->dwDirection;
        switch (nDirection) {
        case TRAFFIC_DIRECTION_FORWARD:
            nBoundary = pLight->pSet->nStartZ + 0xa0;
            nLightSpan = pLight->nZ - nBoundary + pEntity->nHalfLength;
            nLightDistance = (nBoundary - pEntity->nZ - pEntity->nHalfLength) >> 4;
            break;
        case TRAFFIC_DIRECTION_POSITIVE:
            nBoundary = ((struct RoadTile *)pEntity->pTile)->anRoadEdge[0] - 0x60;
            nLightSpan = (pEntity->nHalfWidth >> 8) + (pLight->nLane / 256 - nBoundary);
            nLightDistance = (nBoundary * 256 - pEntity->nLane - pEntity->nHalfWidth) >> 12;
            break;
        case TRAFFIC_DIRECTION_REVERSE:
            nBoundary = pLight->pSet->nEndZ - 0xa0;
            nLightSpan = nBoundary - pLight->nZ + pEntity->nHalfLength;
            nLightDistance = (pEntity->nZ - nBoundary - pEntity->nHalfLength) >> 4;
            break;
        default:
            nBoundary = ((struct RoadTile *)pEntity->pTile)->anRoadEdge[1] + 0x60;
            nLightSpan = (pEntity->nHalfWidth >> 8) - pLight->nLane / 256 + nBoundary;
            nLightDistance = (pEntity->nLane - nBoundary * 256 - pEntity->nHalfWidth) >> 12;
            break;
        }
        if (nDesired > 0 && !(nDirection & 1) && pEntity->nElapsed * nDesired * 200 > nLightDistance * 4096) {
            if (nDirection == TRAFFIC_DIRECTION_FORWARD) {
                if (((struct RoadTile *)pLight->pTile)->nRightWidth / 256 < 1) nDesired = 0;
            } else if (((struct RoadTile *)pLight->pTile)->nLeftWidth / 256 < 1) nDesired = 0;
        }
        if (nDesired > 0 && nTargetDistance >= nLightDistance) {
            if (nLightDistance < -6 && -(nLightSpan >> 4) > nLightDistance) pEntity->pLight = 0;
            else {
                nPhase = pLight->nPhase;
                switch (nPhase) {
                case LIGHT_CAUTION:
                    nDistance = nStoppingDistance;
                case LIGHT_STOP:
                    if (nPhase == LIGHT_STOP) nDistance = -6;
                    nRange = nFollowDistance > 25 ? nFollowDistance : 25;
                    if (nLightDistance <= nDistance) {
                        if (!bLimited) bAccelerate = 1;
                    } else if (nLightDistance < nRange) {
                        nDesired = 0;
                        if (nLightDistance > 0) {
                            nDesired = CalculateFollowSpeed(&pEntity->nZ, nSpeed, nMaximum, 0,
                                (int *)&pLight->nZ, 0, 300, nRange, -(nLightSpan >> 4), nDirection);
                            while (pEntity->nElapsed * nDesired * 100 > nLightDistance * 4096) nDesired /= 2;
                        }
                    }
                }
            }
        }
    }

    pEntity->nSteerForward = g_aTrafficTypeSpeedSign[*(int *)&pEntity->dwDirection] * 800;
    if (bChangingLane) {
        pOffset = (int *)&pEntity->nSteerLateral;
        *pOffset += ((((struct RoadTile *)pEntity->pTile)->nCenter + (char)(BYTE)pEntity->bLane * 250 + 125) * 256 -
            pEntity->nLane - *pOffset) / 2;
    } else {
        pOffset = (int *)&pEntity->nSteerLateral;
        *pOffset = (((struct RoadTile *)pEntity->pTile)->nCenter + (char)(BYTE)pEntity->bLane * 250 + 125) * 256 -
            pEntity->nLane;
    }
    if (*(int *)&pEntity->dwDirection == TRAFFIC_DIRECTION_POSITIVE) {
        *pOffset = 0x32000;
        pEntity->nSteerForward = 0;
    }
    if (*(int *)&pEntity->dwDirection == TRAFFIC_DIRECTION_NEGATIVE) {
        *pOffset = -0x32000;
        pEntity->nSteerForward = 0;
    }
    if (pEntity->nStallTimer > 0) nDesired = 0;
    if (nDesired < 0) nDesired = 0;
    if (bAccelerate) nDesired *= 2;
    nAcceleration = 18;
    if (nDesired / 2 > nSpeed || bAccelerate) nAcceleration = 36;
    ApplyTrafficHeadingFromOffset((struct Entity *)pEntity, pOffset, nDesired * 100,
        pEntity->nCruiseSpeed * nAcceleration >> 8);
    pChannel = (AnimChannel *)&pEntity->dwAnimCans;
    if (rr95_race_detail_select_car(pChannel)) return; nDistance = AbsDifference(pEntity->nZ, g_nCameraZ);
    if (nDistance > 0xa00 && *(int *)pChannel->ppSequences[2] != -1) SetRiderAnimSequence(pChannel, 2);
    else if (nDistance > 0x500 && *(int *)pChannel->ppSequences[1] != -1) SetRiderAnimSequence(pChannel, 1);
    else SetRiderAnimSequence(pChannel, 0);
    TickAnimSequenceState(pChannel);
}

// HandleTrafficVehicleCollision @ 0x0044efa0 -- __fastcall(ECX = traffic vehicle).
// Offline player collisions alone draw randomness; the timer arm still runs for network collisions.
// Reading through the integer address keeps the collider read below the timer write.
// FUNCTION: ROADRASH 0x0044efa0
void __fastcall HandleTrafficVehicleCollision(struct TrafficVehicle *pEntity)
{
    enum { COLLISION_EVENT = 18, COLLISION_DELAY = 60, RACER_COLLISION_DELAY = 240, RACER_MASK = 0x0c };
#if defined(_WIN64)
    struct TrafficVehicle *dwEntity = pEntity;
#else
    DWORD dwEntity = (DWORD)pEntity;
#endif

    if (!(g_bHasJoinedNetwork | g_bIsNetworkHost) && ((struct TrafficVehicle *)dwEntity)->pCollider == (struct Entity *)g_pPlayerRacer) {
        if (rand() % 10 == 1 && pEntity->dwDirection) {
            QueueAudioEvent(COLLISION_EVENT, (DWORD *)&pEntity->nZ, (DWORD *)&pEntity->nSpeed);
        }
    }
    pEntity->bHit = 1;
    if ((pEntity->dwDirection & 1) && !pEntity->nStallTimer) {
        pEntity->nStallTimer = COLLISION_DELAY;
        if (((struct Entity *)((struct TrafficVehicle *)dwEntity)->pCollider)->dwKind & RACER_MASK) {
            pEntity->nStallTimer = RACER_COLLISION_DELAY;
        }
    }
}

// ReplicateNearbyRiders @ 0x0044f040 -- __cdecl; ProcessGameFrame's nearby replication pass.
// Selects adjacent network riders, queues entity snapshots
// around their range boundaries, then clears one-frame markers and saves positions.
// FUNCTION: ROADRASH 0x0044f040
void ReplicateNearbyRiders(void)
{
    struct Racer *pPlayer = g_pPlayerRacer;
    struct Racer *pAhead;
    struct Racer *pBehind;
    int nPosition;

    FindNearestNetworkRiders(pPlayer, &pAhead, &pBehind);
    if (!pBehind || pBehind == pPlayer) g_nNetworkRiderBehind = 0;
    else {
        nPosition = pBehind->nZ;
        g_nNetworkRiderBehind = 1;
        QueueNearbyEntityPackets(nPosition + NEARBY_FRONT_RANGE, pBehind);
    }
    if (pAhead && pAhead != pPlayer) {
        nPosition = pAhead->nZ;
        g_nNetworkRiderAhead = 1;
        QueueRearTrafficPackets(nPosition - NEARBY_REAR_RANGE, pAhead);
        StoreRacerPositions();
        return;
    }
    g_nNetworkRiderAhead = 0;
    StoreRacerPositions();
}

// FindNearestNetworkRiders @ 0x0044f0d0 -- __fastcall(ECX = bike, EDX = ahead output),
// behind output on stack, RET 4. The player is intentionally not excluded: a
// zero-distance eligible player wins the forward search. Bounds are strict.
// Declare the distance before the result indices to preserve CMP EDI,EAX / JLE.
// FUNCTION: ROADRASH 0x0044f0d0
void __fastcall FindNearestNetworkRiders(struct Racer *pRacer, struct Racer **ppAhead, struct Racer **ppBehind)
{
    int nRear = NEARBY_REAR_RANGE;
    int nIndex = 0;
    int nFront = NEARBY_FRONT_RANGE;
    int nDistance, nAhead, nBehind;
    struct Racer *pBike;

    *ppBehind = 0;
    *ppAhead = 0;
    while (nIndex < RACERS_BELOW_COP) {
        pBike = g_apRacers.apRiders[nIndex]->pBike;
        if (pBike->bInWorld && RACER_IS_REMOTE(pBike) &&
            (((struct RoadTile *)pBike->pTile)->bLaneFlags & ((struct RoadTile *)pRacer->pTile)->bLaneFlags & 3)) {
            nDistance = pBike->nZ - pRacer->nZ;
            if (nDistance < 0) {
                if (-nDistance < nRear) {
                    nRear = -nDistance;
                    nBehind = nIndex;
                }
            } else if (nFront > nDistance) {
                nFront = nDistance;
                nAhead = nIndex;
            }
        }
        ++nIndex;
    }
    if (nFront < NEARBY_FRONT_RANGE)
        *ppAhead = g_apRacers.apRiders[nAhead]->pBike;
    if (nRear < NEARBY_REAR_RANGE)
        *ppBehind = g_apRacers.apRiders[nBehind]->pBike;
}

// StoreRacerPositions @ 0x0044f1b0 -- __cdecl; traverses the entity list backwards.
// The player position is saved even if the roster skipped it. Only traffic and
// traffic-light one-frame markers are cleared; persistent traffic retry state is kept.
// FUNCTION: ROADRASH 0x0044f1b0
void StoreRacerPositions(void)
{
    struct Racer *pPlayer = g_pPlayerRacer;
    struct Racer *pBike;
    struct Entity *pEntity;
    ObjNode *pNode;
    int nIndex = 0;

    while (nIndex < RACERS_BELOW_COP) {
        if (g_apRacers.apRiders[nIndex] &&
            (pBike = g_apRacers.apRiders[nIndex]->pBike) != 0 && RACER_IS_REMOTE(pBike))
            pBike->nStoredZ = pBike->nZ;
        ++nIndex;
    }
    pNode = g_pEntityList->pTail->pPrev;
    while (pNode->pPrev) {
        pEntity = (struct Entity *)pNode;
        if (pEntity->dwKind == NEARBY_TRAFFIC) {
            ((struct TrafficVehicle *)pEntity)->nStoredZ = pEntity->nZ;
            if (((struct TrafficVehicle *)pEntity)->nSnapshotDue)
                ((struct TrafficVehicle *)pEntity)->nSnapshotDue = 0;
        } else if ((pEntity->dwKind & NEARBY_LIGHTS) && ((struct TrafficLight *)pEntity)->nNetDirty) {
            ((struct TrafficLight *)pEntity)->nNetDirty = 0;
        }
        pNode = pNode->pPrev;
    }
    pPlayer->nStoredZ = pPlayer->nZ;
}

// QueueRearTrafficPackets @ 0x0044f270 -- __fastcall(ECX = rear boundary, EDX = recipient bike).
// Reverse traversal offers traffic in the first 256 units, plus pending retries.
// A busy snapshot slot sets dwSnapshotRetry; a consumed snapshot or an out-of-range entity clears it.
// FUNCTION: ROADRASH 0x0044f270
void __fastcall QueueRearTrafficPackets(int nPosition, struct Racer *pRacer)
{
    ObjNode *pNode = g_pEntityList->pTail->pPrev;
    struct Entity *pEntity;

    while (pNode->pPrev) {
        pEntity = (struct Entity *)pNode;
        if (pEntity->dwKind == NEARBY_TRAFFIC) {
            UpdateEntity(pEntity, g_dwFrameCounter, (char)(pEntity->pTile != 0));
            if (nPosition < pEntity->nZ) {
                if (pEntity->nZ < nPosition + 256 || ((struct TrafficVehicle *)pEntity)->dwSnapshotRetry) {
                    if (SendTrafficSnapshot((struct TrafficVehicle *)pEntity, pRacer))
                        ((struct TrafficVehicle *)pEntity)->dwSnapshotRetry = 1;
                    else ((struct TrafficVehicle *)pEntity)->dwSnapshotRetry = 0;
                }
            } else ((struct TrafficVehicle *)pEntity)->dwSnapshotRetry = 0;
        }
        pNode = pNode->pPrev;
    }
}

// QueueNearbyEntityPackets @ 0x0044f300 -- __fastcall(ECX = front boundary, EDX = recipient bike).
// Forward traversal updates traffic before testing its position. Traffic lights are
// sent in pairs; an unmatched first id persists across calls. Hazards use the distinct
// half-position interval, with division truncating toward zero for negative bounds.
// FUNCTION: ROADRASH 0x0044f300
void __fastcall QueueNearbyEntityPackets(int nPosition, struct Racer *pRacer)
{
    ObjNode *pNode = g_pEntityList->pHead->pNext;
    struct Entity *pEntity;
    DWORD dwType;
    int nLimit;

    while (pNode && pNode->pNext) {
        pEntity = (struct Entity *)pNode;
        dwType = pEntity->dwKind;
        if (dwType == NEARBY_TRAFFIC) {
            UpdateEntity(pEntity, g_dwFrameCounter, (char)(pEntity->pTile != 0));
            if (nPosition > pEntity->nZ) {
                if (nPosition - 256 < pEntity->nZ ||
                    ((struct TrafficVehicle *)pEntity)->nSnapshotDue ||
                    ((struct TrafficVehicle *)pEntity)->dwSnapshotRetry) {
                    ((struct TrafficVehicle *)pEntity)->nSnapshotDue = 0;
                    if (SendTrafficSnapshot((struct TrafficVehicle *)pEntity, pRacer))
                        ((struct TrafficVehicle *)pEntity)->dwSnapshotRetry = 1;
                    else ((struct TrafficVehicle *)pEntity)->dwSnapshotRetry = 0;
                }
            } else {
                ((struct TrafficVehicle *)pEntity)->dwSnapshotRetry = 0;
                ((struct TrafficVehicle *)pEntity)->nSnapshotDue = 0;
            }
        } else if (dwType & NEARBY_LIGHTS) {
            if (nPosition > pEntity->nZ) {
                if (nPosition - 256 < pEntity->nZ || ((struct TrafficLight *)pEntity)->nNetDirty) {
                    // Read as a WORD: retail compares it with a 16-bit immediate.
                    if (*(WORD *)&g_wPendingLightId == 0xffff) {
                        g_wPendingLightId = ((struct TrafficLight *)pEntity)->wId;
                        g_bPendingLightPhase = (BYTE)((struct TrafficLight *)pEntity)->nPhase;
                    } else {
                        ((struct TrafficLight *)pEntity)->nNetDirty = 0;
                        SendTrafficLightSnapshot((struct TrafficLight *)pEntity, g_wPendingLightId,
                                             (char)g_bPendingLightPhase, pRacer);
                        g_wPendingLightId = -1;
                    }
                }
            } else ((struct TrafficLight *)pEntity)->nNetDirty = 0;
        } else if (dwType & NEARBY_HAZARD) {
            nLimit = nPosition - NEARBY_HAZARD_RANGE;
            if (nLimit > pEntity->nZ && nLimit / 2 < pEntity->nZ)
                SendHazardSnapshot((struct HazardActor *)pEntity, pRacer);
        }
        pNode = pNode->pNext;
    }
}

extern WORD g_wNextTrafficLightNumber;

// ResetEntityIds @ 0x0044f460 -- no arguments, declared __cdecl.
// Sets g_nTrafficCarNumber to the player's racer id times 100000 and clears the next light and hazard ids.
// FUNCTION: ROADRASH 0x0044f460
void ResetEntityIds(void)
{
    g_nTrafficCarNumber = g_pPlayerRacer->bSlot * 100000;
    g_wNextTrafficLightNumber = 0;
    g_dwNextHazardActorNum = 0;
}

// The next traffic vehicle and hazard actor ids.

// QueueNearbyEntityPackets @ 0x0044f300 is the pending-light id's only reader
// and writer. Keep the preceding unreferenced zero word as an unnamed image
// allocation; it is not a traffic-light pool pointer or an assigned field.
// GLOBAL: ROADRASH 0x00475760
int DAT_00475760 = 0;
// GLOBAL: ROADRASH 0x00475764
short g_wPendingLightId = -1;
