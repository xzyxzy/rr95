#include "../src/features/native_120hz.h"
#include "vibration_stubs.h"
#include "rider_aggression_stubs.h"
#include "../src/compat/native_120hz_bridge.h"
#include "../src/shim/shim.h"
#include "RACERFLOW.H"
#include "RENDERREC.H"
#include "RACECOLL.H"
#include "AISTEER.H"
#include "ANIMCHAN.H"
#include "BIKECONTROL.H"
#include "OBJPOOL.H"
#include "ANIMREC.H"
#include "CAMERAFRAME.H"
#include "DYNFRAME.H"
#include "TRAFFICCONTROL.H"
#include "MAFSTREAM.H"

#if defined(_WIN64)
#include "../src/compat/maf_runtime_native.h"
#include "../src/compat/rran_native.h"
#include "../src/compat/scene_art_native.h"
#endif

#include <limits.h>
#include <ddraw.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
static int failures;

ShimState g_shim;
struct Racer *g_pPlayerRacer, *g_pCopRacer;
BYTE g_bHasJoinedNetwork, g_bIsNetworkHost, g_bDemoMode, g_bEntityReleasePending;
BYTE g_bRaceOver, g_bGamePaused, g_bSuppressFramesCatchUp, g_bRaceMessageIsPinned, g_bJoystickEnabled;
BYTE g_bCollisionResolved, g_abLocalPlayer[32], g_abFullBrightPalette[1024];
DWORD g_dwFrameCounter, g_dwNetRemoteFrame, g_dwInputMask, g_dwCameraLift, g_dwCameraPullback;
int g_nRaceEndDelay, g_nRaceTickCount, g_nCountdownStart, g_nCountdownRemaining, g_nGameRaceState = 1;
int g_nTrackPosition, g_nRenderFarClip, g_nTrackScrollBase, g_nFrameTally, g_nLastFrameTally;
int g_nVisibleEntityCount, g_anCameraFrame[10], g_anRenderCameraSnapshot[10], DAT_0046dcd8 = 256;
int g_nRacerAcceleration, g_nJoyThrottleAxis, g_nJoySteerAxis;
signed char g_abNetPaceCorrections[16];
signed char g_abNetworkRacerOwner[16];
int g_anRiderAnimMap[64];
struct Entity *rr95_visible_entities[50];
DWORD *g_pBikerSheetSentinel;
int g_nMafStreamCount = MAF_STREAM_BANKS, g_anMafBankFamily[MAF_STREAM_BANKS];
DWORD g_adwMafBankLock[MAF_STREAM_BANKS];
struct RingSegment *g_pSegmentTable[128];
LPDIRECTDRAWPALETTE g_pScreenPalette;
ObjList *g_pEntityList;
struct Entity g_SyntheticCollisionBody;
struct CollisionBox { int nLeft, nBottom, nRight, nTop; };

extern int g_nBalanceLossTicks, g_anNitroParams[6];
void __fastcall CalculateRacerSpeed(struct Entity *entity);
void __fastcall AdvanceRacerFrame(struct Racer *bike);
void __fastcall IntegratePassiveMotion(struct Entity *entity);
void __fastcall UpdateRacerSteering(struct Racer *bike);
void __fastcall UpdateRacerVerticalMotion(struct Entity *entity);
void __fastcall UpdateRacerControlSim(struct Racer *bike);
void __fastcall RampRacerThrottleToTarget(struct Racer *bike, int target);
void __fastcall RampRacerBrakeToTarget(struct Racer *bike, int target);
void __fastcall IntegrateBikeLeanAngle(struct Racer *bike, int angle, int input);
void __fastcall HandlePlayerRacerInput(struct Rider *rider);
void __fastcall ProcessCombatInteraction(struct Racer *bike);
void __fastcall MoveRacerForward(struct Entity *entity, int distance, BYTE integrate);

static struct Racer bike, victim;
static struct Rider rider, victim_rider;
static struct RiderStats rider_stats, victim_stats;
static struct RacerSpec rider_spec, victim_spec;
static struct RoadTile road[1024];
static struct RingSegment segments[1024];
static ObjNode head, tail;
static ObjList list;
static int behavior_calls, audio_calls, world_steps, frames, impacts, hits, voices, nitro_calls;
static bool attack_playing, hazard_art_available;
static int hazard_initializations;
static struct AnimShape *collision_shape;
static struct ShapeFrame *collision_frame;
#if defined(_WIN64)
static max_align_t shape_token;
static unsigned maf_borrow_depth;
static int maf_borrow_family[MAF_STREAM_BANKS];
#endif
static uint64_t fake_now;
static unsigned stop_steps, render_cost, hitch_frame, step_cost;
static bool pause_requested, pause_seen, focus_requested, focus_seen, focus_returned;
static uint64_t focus_at;
static uint32_t physics_rate = 120;
static bool track_countdown;
static int countdown_frames, palette_updates;
static HRESULT WINAPI palette_entries(LPDIRECTDRAWPALETTE palette, DWORD flags, DWORD start, DWORD count, LPPALETTEENTRY entries)
{
    (void)palette; (void)flags; (void)start; (void)count; (void)entries;
    ++palette_updates;
    return DD_OK;
}
static IDirectDrawPaletteVtbl palette_vtable = {.SetEntries = palette_entries};
static IDirectDrawPalette palette = {.lpVtbl = &palette_vtable};

uint32_t rr95_frame_limit_physics(void) { return rr95_native120_enabled() ? physics_rate : 60; }
uint32_t rr95_frame_limit_presentation(uint32_t override)
{
    uint32_t rate = rr95_frame_limit_physics();
    return override && override < rate ? override : rate;
}

void shim_log(const char *format, ...) { (void)format; }
void __fastcall QueueAudioEvent(DWORD type, const DWORD *position, const DWORD *velocity)
{ (void)type; (void)position; (void)velocity; ++voices; }
char __fastcall ApplyBikeImpact(struct Racer *entity, int rider_damage, int bike_damage, int reason)
{ (void)entity; (void)rider_damage; (void)bike_damage; (void)reason; ++impacts; return 0; }
void __fastcall ThrowRiderFromBike(struct Racer *entity, int *rider_impulse, int *bike_impulse, int reason)
{ (void)rider_impulse; (void)bike_impulse; (void)reason; entity->nMountState = 1; ++impacts; }
void __fastcall EndRaceWithOutcome(int state, int delay) { g_nGameRaceState = state; g_nRaceEndDelay = delay; }
void __fastcall LatchForkBranch(int branch) { (void)branch; }
void __fastcall SendForkChoice(struct Racer *entity, int branch, int z) { (void)entity; (void)branch; (void)z; }
void rr95_wide_race_frame(void) {}
bool rr95_ps1_controls_repeat(uint32_t input) { return (input & 0xa0) != 0; }
bool rr95_ps1_controls_backhand(uint32_t input) { return (input & 0x80) && !(input & 0x40); }
bool rr95_ps1_controls_drive(struct Racer *entity) { (void)entity; return false; }
char __fastcall SetRiderAnimNext(AnimChannel *channel, char sequence) { channel->bNextSeq = (BYTE)sequence; return 1; }
struct RoadTile *__fastcall StepTileByDistance(struct RoadTile *tile, int distance)
{
    int position = tile->pSegment->nPosition + distance;
    while (position >= tile->pSegment->nPosition + 256 && tile->apNext[2] != tile) tile = tile->apNext[2];
    while (position < tile->pSegment->nPosition && tile->apPrev[2] != tile) tile = tile->apPrev[2];
    return tile;
}
char __fastcall IsAttackAnimPlaying(struct Racer *entity) { (void)entity; return attack_playing; }
struct Entity *__fastcall FindCombatTarget(struct Racer *entity)
{ entity->pRider->pSpec->pTarget = &victim; return NULL; }
void __fastcall StartRiderAttack(struct Racer *entity, struct Entity *target, BYTE backhand)
{ (void)entity; (void)target; (void)backhand; attack_playing = true; }
char __fastcall SetRacerAnimation(AnimChannel *channel, signed char sequence)
{ channel->bSeq = (BYTE)sequence; return 1; }
char __fastcall SetRacerNextAnimation(AnimChannel *channel, signed char sequence)
{ channel->bNextSeq = (BYTE)sequence; return 1; }
void __fastcall UpdateRacerStateMachine(struct Rider *entity) { (void)entity; ++behavior_calls; }
void rr95_native120_state_machine(void *entity);
void __fastcall ApplyRacerJoystickThrottle(struct Racer *entity)
{ RampRacerThrottleToTarget(entity, entity->nThrottleMax - g_nJoyThrottleAxis); }
void __fastcall ApplyRacerDriveInput(struct Racer *entity, int command)
{
    if (command == DRIVE_BRAKE) RampRacerBrakeToTarget(entity, entity->nBrakeMax);
    else RampRacerThrottleToTarget(entity, command == DRIVE_THROTTLE ? entity->nThrottleMax : 0);
}
void __fastcall ApplyRacerSteering(struct Racer *entity, int direction, int lean)
{ IntegrateBikeLeanAngle(entity, direction == STEER_LEFT ? -0x200000 : direction == STEER_RIGHT ? 0x200000 : 0, lean); }
void __fastcall UpdateRiderPoseAnimation(struct Racer *entity) { (void)entity; }
void __fastcall ActivateNitroBoost(struct Racer *entity) { entity->bFlags |= 0x20; ++nitro_calls; }
void __fastcall DeactivateNitroBoost(struct Racer *entity) { entity->bFlags &= ~0x20; }
void __fastcall MarkRacerFinished(struct Rider *entity) { (void)entity; }
void __fastcall ApplyAttackHitDamage(struct Racer *attacker, struct Racer *target)
{ (void)attacker; target->pRider->pStats->nHealth -= 10; ++hits; }
void __fastcall PublishWeaponHandover(struct Racer *entity, struct Racer *donor) { (void)entity; (void)donor; }
char __fastcall IsAttackAnimBackhandOrKick(struct Racer *entity) { return entity->pRider->nAttack == 3; }
char __fastcall IsAttackAnimLeftSide(struct Racer *entity) { (void)entity; return 0; }
char __fastcall IsAttackAnimRightSide(struct Racer *entity) { (void)entity; return 1; }
char __fastcall ValidateCombatHit(struct Entity *attacker, struct Entity *target, BYTE right, int attack)
{ (void)attacker; (void)target; (void)right; (void)attack; return 1; }
void __fastcall ApplyAttitudeDelta(struct Racer *entity, struct Racer *other, int kind)
{ (void)entity; (void)other; (void)kind; }
int GetRandomInt(void) { return 1; }
void ReleaseDeadEntities(void) { g_bEntityReleasePending = 0; }
void __fastcall ScheduleEntityPoolReturn(struct Entity *entity) { (void)entity; }
void __fastcall SortEntities(ObjNode **node) { (void)node; }
void AdjustRacerPacingByPlace(void) {}
BYTE IsCopReleasePending(void) { return 0; }
void __fastcall SetCopReleasePending(BYTE value) { (void)value; }
void ReleaseCopRacer(void) {}
BYTE IsCopAnnouncementPending(void) { return 0; }
void ProcessNetworkTransition(void) {}
void LockNetworkState(void) {}
char HaveAllClientsFinished(void) { return 1; }
DWORD PollInput(void) { return g_dwInputMask; }
void ServiceRaceAudio(void) { ++audio_calls; }
void UpdateNitroGauge(void) {}

#if defined(_WIN64)
int rr95_maf_resident_family(unsigned bank)
{
    if (bank >= MAF_STREAM_BANKS || bank >= (unsigned)g_nMafStreamCount) return -1;
    if (maf_borrow_depth) return maf_borrow_family[bank];
    return g_adwMafBankLock[bank] ? -1 : g_anMafBankFamily[bank];
}

void rr95_maf_render_begin(void)
{
    if (!maf_borrow_depth)
        for (unsigned bank = 0; bank < MAF_STREAM_BANKS; ++bank)
            maf_borrow_family[bank] = rr95_maf_resident_family(bank);
    ++maf_borrow_depth;
}

void rr95_maf_render_end(void)
{
    CHECK(maf_borrow_depth != 0);
    if (maf_borrow_depth) --maf_borrow_depth;
}

uint64_t rr95_maf_borrow_version(DWORD packed)
{
    if (!maf_borrow_depth) return 0;
    int family = rr95_maf_resident_family((packed & MAF_ENTRY_BANK_MASK) >> MAF_ENTRY_BANK_SHIFT);
    /* Each fixture replacement uses a different family ID. */
    return family < 0 ? 0 : (uint64_t)family + 1;
}

struct ShapeFrame *rr95_rran_frame(struct AnimShape *shape, int frame)
{
    return shape && shape == collision_shape && frame == 2 ? collision_frame : NULL;
}
#endif

void *__fastcall GetMafEntry(DWORD entry, DWORD table)
{
    (void)table;
#if defined(_WIN64)
    CHECK(maf_borrow_depth != 0);
    if (!rr95_maf_borrow_version(entry)) return NULL;
#else
    (void)entry;
#endif
    return collision_shape;
}
void *__fastcall GetMafLeaf(DWORD entry, DWORD table, DWORD leaf)
{ (void)leaf; return GetMafEntry(entry, table); }
struct ShapeFrame *__fastcall SelectShapeFrameRecord(struct AnimShape *shape, int frame)
{ (void)shape; (void)frame; return collision_frame; }
void __fastcall InitializeHazardActorAnims(struct HazardActor *entity)
{
    ++hazard_initializations;
    if (hazard_art_available) {
        static DWORD flags[] = {1, 0};
#if defined(_WIN64)
        CHECK(rr95_hazard_art_current(entity));
#endif
        AnimChannel *channel = (AnimChannel *)&entity->dwAnimCans;
        void *art = collision_shape ? (void *)collision_shape : &hazard_art_available;
        channel->chunks = (AnimChunkPair){art, art};
        entity->bAnimReady = 1;
        const int sequences[] = {0, 1, 6};
        AnimFrame *storage[] = {(void *)entity->abWalkFrames, (void *)entity->abStandFrames, (void *)entity->abFlagFrames};
        for (int i = 0; i < 3; ++i) {
            AnimFrame *frame = storage[i];
            *frame = (AnimFrame){.bTicks = 1, .bTransition = 1, .pFlagList = flags};
            entity->apSequences[sequences[i]] = frame;
        }
        channel->ppSequences = (AnimFrame **)entity->apSequences;
        channel->bSeq = 1; channel->bNextSeq = 0xff;
        channel->pFrame = entity->apSequences[1];
    }
}
void __fastcall DrawHazardActor(struct HazardActor *entity, void *view) { (void)entity; (void)view; }

static uint64_t counter(RRPlatform *platform) { (void)platform; return fake_now; }
static uint64_t frequency(RRPlatform *platform) { (void)platform; return 1000000; }
static void sleep_ms(RRPlatform *platform, uint32_t milliseconds) { (void)platform; fake_now += milliseconds * 1000; }
static const RRPlatformApi platform_api = {.performance_counter = counter, .performance_frequency = frequency, .sleep_ms = sleep_ms};

void shim_pump_platform_events(void)
{
    if (pause_requested && !pause_seen && world_steps >= 100) {
        fake_now += 2000000;
        g_bSuppressFramesCatchUp = 1;
        pause_seen = true;
    }
    if (focus_requested && !focus_seen && world_steps >= 100) {
        focus_at = fake_now;
        focus_seen = true;
        rr95_native120_focus(false);
    } else if (focus_seen && !focus_returned && fake_now - focus_at >= 1000000) {
        rr95_native120_focus(true);
        focus_returned = true;
    }
}

static void __fastcall drive_behavior(struct Entity *entity)
{
    struct Racer *owner = ((struct Rider *)entity)->pBike;
    ++behavior_calls;
    RampRacerThrottleToTarget(owner, owner->nThrottleMax);
}

static void __fastcall move_bike(struct Entity *entity)
{
    UpdateRacerControlSim((struct Racer *)entity);
    rider.nZ = entity->nZ;
    rider.nLane = entity->nLane;
    rider.nRise = entity->nRise;
    rider.pTile = entity->pTile;
    rider.pStepToTile = entity->pStepToTile;
    rider.pStepFromTile = entity->pStepFromTile;
    rider.nStepToZ = entity->nStepToZ;
}

int __fastcall StepRaceFrame(int ticks)
{
    CHECK(ticks == 1 && !rr95_native120_active() && rr95_native120_managed());
    g_bSuppressFramesCatchUp = 0;
    ++audio_calls;
    if (g_nCountdownRemaining) { --g_nCountdownRemaining; return 0; }
    ++g_dwFrameCounter;
    ++g_dwNetRemoteFrame;
    drive_behavior((struct Entity *)&rider);
    move_bike((struct Entity *)&bike);
    g_nCameraZ = bike.nZ - 256;
    fake_now += step_cost;
    if (++world_steps >= (int)stop_steps) g_bRaceOver = 1;
    return g_bRaceOver;
}

static void begin_maf_borrow(void)
{
#if defined(_WIN64)
    rr95_maf_render_begin();
#endif
}

static void end_maf_borrow(void)
{
#if defined(_WIN64)
    rr95_maf_render_end();
#endif
}

void ProcessGameTick(void)
{
    begin_maf_borrow();
    rr95_native120_entities();
    end_maf_borrow();
    g_nCameraZ = bike.nZ - 256;
    rr95_native120_camera();
    fake_now += step_cost;
    if (++world_steps >= (int)stop_steps) g_bRaceOver = 1;
}

void UpdateRenderList(void)
{
    memcpy(g_anRenderCameraSnapshot, g_anCameraFrame, sizeof g_anCameraFrame);
    bike.nDrawZ = bike.nZ;
    bike.nDrawLane = bike.nLane;
}

void RenderGameScreen(void)
{
    if (track_countdown && g_nCountdownRemaining) {
        ++countdown_frames;
        CHECK(world_steps == 0 && g_dwFrameCounter == 2 && bike.nSpeed == 0);
    }
    CHECK(bike.nDrawZ == bike.nZ);
    CHECK(bike.nDrawLane == bike.nLane);
    ++frames;
    fake_now += render_cost;
    if (hitch_frame && frames == (int)hitch_frame) fake_now += 300000;
}

static void setup(void)
{
    rr95_native120_reset();
    rr95_native120_configure(true);
    physics_rate = 120; track_countdown = false;
    countdown_frames = palette_updates = 0;
    g_pScreenPalette = &palette;
    rr95_native120_focus(true);
    memset(&bike, 0, sizeof bike); memset(&rider, 0, sizeof rider);
    memset(&victim, 0, sizeof victim); memset(&victim_rider, 0, sizeof victim_rider);
    memset(&rider_stats, 0, sizeof rider_stats); memset(&victim_stats, 0, sizeof victim_stats);
    memset(&rider_spec, 0, sizeof rider_spec); memset(&victim_spec, 0, sizeof victim_spec);
    memset(g_anMafBankFamily, 0, sizeof g_anMafBankFamily);
    memset(g_adwMafBankLock, 0, sizeof g_adwMafBankLock);
#if defined(_WIN64)
    CHECK(maf_borrow_depth == 0);
#endif
    hazard_art_available = false; hazard_initializations = 0;
    collision_shape = NULL; collision_frame = NULL;
    memset(g_abNetworkRacerOwner, 0xff, sizeof g_abNetworkRacerOwner);
    for (unsigned i = 0; i < 1024; ++i) {
        road[i] = (struct RoadTile){.pSegment = &segments[i], .bLaneFlags = 7,
            .nNodePosition = (int)i * 256, .anRoadEdge = {-100000, 100000}, .anOuterEdge = {-120000, 120000}};
        segments[i] = (struct RingSegment){.nPosition = (int)i * 256, .bBranchCount = 1};
        for (unsigned j = 0; j < 4; ++j) {
            road[i].apNext[j] = &road[i < 1023 ? i + 1 : i];
            road[i].apPrev[j] = &road[i ? i - 1 : i];
            segments[i].apTiles[j] = &road[i];
        }
    }
    for (unsigned i = 0; i < 128; ++i) g_pSegmentTable[i] = &segments[i];
    bike.dwKind = 4; bike.bFlags = 7; bike.pRider = &rider;
    rider.dwKind = 8; rider.bFlags = 4; rider.pBike = &bike;
    rider.pStats = &rider_stats; rider.pSpec = &rider_spec;
    victim.pRider = &victim_rider; victim_rider.pBike = &victim;
    victim_rider.pStats = &victim_stats; victim_rider.pSpec = &victim_spec;
    bike.nZ = bike.nPrevZ = bike.nStepFromZ = bike.nStepToZ = 0x3200;
    bike.pTile = bike.pPrevTile = bike.pStepFromTile = bike.pStepToTile = (BYTE *)&road[50];
    bike.nGroundContact = 256; bike.nGravity = 80; bike.nVerticalAccel = -80;
    bike.nRiseLimit = 64; bike.nBounceScale = 128; bike.nBounceSpeed = -2560;
    bike.nContactSlack = 8; bike.nMass = 1000;
    bike.nElapsed = rider.nElapsed = 1; bike.nWakeFrame = rider.nWakeFrame = 1;
    bike.nAirDrag = 256; bike.nRollDrag = 15;
    bike.nThrottleMax = 65536; bike.nThrottleRiseStep = bike.nThrottleFallStep = 4369;
    bike.nBrakeMax = -32768; bike.nBrakeRiseStep = bike.nBrakeFallStep = -2184;
    bike.nLeanLimit = 0x2e00; bike.nLeanInStep = 384; bike.nLeanOutStep = 256;
    bike.nLeanGainWith = bike.nLeanGainAgainst = 256; bike.nLeanToLateral = 256;
    bike.nGrip = bike.nSlideGrip = bike.nGripScale = 256;
    for (unsigned i = 0; i < 7; ++i) {
        bike.aanGear[i][1] = 128;
        bike.aanGear[i][2] = INT_MAX;
        bike.aanGear[i][3] = INT_MIN;
    }
    rider.nZ = rider.nStepToZ = bike.nZ;
    rider.pTile = rider.pStepToTile = bike.pTile;
    head = (ObjNode){.pNext = (ObjNode *)&rider}; tail = (ObjNode){.pPrev = (ObjNode *)&bike};
    rider.pPrev = (BYTE *)&head; rider.pNext = (BYTE *)&bike;
    bike.pPrev = (BYTE *)&rider; bike.pNext = (BYTE *)&tail;
    list = (ObjList){.pHead = &head, .pTail = &tail};
    g_pEntityList = &list; g_pPlayerRacer = &bike; g_pCopRacer = NULL;
    rider.pfnUpdate = drive_behavior; bike.pfnMove = move_bike;
    g_dwFrameCounter = 2; g_nRaceTickCount = 1; g_dwNetRemoteFrame = 2;
    g_nTrackScrollBase = g_nTrackPosition = 0; g_nRenderFarClip = 250000;
    g_nCameraZ = bike.nZ - 256;
    g_nCountdownRemaining = 0; g_nCountdownStart = 180;
    g_nRaceEndDelay = g_bRaceOver = g_bGamePaused = g_bSuppressFramesCatchUp = 0;
    g_bHasJoinedNetwork = g_bIsNetworkHost = g_bDemoMode = g_bJoystickEnabled = 0;
    g_nBalanceLossTicks = 0;
    g_dwInputMask = 0;
    fake_now = 0; world_steps = frames = behavior_calls = audio_calls = impacts = hits = voices = nitro_calls = 0;
    render_cost = hitch_frame = step_cost = 0; stop_steps = 1200;
    pause_requested = pause_seen = focus_requested = focus_seen = focus_returned = false;
    g_shim = (ShimState){.platform_api = &platform_api};
}

static void test_clock(void)
{
    RRNative120Clock clock;
    CHECK(!rr95_native120_clock_start(&clock, 0, 0, 120));
    CHECK(rr95_native120_clock_start(&clock, 1000000, 0, 120));
    rr95_native120_clock_advance(&clock, 1000000, 1);
    CHECK(clock.pending == 120 && clock.remainder == 0);
    CHECK(rr95_native120_clock_take(&clock, 40) == 40);
    CHECK(clock.pending == 80 && clock.completed == 40);
    CHECK(rr95_native120_clock_take(&clock, 40) == 40);
    CHECK(rr95_native120_clock_take(&clock, 40) == 40);
    CHECK(clock.completed == 120 && clock.pending == 0);
    rr95_native120_clock_advance(&clock, 2500000, 1);
    CHECK(clock.pending == 180);
    rr95_native120_clock_resume(&clock, 9500000);
    CHECK(clock.pending == 0 && clock.remainder == 0 && clock.completed == 120);
    rr95_native120_clock_advance(&clock, 10500000, 20);
    CHECK(clock.pending == 2400);
    rr95_native120_clock_limit(&clock, 40, 20);
    CHECK(clock.pending == 800 && clock.completed == 120);
    rr95_native120_clock_limit(&clock, 40, 0);
    CHECK(clock.pending == 40);
    rr95_native120_clock_limit(&clock, 40, 1);
    CHECK(clock.pending == 40);
    rr95_native120_clock_advance(&clock, 10504000, 1);
    CHECK(clock.pending == 40 && clock.remainder == 480000);
    rr95_native120_clock_limit(&clock, 40, 1);
    CHECK(clock.pending == 40 && clock.remainder == 480000);
    rr95_native120_clock_take(&clock, 39);
    rr95_native120_clock_limit(&clock, 40, 1);
    CHECK(clock.pending == 1);
    for (unsigned rate = 60; rate <= 120; rate += 30) {
        rr95_native120_clock_start(&clock, 1000000000, 0, 120);
        for (unsigned frame = 1; frame <= rate * 60; ++frame) {
            rr95_native120_clock_advance(&clock, (uint64_t)frame * 1000000000 / rate, 1);
            while (clock.pending) rr95_native120_clock_take(&clock, 40);
        }
        CHECK(clock.completed == 7200 && clock.remainder == 0);
    }
}

typedef struct Result { int z, speed, lane, drive, ground, health; } Result;
static Result result(void)
{ return (Result){bike.nZ, bike.nSpeed, bike.nLane, bike.nDriveLevel, bike.nGroundContact, rider_stats.nHealth}; }

static Result run_loop(unsigned rate, unsigned cost, unsigned hitch, bool pause, bool focus)
{
    setup();
    g_shim.config.render_fps = rate; render_cost = cost; hitch_frame = hitch;
    pause_requested = pause; focus_requested = focus;
    CHECK(rr95_native120_loop());
    CHECK(world_steps == 1200);
    CHECK(g_dwFrameCounter == 602 && audio_calls == 600 && behavior_calls == 600);
    CHECK(bike.nGroundContact == 256 && bike.nRise == 0 && !bike.nMountState);
    CHECK(!rr95_native120_active());
    if (pause) CHECK(pause_seen);
    if (focus) CHECK(focus_returned);
    return result();
}

static void test_pause_deadline(void)
{
    const uint64_t second = 1000000, frame = second / 120;
    CHECK(rr95_native120_pause_deadline(0, 5 * second, second) == 5 * second);
    CHECK(rr95_native120_pause_deadline(5 * second + frame, 5 * second, second) == 5 * second + frame);
    CHECK(rr95_native120_pause_deadline(5 * second + 1, 5 * second, second) == 5 * second + 1);
    CHECK(rr95_native120_pause_deadline(5 * second, 5 * second, second) == 5 * second);
    CHECK(rr95_native120_pause_deadline(5 * second, 5 * second + frame, second) == 5 * second);
    CHECK(rr95_native120_pause_deadline(5 * second, 6 * second, second) == 5 * second);
    CHECK(rr95_native120_pause_deadline(5 * second, 6 * second + 1, second) == 6 * second + 1);
    uint64_t deadline = 0, now = second, waits = 0, draws = 0;
    for (; now < 3 * second; ++draws) {
        deadline = rr95_native120_pause_deadline(deadline, now, second);
        while (now < deadline) { now += 1000; ++waits; }
        deadline = now + frame;
        now += 200;
    }
    CHECK(draws >= 200 && draws <= 241 && waits > 0);
}

static void test_render_independence(void)
{
    Result baseline = run_loop(120, 100, 0, false, false);
    int fast_frames = frames;
    Result slow = run_loop(90, 100, 0, false, false);
    CHECK(!memcmp(&baseline, &slow, sizeof baseline));
    CHECK(frames >= 897 && frames <= 901 && fast_frames >= 1197 && fast_frames <= 1201);
    /* An 8 ms draw fits a 120 Hz tick. Do not add a millisecond's sleep after each draw. */
    slow = run_loop(120, 8000, 0, false, false);
    CHECK(!memcmp(&baseline, &slow, sizeof baseline) && frames >= 1197 && frames <= 1201);
    slow = run_loop(120, 11000, 0, false, false);
    CHECK(!memcmp(&baseline, &slow, sizeof baseline));
    CHECK(frames > 800 && frames < 950);
    slow = run_loop(120, 100, 60, false, false);
    CHECK(!memcmp(&baseline, &slow, sizeof baseline));
    CHECK(frames < fast_frames);
    slow = run_loop(90, 100, 0, true, false);
    CHECK(!memcmp(&baseline, &slow, sizeof baseline));
    slow = run_loop(90, 100, 0, false, true);
    CHECK(!memcmp(&baseline, &slow, sizeof baseline));
    setup(); g_bHasJoinedNetwork = 1;
    CHECK(!rr95_native120_loop() && !rr95_native120_active());
}

static Result drive(unsigned hz, unsigned ticks, bool braking)
{
    setup();
    bike.nSpeed = braking ? 16000 : 0;
    for (unsigned i = 1; i <= ticks; ++i) {
        if (hz == 120) { rr95_native120_enter_step(i, !(i & 1)); rr95_native120_begin_motion(&bike); }
        if (braking) RampRacerBrakeToTarget(&bike, bike.nBrakeMax);
        else RampRacerThrottleToTarget(&bike, bike.nThrottleMax);
        UpdateRacerControlSim(&bike);
        if (hz == 120) rr95_native120_end_motion(&bike);
    }
    return result();
}

static void test_baseline_handling(void)
{
    Result original = drive(60, 600, false), native = drive(120, 1200, false);
    printf("Acceleration: 60 Hz speed %d, distance %d; 120 Hz speed %d, distance %d\n",
        original.speed, original.z - 0x3200, native.speed, native.z - 0x3200);
    CHECK(abs(original.speed - native.speed) <= original.speed / 50 + 2);
    CHECK(abs(original.z - native.z) <= (original.z - 0x3200) / 50 + 5);
    CHECK(original.ground == native.ground && original.drive == native.drive);
    original = drive(60, 180, true); native = drive(120, 360, true);
    printf("Braking: 60 Hz distance %d; 120 Hz distance %d\n", original.z - 0x3200, native.z - 0x3200);
    CHECK(original.speed == 0 && native.speed == 0);
    CHECK(abs(original.z - native.z) <= (original.z - 0x3200) / 50 + 5);
}

int g_nOncomingTrafficSpeed, g_nOncomingSpawnGap, g_nOncomingSpawnTimer, g_nBehindSpawnTimer;
int g_nAheadSpawnTimer, g_nForwardSpawnPeriod, g_nForwardTrafficSpeed;
void __fastcall UpdateTrafficSpawnTimers(int step);
typedef struct TrafficClock { int oncoming, ahead, behind, spawns[3]; } TrafficClock;
static TrafficClock *traffic;

void __fastcall SpawnTrafficVehicle(DWORD direction, char lane, int offset, struct TrafficLight *light, struct RoadTile *tile)
{
    (void)lane; (void)offset; (void)light;
    ++traffic->spawns[direction == TRAFFIC_DIRECTION_REVERSE ? 0 : tile == &road[1] ? 2 : 1];
}

static void run_traffic(TrafficClock *clock, int step)
{
    traffic = clock;
    g_nOncomingSpawnTimer = clock->oncoming; g_nAheadSpawnTimer = clock->ahead; g_nBehindSpawnTimer = clock->behind;
    UpdateTrafficSpawnTimers(step);
    clock->oncoming = g_nOncomingSpawnTimer; clock->ahead = g_nAheadSpawnTimer; clock->behind = g_nBehindSpawnTimer;
}

static void test_traffic_spawn_cadence(void)
{
    setup();
    for (unsigned i = 0; i < 1024; ++i) road[i].nLeftWidth = road[i].nRightWidth = 2 * 256;
    g_nOncomingTrafficSpeed = g_nForwardTrafficSpeed = 2500;
    g_nOncomingSpawnGap = g_nForwardSpawnPeriod = 2500 * 6 * 60 / 256;
    static const int distances[] = {0, 8, 36, 64};
    for (unsigned d = 0; d < sizeof distances / sizeof *distances; ++d) {
        TrafficClock original = {.oncoming = g_nOncomingSpawnGap, .behind = -g_nForwardSpawnPeriod}, native = original;
        for (unsigned tick = 1; tick <= 3600; ++tick) {
            rr95_native120_reset();
            run_traffic(&original, distances[d]);
            for (unsigned half = 0; half < 2; ++half) {
                rr95_native120_enter_step(tick * 2 - 1 + half, half);
                run_traffic(&native, distances[d] / 2);
            }
            if (!distances[d]) CHECK(!memcmp(&original, &native, sizeof original));
        }
        printf("Traffic at %d per tick: 60 Hz %d oncoming, %d ahead, %d behind; 120 Hz %d, %d, %d\n", distances[d],
            original.spawns[0], original.spawns[1], original.spawns[2], native.spawns[0], native.spawns[1], native.spawns[2]);
        for (unsigned gate = 0; gate < 3; ++gate) CHECK(abs(original.spawns[gate] - native.spawns[gate]) <= 1);
    }
    rr95_native120_reset();
}

static void test_fraction_and_reuse(void)
{
    setup(); bike.nSpeed = 1000; bike.nDriveForce = 1; bike.nAirDrag = bike.nRollDrag = 0;
    rr95_native120_enter_step(1, false); rr95_native120_begin_motion(&bike);
    CalculateRacerSpeed((struct Entity *)&bike);
    CHECK(bike.nSpeed == 1000);
    rr95_native120_end_motion(&bike);
    rr95_native120_enter_step(2, true); rr95_native120_begin_motion(&bike);
    CalculateRacerSpeed((struct Entity *)&bike);
    CHECK(bike.nSpeed == 1001);
    rr95_native120_end_motion(&bike);
    rr95_native120_enter_step(3, false); rr95_native120_begin_motion(&bike);
    CalculateRacerSpeed((struct Entity *)&bike);
    rr95_native120_end_motion(&bike);
    bike.nSpeed = 2000;
    rr95_native120_enter_step(4, true); rr95_native120_begin_motion(&bike);
    CalculateRacerSpeed((struct Entity *)&bike);
    CHECK(bike.nSpeed == 2000);
    rr95_native120_end_motion(&bike);
    rr95_native120_forget(&bike); bike.nSpeed = 3000;
    rr95_native120_enter_step(5, false); rr95_native120_begin_motion(&bike);
    CalculateRacerSpeed((struct Entity *)&bike);
    CHECK(bike.nSpeed == 3000);
    rr95_native120_reset();
    CHECK(rr95_native120_delta(&bike, RR120_SPEED, 3) == 3);
    CHECK(!rr95_native120_capture_throttle(&bike, 0));
}

static void test_contacts(void)
{
    setup(); victim.dwKind = 4;
    for (unsigned i = 1; i <= 120; ++i) {
        rr95_native120_enter_step(i, !(i & 1));
        rr95_native120_contact(&bike, &victim);
        if (rr95_native120_contact_effects(&bike, &victim)) ++hits;
        rr95_native120_contact_end(&bike, &victim);
    }
    CHECK(hits == 60);
    rr95_native120_forget(&victim);
    rr95_native120_enter_step(121, false);
    rr95_native120_contact(&bike, &victim);
    CHECK(rr95_native120_contact_effects(&bike, &victim));
    rr95_native120_enter_step(123, false);
    rr95_native120_contact(&bike, &victim);
    CHECK(rr95_native120_contact_effects(&bike, &victim));
}

static void __fastcall obstacle_hit(struct Entity *entity)
{
    ++hits;
    entity->nImpulseForward = entity->nImpulseLateral = entity->nImpulseVertical = 0;
    entity->bContactSides = 0;
}

static void test_static_contacts(void)
{
    setup();
    bike.nHalfLength = 16; bike.nHalfWidth = 256; bike.nHalfHeight = 100;
    bike.pfnCollide = obstacle_hit;
    struct CollisionBox box = {-256, 0, 256, 1000};
    for (unsigned step = 1; step <= 120; ++step) {
        rr95_native120_enter_step(step, !(step & 1));
        bike.nZ = 0x328a; bike.nPrevZ = 0x3200;
        bike.nLane = bike.nPrevLane = 0;
        bike.nVelForward = 10000;
        CollideWithFixedObstacle((struct Entity *)&bike, 0, &box);
    }
    CHECK(hits == 60);
}

static void test_player_cadence(void)
{
    setup();
    rider_stats.nHealthCap = 1000;
    for (unsigned step = 1; step <= 120; ++step) {
        rr95_native120_enter_step(step, !(step & 1));
        HandlePlayerRacerInput(&rider);
    }
    CHECK(rider_stats.nHealth == 60);
    setup();
    DWORD flags[] = {1, 0x200000};
    AnimFrame frame = {.pFlagList = flags};
    AnimChannel *channel = (AnimChannel *)&rider.dwAnimCans;
    channel->pFrame = &frame; channel->bFrame = 2;
    rider.nAttack = 3; victim_rider.dwHitGuard = UINT32_MAX;
    victim.nLeanLimit = 0x2e00;
    int shove = 0;
    for (unsigned step = 1; step <= 120; ++step) {
        rr95_native120_enter_step(step, !(step & 1));
        g_dwFrameCounter = step / 2;
        victim.nSteerLean = 0;
        ProcessCombatInteraction(&bike);
        shove += victim.nSteerLean;
    }
    CHECK(shove == 60 * 8000 && hits == 0);
}

static void test_lean_response(void)
{
    int leans[2];
    for (unsigned native = 0; native < 2; ++native) {
        setup(); bike.nSpeed = 12000;
        for (unsigned step = 1; step <= (native ? 20u : 10u); ++step) {
            if (native) { rr95_native120_enter_step(step, !(step & 1)); rr95_native120_begin_motion(&bike); }
            IntegrateBikeLeanAngle(&bike, 0x200000, 0);
            if (native) rr95_native120_end_motion(&bike);
        }
        leans[native] = bike.nSteerLean;
    }
    CHECK(leans[0] == leans[1]);
}

static void test_airborne(void)
{
    int heights[2] = {0}, landings[2] = {0};
    for (unsigned mode = 0; mode < 2; ++mode) {
        setup(); bike.nRise = bike.nPrevRise = 1000; bike.nVerticalSpeed = 2000;
        bike.nGroundContact = 0;
        for (unsigned i = 1; i <= 600; ++i) {
            if (mode) { rr95_native120_enter_step(i, !(i & 1)); rr95_native120_begin_motion(&bike); }
            bike.nPrevRise = bike.nRise;
            bike.nPrevHeight = bike.nHeight;
            UpdateRacerVerticalMotion((struct Entity *)&bike);
            if (bike.nRise > heights[mode]) heights[mode] = bike.nRise;
            if (mode) rr95_native120_end_motion(&bike);
            if (bike.nGroundContact) { landings[mode] = (int)i; break; }
        }
        CHECK(!bike.nMountState && bike.nGroundContact == 256);
    }
    printf("Airborne: 60 Hz peak %d, landing tick %d; 120 Hz peak %d, landing step %d\n",
        heights[0], landings[0], heights[1], landings[1]);
    CHECK(abs(heights[0] - heights[1]) < heights[0] / 20 + 2);
    CHECK(abs(landings[0] * 2 - landings[1]) <= 2);
}

static void prepare_hazard(struct HazardActor *actor)
{
    begin_maf_borrow();
    rr95_native120_prepare_hazard(actor);
    end_maf_borrow();
}

static void prepare_collision_metadata(struct RoadTile *tile)
{
    begin_maf_borrow();
    rr95_native120_collision_metadata(tile);
    end_maf_borrow();
}

static void test_hazard_bank_lifetime(void)
{
    setup();
    struct HazardActor actor = {.dwArt = 0x80, .nZ = g_nCameraZ + 0x3000};
    g_anMafBankFamily[2] = 17;
    hazard_art_available = true;
    rr95_native120_enter_step(2, true);
    prepare_hazard(&actor);
    CHECK(!actor.bAnimReady && hazard_initializations == 0);
    actor.nZ = g_nCameraZ + 0x400;
    prepare_hazard(&actor);
    CHECK(actor.bAnimReady && hazard_initializations == 1);
    CHECK(rr95_native120_hazard_ready(&actor));
    g_adwMafBankLock[2] = 1;
    CHECK(!rr95_native120_hazard_ready(&actor));
    prepare_hazard(&actor);
    CHECK(!actor.bAnimReady && !actor.dwAnimCans && !actor.apSequences[0]);
    CHECK(hazard_initializations == 1);
    g_adwMafBankLock[2] = 0;
    g_anMafBankFamily[2] = 18;
    prepare_hazard(&actor);
    CHECK(rr95_native120_hazard_ready(&actor) && hazard_initializations == 2);
    g_anMafBankFamily[2] = 19;
    CHECK(!rr95_native120_hazard_ready(&actor));
    rr95_native120_enter_step(3, false);
    prepare_hazard(&actor);
    CHECK(!actor.bAnimReady && hazard_initializations == 2);
    rr95_native120_enter_step(4, true);
    prepare_hazard(&actor);
    CHECK(rr95_native120_hazard_ready(&actor) && hazard_initializations == 3);
    rr95_native120_reset();
    CHECK(rr95_native120_hazard_ready(&actor));
}

static void test_collision_bank_lifetime(void)
{
    setup();
    struct RoadTile *tile = &road[50];
#if defined(_WIN64)
    collision_shape = (void *)&shape_token;
#else
    int frame_info[5] = {0, 0, 0, 0, 3};
    struct AnimShape shape = {.pFrameInfo = frame_info};
    collision_shape = &shape;
#endif
    int bank_boxes[4] = {1024, 0, 2048, 1000};
    struct DynamicFrame bank_frame = {.dwMagic = DYNAMIC_FRAME_MAGIC, .dwFlags = 0x4000, .adwFrameData = {7, 11, 13}};
    struct RenderNode node = {0};
    struct ShapeFrame frame = {.pNode = &node, .pSource = (void *)&bank_frame, .pBoxes = bank_boxes, .nBoxCount = 1};
    collision_frame = &frame;
    tile->scenery = (struct SceneryList){.bCount = 1, .bShape = 0x40};
    tile->bHazardCount = 1;
    tile->aHazard[0] = (struct TileHazard){.bShape = 0x40};
    g_anMafBankFamily[1] = 101;
    rr95_native120_enter_step(2, true);
    prepare_collision_metadata(tile);
    CHECK(tile->scenery.bBoxCount == 1 && tile->aHazard[0].bBoxCount == 1);
    CHECK(tile->scenery.pBoxes != bank_boxes && tile->aHazard[0].pBoxes != bank_boxes);
    CHECK(!memcmp(tile->scenery.pBoxes, bank_boxes, sizeof bank_boxes));
    CHECK(tile->scenery.dwFrameFlags == 0x4000 && tile->scenery.pFrameData &&
          !memcmp(tile->scenery.pFrameData, bank_frame.adwFrameData, sizeof bank_frame.adwFrameData));
    CHECK((void *)tile->scenery.pFrameData != bank_frame.adwFrameData);
    memset(bank_frame.adwFrameData, 0, sizeof bank_frame.adwFrameData);
    CHECK(tile->scenery.pFrameData && tile->scenery.pFrameData[0] == 7 &&
          tile->scenery.pFrameData[1] == 11 && tile->scenery.pFrameData[2] == 13);
    int *owned = tile->scenery.pBoxes;
    bank_boxes[0] = -2069997223; bank_boxes[1] = -463908519;
    bank_boxes[2] = 0; bank_boxes[3] = 1498896640;
    CHECK(owned[0] == 1024 && owned[1] == 0 && owned[2] == 2048 && owned[3] == 1000);
    bike.nHalfWidth = 256; bike.nHalfHeight = 100;
    bike.pfnCollide = obstacle_hit;
    CheckRoadsideObjectCollisions((struct Entity *)&bike);
    CHECK(hits == 0 && bike.nLane == 0);
    g_adwMafBankLock[1] = 1;
    prepare_collision_metadata(tile);
    CHECK(!tile->scenery.bBoxCount && !tile->scenery.pBoxes && !(tile->scenery.bFlags & 4));
    CHECK(!tile->scenery.pFrameData && !tile->scenery.dwFrameFlags);
    CHECK(!tile->aHazard[0].bBoxCount && !tile->aHazard[0].pBoxes);
    g_adwMafBankLock[1] = 0; g_anMafBankFamily[1] = 102;
    bank_boxes[0] = -2048; bank_boxes[1] = 0; bank_boxes[2] = -1024; bank_boxes[3] = 1000;
    prepare_collision_metadata(tile);
    CHECK(tile->scenery.bBoxCount == 1 && !memcmp(tile->scenery.pBoxes, bank_boxes, sizeof bank_boxes));
    CHECK(!memcmp(tile->aHazard[0].pBoxes, bank_boxes, sizeof bank_boxes));
    tile->pSegment->nPosition += 0x8000;
    bank_boxes[0] = -4096;
    prepare_collision_metadata(tile);
    CHECK(!tile->scenery.bBoxCount && !tile->scenery.pBoxes);
    g_nCameraZ += 0x8000;
    prepare_collision_metadata(tile);
    CHECK(tile->scenery.bBoxCount == 1 && tile->scenery.pBoxes[0] == -4096);
    CHECK(tile->scenery.pFrameData && tile->scenery.dwFrameFlags == 0x4000);
    rr95_native120_reset();
    CHECK(!tile->scenery.bBoxCount && !tile->scenery.pBoxes && !tile->aHazard[0].pBoxes);
    CHECK(!tile->scenery.pFrameData);
}

static void test_bootstrap_flag_actor(void)
{
    setup();
#if defined(_WIN64)
    collision_shape = (void *)&shape_token;
#else
    struct AnimShape shape = {0};
    collision_shape = &shape;
#endif
    struct HazardActor actor = {.dwArt = 0x80, .nZ = g_nCameraZ + 0x100, .nKind = 10, .nState = 7};
    hazard_art_available = true;
    g_anMafBankFamily[2] = 17;
    begin_maf_borrow();
    InitializeHazardActorAnims(&actor);
    end_maf_borrow();
    AnimChannel *channel = (AnimChannel *)&actor.dwAnimCans;
    CHECK(SetRiderAnimSequence(channel, 6));
    channel->dwDeadline = 42;
    rr95_native120_enter_step(2, true);
    prepare_hazard(&actor);
    CHECK(hazard_initializations == 1 && rr95_native120_hazard_ready(&actor));
    CHECK(channel->bSeq == 6 && channel->dwDeadline == 42 && actor.nState == 7);
    prepare_hazard(&actor);
    CHECK(hazard_initializations == 1 && channel->dwDeadline == 42);
    g_anMafBankFamily[2] = 18;
    prepare_hazard(&actor);
    CHECK(hazard_initializations == 2 && channel->bSeq == 6 && actor.nState == 7);
    CHECK(channel->pFrame == actor.apSequences[6]);
    rr95_native120_reset();
}

static Result run_legacy_loop(unsigned rate, unsigned cost, unsigned hitch, bool pause, bool focus)
{
    setup();
    physics_rate = 60; true;
    g_shim.config.render_fps = rate; render_cost = cost; hitch_frame = hitch;
    pause_requested = pause; focus_requested = focus; stop_steps = 600;
    CHECK(rr95_native120_loop());
    CHECK(world_steps == 600 && g_dwFrameCounter == 602);
    CHECK(behavior_calls == 600 && audio_calls == 600);
    CHECK(!rr95_native120_active() && !rr95_native120_managed());
    if (pause) CHECK(pause_seen);
    if (focus) CHECK(focus_returned);
    return result();
}

static void test_legacy_render_independence(void)
{
    Result original = run_legacy_loop(60, 100, 0, false, false);
    int full_frames = frames;
    Result limited = run_legacy_loop(30, 100, 0, false, false);
    CHECK(!memcmp(&original, &limited, sizeof original));
    CHECK(full_frames >= 597 && full_frames <= 601 && frames >= 297 && frames <= 301);
    limited = run_legacy_loop(30, 40000, 0, false, false);
    CHECK(!memcmp(&original, &limited, sizeof original));
    limited = run_legacy_loop(30, 100, 20, false, false);
    CHECK(!memcmp(&original, &limited, sizeof original));
    limited = run_legacy_loop(30, 100, 0, true, false);
    CHECK(!memcmp(&original, &limited, sizeof original));
    limited = run_legacy_loop(30, 100, 0, false, true);
    CHECK(!memcmp(&original, &limited, sizeof original));
    setup(); rr95_native120_configure(false);
    CHECK(rr95_native120_loop() && !rr95_native120_active() && !rr95_native120_managed());
}

static Result run_slow_steps(unsigned cost, unsigned speed, bool native)
{
    setup();
    if (!native) { physics_rate = 60;stop_steps = 600; }
    g_shim.config.render_fps = native ? 120 : 60; g_shim.config.race_speed = speed; step_cost = cost;
    CHECK(rr95_native120_loop());
    CHECK(world_steps == (int)stop_steps && g_dwFrameCounter == 602);
    CHECK(behavior_calls == 600 && audio_calls == 600);
    return result();
}

static void test_slow_steps(void)
{
    Result baseline = run_loop(120, 100, 0, false, false);
    Result slow = run_slow_steps(10000, 1, true);
    CHECK(!memcmp(&baseline, &slow, sizeof baseline));
    CHECK(frames >= 27 && frames <= 31);
    slow = run_slow_steps(1000, 20, true);
    CHECK(!memcmp(&baseline, &slow, sizeof baseline));
    CHECK(frames >= 27 && frames <= 31);
    slow = run_slow_steps(0, 20, true);
    CHECK(!memcmp(&baseline, &slow, sizeof baseline));
    CHECK(frames >= 59 && frames <= 61);
    Result original = run_legacy_loop(60, 100, 0, false, false);
    Result legacy = run_slow_steps(20000, 1, false);
    CHECK(!memcmp(&original, &legacy, sizeof original));
    CHECK(frames >= 27 && frames <= 31);
}

static void test_countdown_clock(void)
{
    for (unsigned mode = 0; mode < 2; ++mode) {
        setup();
        physics_rate = mode ? 120 : 60;
        track_countdown = true;
        g_shim.config.render_fps = mode ? 120 : 30;
        g_nCountdownRemaining = 180;
        stop_steps = physics_rate;
        CHECK(rr95_native120_loop());
        CHECK(countdown_frames >= (mode ? 350 : 85));
        CHECK(g_nCountdownRemaining == 0 && g_dwFrameCounter == 62);
        CHECK(behavior_calls == 60 && audio_calls == 240);
        CHECK(fake_now >= 3999000 && fake_now <= 4002000);
        if (mode) CHECK(palette_updates == 1);
    }
}

static void __fastcall count_distant_move(struct Entity *entity)
{
    CHECK(entity->nElapsed == 1);
    ++entity->nZ;
}

static void __fastcall count_distant_update(struct Entity *entity)
{
    CHECK(entity->nElapsed == 1);
    ++behavior_calls;
}

static void test_distant_cadence(void)
{
    setup();
    struct TrafficVehicle car = {.dwKind = 0x10, .bFlags = 4, .pTile = bike.pTile,
        .nZ = bike.nZ + 0x1800, .nLastFrame = 2, .nWakeFrame = 3,
        .pfnMove = count_distant_move, .pfnUpdate = count_distant_update,
        .pPrev = (BYTE *)&head, .pNext = (BYTE *)&tail};
    head.pNext = tail.pPrev = (ObjNode *)&car;
    int start = car.nZ;
    for (unsigned step = 1; step <= 20; ++step) {
        bool tick = !(step & 1);
        if (tick) ++g_dwFrameCounter;
        rr95_native120_enter_step(step, tick);
        rr95_native120_entities();
        CHECK(car.nZ == start + (int)step && behavior_calls == (int)(step / 2));
        if (tick) CHECK(car.nInterval == 1 && car.nWakeFrame == (int)g_dwFrameCounter + 1);
    }
    rr95_native120_reset();
}

static void __fastcall coast(struct Entity *entity) { IntegratePassiveMotion(entity); }

static int coast_distance(int interval, bool native)
{
    setup();
    g_nRacerAcceleration = 0;
    struct Entity body = {.dwKind = 0x40, .nSpeed = 7000, .nZ = 0x3200, .nStepFromZ = 0x3200, .nStepToZ = 0x3200,
        .pTile = (BYTE *)&road[50], .pStepFromTile = (BYTE *)&road[50], .pStepToTile = (BYTE *)&road[50],
        .nInterval = interval, .nLastFrame = 2, .nWakeFrame = 2 + interval, .pfnMove = coast,
        .pPrev = (BYTE *)&head, .pNext = (BYTE *)&tail};
    head.pNext = tail.pPrev = (ObjNode *)&body;
    for (unsigned step = 1; step <= 1200; ++step) {
        bool tick = !(step & 1);
        if (native) {
            if (tick) ++g_dwFrameCounter;
            rr95_native120_enter_step(step, tick);
            rr95_native120_entities();
        } else if (tick && body.nWakeFrame <= (int)++g_dwFrameCounter) {
            body.nElapsed = (int)g_dwFrameCounter - body.nLastFrame;
            body.nLastFrame = (int)g_dwFrameCounter;
            coast(&body);
            body.nWakeFrame = (int)g_dwFrameCounter + interval;
        }
    }
    rr95_native120_reset();
    return body.nZ - 0x3200;
}

static void test_coasting_distance(void)
{
    static const int intervals[] = {1, 4, 30};
    for (unsigned i = 0; i < sizeof intervals / sizeof *intervals; ++i) {
        int original = coast_distance(intervals[i], false), native = coast_distance(intervals[i], true);
        printf("Coasting, moved every %d ticks: 60 Hz %d, 120 Hz %d\n", intervals[i], original, native);
        CHECK(native == original);
    }
}

int main(void)
{
    test_distant_cadence();
    test_coasting_distance();
    test_clock();
    test_fraction_and_reuse();
    test_contacts();
    test_static_contacts();
    test_player_cadence();
    test_lean_response();
    test_baseline_handling();
    test_traffic_spawn_cadence();
    test_airborne();
    test_hazard_bank_lifetime();
    test_bootstrap_flag_actor();
    test_collision_bank_lifetime();
    test_render_independence();
    test_legacy_render_independence();
    test_pause_deadline();
    test_slow_steps();
    test_countdown_clock();
    rr95_native120_reset();
    puts("Native clock, real half-tick physics, legacy behavior timing, render drops, hitches, slow steps, pause pacing and reuse checked.");
    return failures ? 1 : 0;
}
