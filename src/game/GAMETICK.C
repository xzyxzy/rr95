#if defined(_WIN64)
#include "../compat/maf_runtime_native.h"
#include "../compat/scene_art_native.h"
#endif
#include "../compat/native_120hz_bridge.h"
#include "../compat/cop_frequency_bridge.h"
#include <windows.h>
#include "NEARBYNET.H"

void ClearAllEntities(void);       // 0x00437b90
void ReleaseTrafficLightPools(void);     // 0x0041ec30
void ReleaseHazardActorPool(void); // 0x00440660
void DestroyRacers(void);          // 0x00405510
void ReleaseTrafficSystem(void);   // 0x0044dbf0
void ShutdownTileRenderer(void);   // 0x004552b0
void DestroyEntityList(void);      // 0x00437b70

// ReleaseRaceSimulation @ 0x0044b210 -- no arguments, declared __cdecl.
// Mirror of PrepareRace's setup: return every entity to its pool, release
// the pools, roster, traffic and tile renderer, drop the entity list, then put
// the calling thread back to normal priority.
// FUNCTION: ROADRASH 0x0044b210
void ReleaseRaceSimulation(void)
{
    ClearAllEntities();
    ReleaseTrafficLightPools();
    ReleaseHazardActorPool();
    DestroyRacers();
    ReleaseTrafficSystem();
#if defined(_WIN64)
    rr95_scene_clear_collision();
#endif
    ShutdownTileRenderer();
    DestroyEntityList();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);
}

#include "CAMERAFRAME.H"
#include "RACEINIT.H"
#include "TILEBUILD.H"

extern int g_nLastCameraZ;

void AllocateTrafficLightPools(void);                                 // 0x0041ebf0
void InitializeEntitySystem(void);                              // 0x00437b20
void CreateHazardActorPool(void);                               // 0x00440640
void InitializeTrafficSystem(void);                             // 0x0044db80
struct TileNode;

// The track position a race starts from.
#define RACE_START_Z 0x3200

// PrepareRace @ 0x0044b250 -- __fastcall(ECX = course tree root).
// Seeds the camera frame, sets up the entity list and the traffic-light,
// hazard-actor and traffic pools, builds the tile renderer and the race, then
// drops the calling thread to normal priority.
// FUNCTION: ROADRASH 0x0044b250
void __fastcall PrepareRace(struct TileNode *pCourseTree)
{
    g_anCameraFrame[0] = RACE_START_Z;
    g_nCameraY = CAMERA_MIN_HEIGHT;
    g_nCameraSpeed = 0;
    g_nCameraX = 0;
    g_nCameraUnused4 = 0;
    g_nRoadScroll = 0;
    g_nCameraUnused7 = 0;
    g_nCameraUnused8 = 0;
    g_nCameraZ = RACE_START_Z - CAMERA_TRAIL_Z;
    g_bTickCadenceFlags = 0;
    InitializeEntitySystem();
    AllocateTrafficLightPools();
    CreateHazardActorPool();
    InitializeTrafficSystem();
    InitializeTileRendering((DWORD *)pCourseTree, g_anCameraFrame[0]);
    InitializeRace();
    g_nLastCameraZ = RACE_START_Z - CAMERA_TRAIL_Z;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);
}

#include "ACTORNET.H"
struct MenuControl;
#include "LOBBY.H"

extern DWORD g_dwNetRemoteFrame;
BYTE IsCopReleasePending(void);
void LockNetworkState(void);
void ProcessNetworkTransition(void);
void ProcessGameTick(void);
void UpdateRenderList(void);
void BroadcastPositionUpdates(void);

void StartPerformanceTimer(void);
void *GetCodeEnd(void);
void *SelfReference(void);
int __fastcall SumMemoryRange(int *pFirst, int *pLast);

// ProcessGameFrame @ 0x0044b2e0 -- __fastcall(ECX = positive simulation-tick count).
// A pending cop release and a pending cop announcement are distinct byte gates. Simulation ticks
// run before page touching and network publication; the render snapshot is taken
// once, after all catch-up ticks. Zero is not an empty-frame request in the binary.
// FUNCTION: ROADRASH 0x0044b2e0
void __fastcall ProcessGameFrame(int nTicks)
{
    int *pLast, *pFirst;

    if (IsCopReleasePending()) {
        SetCopReleasePending(0);
        ReleaseCopRacer();
        LockNetworkState();
    }
    if (IsCopAnnouncementPending()) ProcessNetworkTransition();
    do {
        ++g_dwFrameCounter;
        ++g_dwNetRemoteFrame;
        ProcessGameTick();
        if ((g_dwFrameCounter & 0x7ff) == 1) {
            pLast = (int *)GetCodeEnd();
            pFirst = (int *)SelfReference();
            SumMemoryRange(pFirst, pLast);
        }
        if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
            if (g_bHasJoinedNetwork && (g_dwFrameCounter & 0xfff) == 0xffa) StartPerformanceTimer();
            if (!(g_dwNetPublishBits & g_dwFrameCounter)) {
                BroadcastPositionUpdates();
                ReplicateNearbyRiders();
            }
        }
        --nTicks;
    } while (nTicks);
    UpdateRenderList();
}


void DrainMafBankRequestRing(void);
void __fastcall ProcessActiveEntities(int bBands);
void UpdateCameraTarget(void);
void __fastcall AdvanceCameraTrack(int nDistance);
void __fastcall UpdateTrafficSpawnTimers(int nDistance);

// GLOBAL: ROADRASH 0x00475610
int g_nTwoTickCountdown = 2;
// GLOBAL: ROADRASH 0x00475614
int g_nThreeTickCountdown = 3;

// ProcessGameTick @ 0x0044b3b0 -- __cdecl; one simulation tick.
// Camera advancement is split into +/-256 chunks; the step is then recomputed from
// g_nLastCameraZ, so the traffic timers and the road scroll see the whole step.
// Road scrolling integrates the previous and current tiles' nCurve across a seam.
// FUNCTION: ROADRASH 0x0044b3b0
void ProcessGameTick(void)
{
    int nDistance;
    int nCurve;
    unsigned int nChunks;
    struct Rider *pRider;
    int nPosition;

    if (rr95_native120_legacy_tick()) --g_nTwoTickCountdown;
    g_bTickCadenceFlags = 0;
    if (!g_nTwoTickCountdown) {
        g_nTwoTickCountdown = 2;
        g_bTickCadenceFlags = 1;
    }
    if (rr95_native120_legacy_tick()) --g_nThreeTickCountdown;
    if (!g_nThreeTickCountdown) {
        g_nThreeTickCountdown = 3;
        g_bTickCadenceFlags |= 2;
    }
    if (rr95_native120_legacy_tick()) DrainMafBankRequestRing();
#if defined(_WIN64)
    rr95_maf_render_begin(); ProcessActiveEntities(0); rr95_maf_render_end();
#else
    ProcessActiveEntities(0);
#endif
    if (rr95_native120_active() || (DWORD)g_pPlayerRacer->pRider->nLastFrame == g_dwFrameCounter) UpdateCameraTarget();
    pRider = g_pPlayerRacer->pRider;
    nPosition = g_nCameraZ;
    nDistance = nPosition - g_nLastCameraZ;
    if (nDistance > 256) {
        nChunks = (unsigned int)(nDistance - 1) >> 8;
        nDistance -= nChunks * 256;
        do {
            AdvanceCameraTrack(256);
        } while (--nChunks);
    }
    if (nDistance < -256) {
        nChunks = (unsigned int)(-nDistance - 1) >> 8;
        nDistance += nChunks * 256;
        do {
            AdvanceCameraTrack(-256);
        } while (--nChunks);
    }
    AdvanceCameraTrack(nDistance);
    nDistance = nPosition - g_nLastCameraZ;
    UpdateTrafficSpawnTimers(nDistance);
    if (nDistance && nDistance <= 256 && nDistance >= -256 && !(g_pPlayerRacer->bFlags & 0x10)) {
        if (!((nPosition ^ g_nLastCameraZ) & ~255)) {
            g_nRoadScroll += ((struct RoadTile *)pRider->pStepToTile)->nCurve * nDistance * 256;
        } else if (nDistance > 0) {
            g_nRoadScroll += ((struct RoadTile *)pRider->pStepFromTile)->nCurve * (256 - (g_nLastCameraZ & 255)) * 256;
            nCurve = ((struct RoadTile *)pRider->pStepToTile)->nCurve;
            g_nRoadScroll += nCurve * (nPosition & 255) * 256;
        } else {
            g_nRoadScroll -= ((struct RoadTile *)pRider->pStepFromTile)->nCurve * (g_nLastCameraZ & 255) * 256;
            g_nRoadScroll += ((struct RoadTile *)pRider->pStepToTile)->nCurve * ((nPosition & 255) - 256) * 256;
        }
    }
    g_nLastCameraZ = nPosition; rr95_cop_frequency_tick();
}


// SumMemoryRange @ 0x0044b5d0 -- __fastcall(ECX = first word, EDX = inclusive end).
// Samples one DWORD per 4 KiB page. The caller consumes the memory reads, not the sum.
// CODESTART.C and CODEEND.C supply the interval markers at their own link positions.
// FUNCTION: ROADRASH 0x0044b5d0
int __fastcall SumMemoryRange(int *pFirst, int *pLast)
{
    int nSum = 0;

    for (; pFirst <= pLast; pFirst += 0x400) nSum += *pFirst;
    return nSum;
}
