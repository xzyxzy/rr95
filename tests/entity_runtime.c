/* Run the imported entity scheduler and object pools at both pointer widths. */
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/game/ANIMCHAN.H"
#include "../src/game/RACERFLOW.H"
#include "../src/game/OBJPOOL.H"
#include "../src/game/RENDERREC.H"
#include "../src/game/CAMERAFRAME.H"
#include "../src/game/HAZARDANIM.H"
#include "../src/game/TRAFFICCONTROL.H"
#include "../src/game/TRAFFICVIEW.H"
#include "../src/game/TRAFFICBUILD.H"
#include "../src/compat/entity_template_native.h"
#include "../src/compat/draw_distance_bridge.h"
#include "../src/compat/native_120hz_bridge.h"
#include "../src/compat/opponents_bridge.h"
#include "../src/compat/race_detail_bridge.h"

#define REQUIRE(condition) do { \
    if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); } \
} while (0)

struct Position { int z, rise, height, lane; BYTE *tile; };
#define FIELD_SIZE(type, field) sizeof(((type *)0)->field)
#define CHECK_CHANNEL(type) \
    _Static_assert(offsetof(type, pDrawCans) - offsetof(type, dwAnimCans) == sizeof(AnimChannel), "animation copy span"); \
    _Static_assert(offsetof(type, pSpriteShape) - offsetof(type, pDrawCans) == sizeof(AnimChannel), "draw channel span"); \
    _Static_assert(offsetof(type, bAnimSeq) - offsetof(type, dwAnimCans) == offsetof(AnimChannel, bSeq), "sequence offset"); \
    _Static_assert(offsetof(type, dwAnimDeadline) - offsetof(type, dwAnimCans) == offsetof(AnimChannel, dwDeadline), "deadline offset"); \
    _Static_assert(offsetof(type, nPrevZ) - offsetof(type, nZ) == sizeof(struct Position), "position copy span"); \
    _Static_assert(offsetof(type, nDrawZ) - offsetof(type, nPrevZ) == sizeof(struct Position), "previous copy span")
CHECK_CHANNEL(struct Entity);
CHECK_CHANNEL(struct Racer);
CHECK_CHANNEL(struct Rider);
CHECK_CHANNEL(struct TrafficVehicle);
CHECK_CHANNEL(struct HazardActor);
CHECK_CHANNEL(struct TrafficLight);
CHECK_CHANNEL(struct TrafficLightSet);
_Static_assert(ENTITY_POSITION_BYTES == sizeof(struct Position), "native position copy size");
_Static_assert(ENTITY_ANIM_BYTES == sizeof(AnimChannel), "native animation copy size");
_Static_assert(offsetof(struct Entity, nSpeed) == offsetof(struct TrafficLight, pSet), "small entity extent");
#if defined(_WIN64)
_Static_assert(sizeof(struct Entity) == 0x238, "render view entity extent");
_Static_assert(offsetof(struct Racer, pDrawTile) == 0x68, "render view tile");
_Static_assert(offsetof(struct Entity, pfnDraw) == 0x128, "render view callback");
#endif
_Static_assert(FIELD_SIZE(struct HazardActor, abWalkFrames) == 6 * sizeof(AnimFrame), "walk capacity");
_Static_assert(FIELD_SIZE(struct HazardActor, abStandFrames) == sizeof(AnimFrame), "stand capacity");
_Static_assert(FIELD_SIZE(struct HazardActor, abShakeFrames) == 2 * sizeof(AnimFrame), "shake capacity");
_Static_assert(FIELD_SIZE(struct HazardActor, abFallFrames) == 6 * sizeof(AnimFrame), "fall capacity");
_Static_assert(FIELD_SIZE(struct HazardActor, abAttackFrames) == 2 * sizeof(AnimFrame), "attack capacity");
_Static_assert(FIELD_SIZE(struct HazardActor, abRunFrames) == 6 * sizeof(AnimFrame), "run capacity");
_Static_assert(FIELD_SIZE(struct HazardActor, abFlagFrames) == 6 * sizeof(AnimFrame), "flag capacity");

extern ObjList *g_pEntityList;
extern int g_nVisibleEntityCount;
struct Entity *rr95_visible_entities[50];
int rr95_draw_tiles = RR95_DRAW_NORMAL_TILES;
DWORD g_dwFrameCounter;
int g_anCameraFrame[10], g_anRenderCameraSnapshot[10];
struct Entity *__fastcall AllocateEntity(ObjList *, EntityTemplate *, int, int, struct RoadTile *);
struct Entity *__fastcall CreateEntity(ObjList *, EntityTemplate *, int, int, struct RoadTile *);
void UpdateRenderList(void);

int g_nTrackPosition, g_nRenderFarClip, g_nTrackScrollBase;
void __fastcall UpdateEntity(struct Entity *entity, int frame, char cull);
ObjList *g_pTrafficPool;
struct RingSegment *g_pSegmentTable[128];

static struct Allocation { BYTE *base, *address; unsigned bytes; } allocations[48];
static unsigned serial, live, nearest_calls, height_calls, retire_calls;
static unsigned draw_calls, update_calls, move_calls, leave_calls, collide_calls, forget_calls;
static unsigned detail_kind = 0x10204080;
static struct Entity *callback_entity;
static struct RoadTile *callback_tile;
static void *draw_context;
static int expected_lane, leave_reason;
static bool full_rate;

int rr95_visible_cap(void) { return sizeof(rr95_visible_entities) / sizeof(rr95_visible_entities[0]); }
bool rr95_race_detail_full_rate(unsigned kind)
{
    REQUIRE(kind == detail_kind);
    return full_rate;
}
void rr95_native120_forget(void *entity)
{
    REQUIRE(entity && ((struct Entity *)entity)->pTile == (BYTE *)callback_tile);
    ++forget_calls;
}

static void check_guards(void)
{
    unsigned i, j;
    for (i = 0; i < 48; ++i) if (allocations[i].address) {
        for (j = 0; j < 32; ++j) {
            REQUIRE(allocations[i].base[j] == 0xa5);
            REQUIRE(allocations[i].address[allocations[i].bytes + j] == 0xa5);
        }
    }
}

DWORD *__fastcall PoolAlloc(unsigned bytes)
{
    BYTE *base = NULL;
    unsigned slot;
#if defined(__x86_64__)
    unsigned attempt;
    for (attempt = 0; attempt < 32 && !base; ++attempt) {
        uintptr_t address = (uintptr_t)UINT64_C(0x5678000000) + ((uintptr_t)serial++ << 16);
        base = VirtualAlloc((void *)address, bytes + 64, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    }
    REQUIRE(base && (uintptr_t)base > UINT32_MAX);
#else
    ++serial;
    base = calloc(1, bytes + 64);
    REQUIRE(base);
#endif
    for (slot = 0; slot < 48 && allocations[slot].address; ++slot) {}
    REQUIRE(slot < 48);
    memset(base, 0xa5, bytes + 64);
    memset(base + 32, 0, bytes);
    allocations[slot] = (struct Allocation){base, base + 32, bytes};
    ++live;
    return (DWORD *)(base + 32);
}

void __fastcall PoolFree(void *address)
{
    unsigned slot;
    if (!address) return;
    check_guards();
    for (slot = 0; slot < 48 && allocations[slot].address != address; ++slot) {}
    REQUIRE(slot < 48);
#if defined(__x86_64__)
    REQUIRE(VirtualFree(allocations[slot].base, 0, MEM_RELEASE));
#else
    free(allocations[slot].base);
#endif
    allocations[slot].address = NULL;
    --live;
}

int __fastcall GetSurfaceHeightAtOffset(struct RoadTile *tile, int lane, int z)
{
    REQUIRE(tile == callback_tile && lane == expected_lane);
    REQUIRE(z >= tile->pSegment->nPosition);
    ++height_calls;
    return 0x1234;
}

void FindNearestRacers(void) { ++nearest_calls; }
static void __fastcall draw(BYTE *entity, void *view)
{
    REQUIRE(entity == (BYTE *)callback_entity && view == draw_context);
    ++draw_calls;
}
static void __fastcall update(struct Entity *entity) { REQUIRE(entity == callback_entity); ++update_calls; }
static void __fastcall move(struct Entity *entity) { REQUIRE(entity == callback_entity); ++move_calls; }
static void __fastcall leave(struct Entity *entity, int reason)
{
    REQUIRE(entity == callback_entity && reason == leave_reason);
    ++leave_calls;
}
static void __fastcall collide(struct Entity *entity) { REQUIRE(entity == callback_entity); ++collide_calls; }
void __fastcall ScheduleEntityPoolReturn(struct Entity *entity) { REQUIRE(entity == callback_entity); ++retire_calls; }
static void __fastcall traffic_collide(struct Entity *entity) { (void)entity; REQUIRE(0); }

static EntityTemplate make_template(void)
{
    EntityTemplate result = {0};
    result.bFlags = 0x8b;
    result.dwKind = 0x10204080;
    result.nInterval = 11;
    result.pfnDraw = draw;
    result.pfnUpdate = update;
    result.pfnMove = move;
    result.pfnLeave = leave;
    result.nGrip = 300; result.nSlideGrip = -256; result.nAirDrag = 130;
    result.nRollDrag = 8; result.nGroundContact = 37; result.nBounceSpeed = -2560;
    result.nContactSlack = 256; result.nGravity = 74; result.nRiseLimit = 4;
    result.nBounceScale = 24; result.nHalfWidth = 7680; result.nHalfLength = 64;
    result.nHalfHeight = 8960; result.nImpulseScale = 192; result.nMass = 256;
    result.pfnCollide = collide;
    result.adwUnusedTuning[0] = 0xabcdef01; result.adwUnusedTuning[1] = 0x76543210;
    return result;
}

static void check_entity(struct Entity *entity, EntityTemplate *source, int offset)
{
    REQUIRE(entity && entity->bFlags == 0x87 && entity->dwKind == source->dwKind);
    REQUIRE(entity->nZ == callback_tile->pSegment->nPosition + offset);
    REQUIRE(entity->pTile == (BYTE *)callback_tile && entity->pPrevTile == entity->pTile);
    REQUIRE(entity->nLane == expected_lane && entity->nPrevLane == expected_lane);
    REQUIRE(entity->nHeight == 0x1234 && entity->nPrevHeight == 0x1234 && !entity->nPrevRise);
    REQUIRE(entity->nPrevZ == entity->nZ && entity->nElapsed == 0);
    REQUIRE(entity->nInterval == source->nInterval);
    REQUIRE((DWORD)entity->nLastFrame == g_dwFrameCounter - source->nInterval);
    REQUIRE((DWORD)entity->nWakeFrame == g_dwFrameCounter);
#define MATCH(field) REQUIRE(entity->field == source->field)
    MATCH(pfnDraw); MATCH(pfnUpdate); MATCH(pfnMove); MATCH(pfnLeave); MATCH(pfnCollide);
    MATCH(nGrip); MATCH(nSlideGrip); MATCH(nAirDrag); MATCH(nRollDrag); MATCH(nGroundContact);
    MATCH(nBounceSpeed); MATCH(nContactSlack); MATCH(nGravity); MATCH(nRiseLimit); MATCH(nBounceScale);
    MATCH(nHalfWidth); MATCH(nHalfLength); MATCH(nHalfHeight); MATCH(nImpulseScale); MATCH(nMass);
#undef MATCH
    REQUIRE(!memcmp(entity->adwUnusedTuning, source->adwUnusedTuning, sizeof(source->adwUnusedTuning)));
    REQUIRE(!entity->nSpeed && !entity->nLateralSpeed && !entity->nVerticalSpeed);
    REQUIRE(!entity->nImpulseForward && !entity->nImpulseLateral && !entity->nImpulseVertical);
    REQUIRE(!entity->pPartner && !entity->pHazard && entity->nVerticalAccel == -37);
    REQUIRE(entity->pStepFromTile == (BYTE *)callback_tile && entity->pStepToTile == entity->pStepFromTile);
    REQUIRE(entity->nStepFromZ == entity->nZ && entity->nStepToZ == entity->nZ);
    callback_entity = entity;
    draw_context = callback_tile;
    leave_reason = 0x12345678;
    entity->pfnDraw((BYTE *)entity, draw_context);
    entity->pfnUpdate(entity); entity->pfnMove(entity); entity->pfnLeave(entity, leave_reason);
    entity->pfnCollide(entity);
}

static void snapshot(struct Entity *entity, void *cans, void *anim, AnimFrame **sequences, AnimFrame *frame)
{
    AnimChannel *channel = (AnimChannel *)&entity->dwAnimCans;
    AnimChannel *copy = (AnimChannel *)&entity->pDrawCans;
    void *shape = sequences;
    memset(channel, 0, sizeof(*channel));
    channel->chunks.pCans = cans; channel->chunks.pAnim = anim;
    channel->ppSequences = sequences; channel->pFrame = frame;
    channel->bSeq = 17; channel->bFrame = -7; channel->bNextSeq = 23;
    channel->dwDeadline = 0xfedcba98; channel->bLoops = 91;
    entity->nPitch = 123; entity->nHeading = -456; entity->nLean = 789;
    entity->pSpriteShape = shape;
#if defined(_WIN64)
    entity->pShapePalette = (WORD *)shape;
#else
    entity->dwShapePlut = 0x76543210;
#endif
    g_nCameraZ = 0; g_nRoadScroll = -117;
    UpdateRenderList();
    REQUIRE(g_nVisibleEntityCount == 1 && rr95_visible_entities[0] == entity);
    REQUIRE(entity->nDrawZ == entity->nZ && entity->nDrawLane == expected_lane);
    REQUIRE(entity->nDrawHeight == 0x1234 && entity->pDrawTile == (BYTE *)callback_tile);
    REQUIRE(entity->nDrawPitch == 123 && entity->nDrawHeading == -456 && entity->nDrawLean == 789);
    REQUIRE(copy->chunks.pCans == cans && copy->chunks.pAnim == anim);
    REQUIRE(copy->ppSequences == sequences && copy->pFrame == frame);
    REQUIRE(copy->bSeq == 17 && copy->bFrame == -7 && copy->bNextSeq == 23);
    REQUIRE(copy->dwDeadline == 0xfedcba98 && copy->bLoops == 91);
    REQUIRE(!memcmp(channel, copy, ENTITY_ANIM_BYTES));
#if defined(_WIN64)
    REQUIRE(entity->pSpriteShape == shape && entity->pShapePalette == shape);
#else
    REQUIRE(entity->pSpriteShape == shape && entity->dwShapePlut == 0x76543210);
#endif
    REQUIRE(g_nRenderSkyPan == -36);
    check_guards();
}

/* Asset resolution is controlled here; the initializer and its seven table
 * destinations are the imported game implementation on both architectures. */
static struct HazardActor *animation_actor;
static AnimFrame *animation_tables[7];
static const int animation_counts[7] = {6, 1, 2, 6, 2, 6, 6};
static const int animation_offsets[7] = {0, 12, 14, 18, 30, 34, 46};
static BYTE *animation_cans, *animation_data;
static unsigned animation_failures, table_calls, leaf_calls, tick_calls;
static int missing_leaf;

void *__fastcall GetMafLeaf(DWORD entry, DWORD table, DWORD leaf)
{
    REQUIRE(entry == animation_actor->dwArt && table == MAF_TABLE_HAZARD && leaf <= 1);
    ++leaf_calls;
    if ((int)leaf == missing_leaf) return NULL;
    return leaf == HAZARD_LEAF_CANS ? animation_cans : animation_data;
}

char __fastcall BuildAnimTableFromIdList(AnimChunkPair *chunks, const int *ids, AnimFrame *frames, int count)
{
    unsigned index = table_calls++;
    int i;
    REQUIRE(index < 7 && count == animation_counts[index]);
    REQUIRE(ids == g_aHazardActorAnimIds + animation_offsets[index]);
    REQUIRE(frames == animation_tables[index]);
    REQUIRE(chunks->pCans == animation_cans && chunks->pAnim == animation_data);
    if (animation_failures & (1u << index)) return 0;
    for (i = 0; i < count; ++i) {
        memset(&frames[i], 0, sizeof(frames[i]));
        frames[i].nGroup = 100 * (int)index + i;
        frames[i].pFlagList = (DWORD *)animation_data;
    }
    return 1;
}

char __fastcall SetRiderAnimSequence(AnimChannel *channel, char sequence)
{
    REQUIRE(channel == (AnimChannel *)&animation_actor->dwAnimCans && sequence == 1);
    channel->bSeq = (BYTE)sequence;
    return 1;
}

char __fastcall SetRiderAnimNext(AnimChannel *channel, char sequence)
{
    REQUIRE(channel == (AnimChannel *)&animation_actor->dwAnimCans && sequence == ANIM_SEQ_NONE);
    channel->bNextSeq = (BYTE)sequence;
    return 1;
}

void __fastcall TickAnimSequenceState(AnimChannel *channel)
{
    REQUIRE(channel == (AnimChannel *)&animation_actor->dwAnimCans);
    REQUIRE(channel->chunks.pCans == animation_cans && channel->chunks.pAnim == animation_data);
    REQUIRE(channel->ppSequences == (AnimFrame **)animation_actor->apSequences && !channel->pFrame);
    ++tick_calls;
}

static void hazard_animation(void *cans, void *anim)
{
    unsigned mask, i;
    struct HazardActor *actor = (struct HazardActor *)PoolAlloc(sizeof(*actor));
    BYTE before[sizeof(*actor)];
    animation_actor = actor;
    animation_cans = cans; animation_data = anim;
    animation_tables[0] = (AnimFrame *)actor->abWalkFrames;
    animation_tables[1] = (AnimFrame *)actor->abStandFrames;
    animation_tables[2] = (AnimFrame *)actor->abShakeFrames;
    animation_tables[3] = (AnimFrame *)actor->abFallFrames;
    animation_tables[4] = (AnimFrame *)actor->abAttackFrames;
    animation_tables[5] = (AnimFrame *)actor->abRunFrames;
    animation_tables[6] = (AnimFrame *)actor->abFlagFrames;
    for (mask = 0; mask < 128; ++mask) {
        AnimChannel *channel = (AnimChannel *)&actor->dwAnimCans;
        memset(actor, 0xcc, sizeof(*actor));
        memset(actor->apSequences, 0, sizeof(actor->apSequences));
        actor->bAnimReady = 0; actor->dwArt = 17;
        animation_failures = mask; table_calls = leaf_calls = tick_calls = 0;
        missing_leaf = -1;
        InitializeHazardActorAnims(actor);
        REQUIRE(actor->bAnimReady && table_calls == 7 && leaf_calls == 2 && tick_calls == 2);
        REQUIRE(channel->ppSequences == (AnimFrame **)actor->apSequences);
        for (i = 0; i < 7; ++i) {
            int j;
            if (mask & (1u << i)) REQUIRE(!actor->apSequences[i]);
            else {
                REQUIRE(actor->apSequences[i] == animation_tables[i]);
                for (j = 0; j < animation_counts[i]; ++j) {
                    REQUIRE(animation_tables[i][j].nGroup == 100 * (int)i + j);
                    REQUIRE(animation_tables[i][j].pFlagList == (DWORD *)anim);
                }
            }
        }
        REQUIRE(actor->nKind == (int)0xccccccccu && actor->dwVoiceFrame == 0xccccccccu);
        memcpy(before, actor, sizeof(*actor));
        InitializeHazardActorAnims(actor);
        REQUIRE(table_calls == 7 && leaf_calls == 2 && tick_calls == 2);
        REQUIRE(!memcmp(before, actor, sizeof(*actor)));
        check_guards();
    }
    for (missing_leaf = 0; missing_leaf < 2; ++missing_leaf) {
        memset(actor, 0xcc, sizeof(*actor));
        actor->bAnimReady = 0; actor->dwArt = 17;
        table_calls = leaf_calls = tick_calls = 0;
        memcpy(before, actor, sizeof(*actor));
        InitializeHazardActorAnims(actor);
        REQUIRE(leaf_calls == 2 && !table_calls && !tick_calls);
        REQUIRE(!memcmp(before, actor, sizeof(*actor)));
    }
    PoolFree(actor);
}

BYTE g_bHasJoinedNetwork, g_bIsNetworkHost;
struct Racer *g_pPlayerRacer;
static struct TrafficVehicle *collision_vehicle;
static unsigned audio_calls;

void __fastcall QueueAudioEvent(DWORD type, const DWORD *position, const DWORD *velocity)
{
    REQUIRE(type == 18 && position == (DWORD *)&collision_vehicle->nZ);
    REQUIRE(velocity == (DWORD *)&collision_vehicle->nSpeed);
    ++audio_calls;
}

static void motion_readers(void)
{
    static const int headings[] = {0, -12345, ANGLE_HALF_TURN - 1, ANGLE_HALF_TURN, ANGLE_FULL_TURN - 1};
    struct Entity *entity = (struct Entity *)PoolAlloc(sizeof(*entity));
    struct TrafficVehicle *traffic = (struct TrafficVehicle *)PoolAlloc(sizeof(*traffic));
    unsigned i, direction, kind, network, player, stalled;
    collision_vehicle = traffic;
    for (i = 0; i < sizeof(headings) / sizeof(headings[0]); ++i) {
        int expected = headings[i] >= ANGLE_HALF_TURN ? headings[i] - ANGLE_FULL_TURN : headings[i];
        entity->nSpeed = 100; entity->nElapsed = 3;
        ApplyEntityHeadingAndSpeed(entity, headings[i], 200, 20);
        REQUIRE(entity->nHeading == expected && entity->nTravelHeading == expected && entity->nSpeed == 160);
        ApplyEntityHeadingAndSpeed(entity, headings[i], 200, 20);
        REQUIRE(entity->nHeading == expected && entity->nSpeed == 200);
        ApplyEntityHeadingAndSpeed(entity, headings[i], 200, -80);
        REQUIRE(entity->nHeading == expected && entity->nSpeed == -40);
    }
    srand(12345);
    for (direction = 0; direction < 4; ++direction)
        for (kind = 0; kind < 16; ++kind)
            for (network = 0; network < 4; ++network)
                for (player = 0; player < 2; ++player)
                    for (stalled = 0; stalled < 2; ++stalled) {
                        unsigned before = audio_calls;
                        int expected = stalled ? 7 : (direction & 1) ? (kind & 0x0c) ? 240 : 60 : 0;
                        entity->dwKind = kind;
                        traffic->pCollider = entity; traffic->dwDirection = direction;
                        traffic->nStallTimer = stalled ? 7 : 0; traffic->bHit = 0;
                        g_bHasJoinedNetwork = network & 1; g_bIsNetworkHost = (network >> 1) & 1;
                        g_pPlayerRacer = player ? (struct Racer *)entity : NULL;
                        HandleTrafficVehicleCollision(traffic);
                        REQUIRE(traffic->bHit == 1 && traffic->nStallTimer == expected);
                        if (network || !player || !direction) REQUIRE(audio_calls == before);
                        check_guards();
                    }
    REQUIRE(audio_calls > 0);
    g_bHasJoinedNetwork = g_bIsNetworkHost = 0; g_pPlayerRacer = NULL;
    PoolFree(traffic); PoolFree(entity);
}

static void racer_schedule(void)
{
    static const int distances[] = {0, 1, 3, 4, 10, 40, -2, -3, -9, -40};
    enum { RACER_KIND = 0x04, STEPS = sizeof(distances) / sizeof(distances[0]) };
    struct RingSegment segment = {0};
    struct Entity *entity = (struct Entity *)PoolAlloc(sizeof(*entity));
    struct RoadTile *tile = NULL;
    unsigned moves = move_calls, i;
#if defined(_WIN64)
    uintptr_t high;
    for (high = 3; high < 64 && !tile; ++high) {
        tile = VirtualAlloc((void *)(high << 32), sizeof(*tile), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    }
    REQUIRE(tile && !(DWORD)(uintptr_t)tile);
#else
    tile = calloc(1, sizeof(*tile));
    REQUIRE(tile);
#endif
    tile->pSegment = &segment;
    segment.nPosition = g_nTrackPosition = 0x40000;
    entity->dwKind = RACER_KIND;
    entity->pfnMove = move;
    entity->pTile = (BYTE *)tile;
    callback_entity = entity;
    detail_kind = RACER_KIND;
    for (i = 0; i < STEPS; ++i) {
        int distance = distances[i], expected = 1;
        if (distance > 3) expected = (distance + 1) / 4 + 1;
        else if (distance < -2) expected = (-2 - distance) / 4 + 1;
        if (expected > 8) expected = 8;
        entity->nZ = g_nTrackPosition + distance * 256;
        UpdateEntity(entity, 1000 + (int)i, 0);
        REQUIRE(entity->nInterval == expected && entity->nWakeFrame == 1000 + (int)i + expected);
    }
    entity->pTile = NULL;
    UpdateEntity(entity, 2000, 0);
    REQUIRE(entity->nInterval == 30 && entity->nWakeFrame == 2030);
    REQUIRE(move_calls == moves + STEPS + 1 && !retire_calls);
    detail_kind = 0x10204080;
#if defined(_WIN64)
    REQUIRE(VirtualFree(tile, 0, MEM_RELEASE));
#else
    free(tile);
#endif
    PoolFree(entity);
}

static struct TrafficVehicle *zone_vehicle;
static AnimChannel *anim_channel;
static int anim_type;
static unsigned zone_calls, anim_calls, light_calls, random_calls, traffic_callbacks;

int GetRandomInt(void) { return 0x100 + (int)random_calls++; }
int __fastcall FindTrafficLightById(short id, struct TrafficLight **light) { (void)id; (void)light; ++light_calls; return 1; }
void __fastcall InitializeTrafficVehicleAnim(AnimChannel *channel, signed char type)
{
    anim_channel = channel; anim_type = type;
    ++anim_calls;
}
char __fastcall CheckTrafficVehicleInZone(struct TrafficVehicle *vehicle) { zone_vehicle = vehicle; ++zone_calls; return 0; }
void __fastcall DrawTrafficVehicleSprite(struct Entity *entity, struct TileView *view)
{
    (void)entity; (void)view;
    ++traffic_callbacks;
}
void __fastcall UpdateTrafficVehicle(struct TrafficVehicle *vehicle) { (void)vehicle; ++traffic_callbacks; }
void __fastcall UpdatePassiveEntityMotion(struct Entity *entity) { (void)entity; ++traffic_callbacks; }

static void rebuilt_traffic(void)
{
    enum { TRAFFIC_KIND = 0x10, SEGMENT_Z = 0x2300, OFFSET = 0x60, CENTER = 40, LANE = 1, ART = 2, VELOCITY = 900 };
    struct Road { struct RoadTile tile; struct RingSegment segment; } *road = (struct Road *)PoolAlloc(sizeof(*road));
    struct TrafficReplicationPacket record;
    struct TrafficVehicle *vehicle;
    unsigned i;
    road->segment.nPosition = SEGMENT_Z;
    road->segment.apTiles[0] = &road->tile;
    road->tile.pSegment = &road->segment;
    road->tile.nCenter = CENTER;
    for (i = 0; i < sizeof(g_pSegmentTable) / sizeof(g_pSegmentTable[0]); ++i) g_pSegmentTable[i] = &road->segment;
    memset(&record, 0, sizeof(record));
    record.dwFrame = g_dwFrameCounter;
    record.nNetId = 77;
    record.bArtType = ART;
    record.bLane = LANE;
    record.nPosition = SEGMENT_Z + OFFSET;
    record.nLightId = -1;
    record.nVelocity = VELOCITY;
    g_pEntityList = InitializeList(NULL);
    g_pTrafficPool = CreateObjectPool(sizeof(struct TrafficVehicle), 1, NULL);
    REQUIRE(g_pEntityList && g_pTrafficPool);
    memset((BYTE *)g_pTrafficPool->pBlock + sizeof(ObjNode), 0xcc, sizeof(struct TrafficVehicle) - sizeof(ObjNode));
    callback_tile = &road->tile;
    expected_lane = (CENTER + LANE * 250 + 125) * 256;
    detail_kind = TRAFFIC_KIND;
    RebuildTrafficVehicleFromPacket(&record);
    vehicle = zone_vehicle;
    REQUIRE(zone_calls == 1 && vehicle && vehicle->dwKind == TRAFFIC_KIND);
    REQUIRE(!vehicle->pLeader && !vehicle->pLight && !vehicle->bHit && !vehicle->nStallTimer);
    REQUIRE(vehicle->bLane == LANE && vehicle->bArtType == ART && vehicle->nNetId == 77 && !vehicle->nNetAge);
    REQUIRE(vehicle->nZ == SEGMENT_Z + OFFSET && vehicle->nStoredZ == vehicle->nZ && vehicle->pTile == (BYTE *)&road->tile);
    REQUIRE(vehicle->nVelForward == VELOCITY && vehicle->nSpeed == VELOCITY);
    REQUIRE(anim_calls == 1 && anim_channel == (AnimChannel *)&vehicle->dwAnimCans && anim_type == ART);
    REQUIRE(!light_calls && !traffic_callbacks);
    detail_kind = 0x10204080;
    ReturnAllNodesToPool(g_pEntityList);
    DestroyObjectPool(g_pTrafficPool);
    g_pTrafficPool = NULL;
    FreeListIfEmpty(g_pEntityList);
    g_pEntityList = NULL;
    PoolFree(road);
}

int main(void)
{
    struct Fixture {
        struct RoadTile tile;
        struct RingSegment segment;
        EntityTemplate source;
        AnimFrame frame;
        AnimFrame *sequences[2];
        BYTE cans[16], anim[16];
    } *fixture = (struct Fixture *)PoolAlloc(sizeof(*fixture));
    static const int sizes[] = {sizeof(struct Entity), sizeof(struct Racer), sizeof(struct Rider),
        sizeof(struct TrafficVehicle), sizeof(struct HazardActor)};
    unsigned i;
    ObjList *pool;
    struct Entity *entity, *earlier;
    fixture->tile.pSegment = &fixture->segment;
    fixture->segment.nPosition = 0x123;
    callback_tile = &fixture->tile;
    expected_lane = -0x3456;
    g_dwFrameCounter = 0xf0000070;
    fixture->source = make_template();
    fixture->sequences[0] = &fixture->frame;
    g_pEntityList = InitializeList(NULL);
    for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
        pool = CreateObjectPool(sizes[i], 1, NULL);
        REQUIRE(pool);
        memset((BYTE *)pool->pBlock + sizeof(ObjNode), 0xcc, sizes[i] - sizeof(ObjNode));
        entity = CreateEntity(pool, &fixture->source, expected_lane, 27, callback_tile);
        check_entity(entity, &fixture->source, 27);
        REQUIRE(!CreateEntity(pool, &fixture->source, expected_lane, 27, callback_tile));
        snapshot(entity, fixture->cans, fixture->anim, fixture->sequences, &fixture->frame);
        ReturnAllNodesToPool(g_pEntityList);
        DestroyObjectPool(pool);
    }
    REQUIRE(draw_calls == 5 && update_calls == 5 && move_calls == 5 && leave_calls == 5 && collide_calls == 5);
    REQUIRE(nearest_calls == 5 && height_calls == 5 && forget_calls == 5);
    pool = CreateObjectPool(sizeof(struct Entity), 1, NULL);
    REQUIRE(pool);
    full_rate = true;
    entity = CreateEntity(pool, &fixture->source, expected_lane, 27, callback_tile);
    REQUIRE(entity && entity->nInterval == 1);
    REQUIRE((DWORD)entity->nLastFrame == g_dwFrameCounter - 1 && forget_calls == 6);
    full_rate = false;
    ReturnAllNodesToPool(g_pEntityList);
    DestroyObjectPool(pool);
    /* AllocateEntity also serves the smaller tile/light records and must not
     * touch a physics suffix. Guard the exact base-only pool allocation. */
    pool = CreateObjectPool(offsetof(struct Entity, nSpeed), 2, NULL);
    entity = AllocateEntity(pool, &fixture->source, expected_lane, 42, callback_tile);
    earlier = AllocateEntity(pool, &fixture->source, expected_lane, 1, callback_tile);
    REQUIRE(entity && earlier && (struct Entity *)g_pEntityList->pHead->pNext == earlier);
    REQUIRE((struct Entity *)g_pEntityList->pTail->pPrev == entity);
    REQUIRE(!AllocateEntity(pool, &fixture->source, expected_lane, 0, callback_tile));
    REQUIRE(earlier->pPrevTile == (BYTE *)callback_tile && earlier->pfnLeave == leave);
    check_guards();
    ReturnAllNodesToPool(g_pEntityList);
    DestroyObjectPool(pool);
    /* A traffic row updates only its six fields, preserving the following
     * template scalar pair despite native callback alignment. */
    {
        RR95TrafficTuning row = {-100, 64, 123, 192, 1800, traffic_collide};
        EntityTemplate before = fixture->source;
        rr95_apply_traffic_tuning(&fixture->source, &row);
        REQUIRE(fixture->source.nHalfWidth == -100 && fixture->source.nHalfHeight == 123);
        REQUIRE(fixture->source.nHalfLength == 64 && fixture->source.nImpulseScale == 192);
        REQUIRE(fixture->source.nMass == 1800 && fixture->source.pfnCollide == traffic_collide);
        REQUIRE(fixture->source.nGrip == before.nGrip && fixture->source.pfnMove == before.pfnMove);
        REQUIRE(!memcmp(fixture->source.adwUnusedTuning, before.adwUnusedTuning, sizeof(before.adwUnusedTuning)));
    }
    FreeListIfEmpty(g_pEntityList); g_pEntityList = NULL;
    hazard_animation(fixture->cans, fixture->anim);
    motion_readers();
    racer_schedule();
    rebuilt_traffic();
    PoolFree(fixture);
    REQUIRE(!live);
    printf("Entity callbacks, snapshots, 128 hazard table combinations and 1024 collisions passed (%u-bit pointers).\n", (unsigned)(8 * sizeof(void *)));
    return 0;
}
