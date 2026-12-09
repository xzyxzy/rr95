#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#define RR_TRACK_RECORDS
#include "TILESTREAM.H"
#define RR_DISPLAY_RECORDS
#include "TILEBUILD.H"
#include "MAFSTREAM.H"
#include "course_runtime_native.h"
#include "course_tree_native.h"
#include "track_runtime_native.h"
#include "upstream_declarations.h"

#define REQUIRE(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

enum { BEGIN, LEAD, ROOT, SPLIT, LEFT, RIGHT, MERGE, TAIL, END, NODE_COUNT };
enum { ROOT_TILES = 24, BRANCH_TILES = 224, FORK_TILES = 81, TILE = 256, FRACTION = 33 };
static const int roads[] = { LEAD, ROOT, LEFT, RIGHT, TAIL };
static const int lengths[] = { 96, ROOT_TILES, BRANCH_TILES, BRANCH_TILES, BRANCH_TILES };

union PathStore {
    struct PathChunk chunk;
    BYTE bytes[offsetof(struct PathChunk, abTile) + 2 * (BRANCH_TILES + 1)];
};
union TerrainStore {
    struct TileTypeChunk chunk;
    BYTE bytes[RBLD_SPRITE_PAIRS + 2 * (BRANCH_TILES + 1)];
};
union HazardStore {
    struct HazardChunk chunk;
    BYTE bytes[offsetof(struct HazardChunk, adwRecord) + 3 * sizeof(TileHazardRecord)];
};
struct RoadStreams {
    struct CourseSegment segment;
    union PathStore path;
    union TerrainStore terrain;
    union HazardStore hazard;
    struct LaneChunk lane;
    struct ShoulderChunk shoulder;
    struct EventChunk event;
    struct SceneryChunk scenery;
    struct ResidencyChunk residency;
};
struct Fixture {
    struct TileNode nodes[NODE_COUNT];
    struct RoadStreams streams[sizeof(roads) / sizeof(*roads)];
};

struct Allocation { BYTE *base, *data; size_t bytes; };
static struct Allocation allocations[16];
static unsigned allocation_calls, fail_call, live_allocations;
static struct Fixture *fixture;
static struct TileNode *deep_nodes;
static size_t deep_node_count;
static int fail_walk_allocation;
static int fatal_status, fork_calls, fork_branch, fork_position;
static BYTE fork_forward;
BYTE g_abLocalPlayer[32];

void ShutdownTileRenderer(void);
void __fastcall AdvanceCameraTrack(int step);
void __fastcall LatchForkBranch(int branch);
int __fastcall ReleaseGameResources(int status);

enum { PAGE = 4096, CANARY = 16 };

static BYTE *guard_pages(size_t writable)
{
    BYTE *base;
#if defined(_WIN64)
    static uintptr_t hint = UINT64_C(0x7298000000);
    base = VirtualAlloc((void *)hint, writable + PAGE, MEM_RESERVE, PAGE_NOACCESS);
    hint += 0x10000;
    REQUIRE((uintptr_t)base > UINT32_MAX);
#else
    base = VirtualAlloc(NULL, writable + PAGE, MEM_RESERVE, PAGE_NOACCESS);
    REQUIRE(base);
#endif
    REQUIRE(VirtualAlloc(base, writable, MEM_COMMIT, PAGE_READWRITE) == base);
    return base;
}

static struct Allocation guarded(size_t size)
{
    size_t writable = (size + CANARY + PAGE - 1) & ~(size_t)(PAGE - 1);
    BYTE *base = guard_pages(writable);
    BYTE *data = base + writable - ((size + CANARY + 15) & ~(size_t)15);
    memset(data + size, 0xa5, CANARY);
    return (struct Allocation){base, data, size};
}

static void unguard(struct Allocation allocation)
{
    unsigned i;
    for (i = 0; i < 16; ++i) REQUIRE(allocation.data[allocation.bytes + i] == 0xa5);
    REQUIRE(VirtualFree(allocation.base, 0, MEM_RELEASE));
}

DWORD *__fastcall PoolAlloc(unsigned int bytes)
{
    unsigned i;
    if (++allocation_calls == fail_call) return NULL;
    for (i = 0; i < sizeof(allocations) / sizeof(*allocations); ++i) {
        if (allocations[i].base) continue;
        allocations[i] = guarded(bytes);
        ++live_allocations;
        return (DWORD *)allocations[i].data;
    }
    REQUIRE(0);
    return NULL;
}

void __fastcall PoolFree(void *p)
{
    unsigned i;
    if (!p) return;
    for (i = 0; i < sizeof(allocations) / sizeof(*allocations); ++i) {
        if (allocations[i].data != p) continue;
        unguard(allocations[i]);
        allocations[i] = (struct Allocation){0};
        --live_allocations;
        return;
    }
    REQUIRE(0);
}

/* The loader owns the graph span. This fixture supplies already-bound nodes. */
struct TileNode *rr95_course_runtime_nodes(const struct TileNode *root, size_t *count)
{
    if (root && root == deep_nodes) {
        *count = deep_node_count;
        return deep_nodes;
    }
    if (!fixture || root != &fixture->nodes[ROOT]) {
        *count = 0;
        return NULL;
    }
    *count = NODE_COUNT;
    return fixture->nodes;
}

void *__real_calloc(size_t count, size_t size);
void *__wrap_calloc(size_t count, size_t size)
{
    return fail_walk_allocation ? NULL : __real_calloc(count, size);
}

int __fastcall ReleaseGameResources(int status) { fatal_status = status; return status; }
int GetRandomInt(void) { return 0; }
int __fastcall ComputeArcTanAngle(int value) { return value; }
int __fastcall GetSurfaceHeightAtOffset(struct RoadTile *tile, int lane, int z)
{
    REQUIRE(tile && z == 0x80);
    return lane / 256;
}
int __fastcall LoadMafBankSync(int family, int bank) { REQUIRE(family == 7 && bank == 0); return 1; }
void __fastcall PostMafBankRequest(int family, int bank, int kind)
{
    REQUIRE(family == 7 && bank == 0 && (kind == 1 || kind == MAF_REQUEST_LOAD));
}
void __fastcall SendForkCommand(int branch, int position, BYTE forward)
{
    ++fork_calls;
    fork_branch = branch; fork_position = position; fork_forward = forward;
}
void __fastcall SpawnHazardActor(int kind, int sprite, int lane, int offset, struct RoadTile *tile)
{
    (void)kind; (void)sprite; (void)lane; (void)offset; (void)tile;
    REQUIRE(0);
}
struct Entity *__fastcall AllocateEntity(struct ObjList *pool, struct EntityTemplate *template,
                                         int lane, int offset, struct RoadTile *tile)
{
    (void)pool; (void)template; (void)lane; (void)offset; (void)tile;
    REQUIRE(0);
    return NULL;
}
void __fastcall ProcessTrafficZoneRecord(struct EventRecord *record, struct RoadTile *tile)
{
    REQUIRE(record && tile);
}

static void configure_road(struct RoadStreams *stream, int index, int length)
{
    struct CourseSegment *s = &stream->segment;
    int i, curve = index == LEFT ? -5 : index == RIGHT ? 5 : 0;
    int grade = index == LEFT ? 2 : index == RIGHT ? -3 : 1;
    TileHazardRecord *hazards = (void *)(stream->hazard.bytes + offsetof(struct HazardChunk, adwRecord));
    s->nLength = length;
    s->nId = index + 1;
    s->pPath = &stream->path.chunk; s->pTileType = &stream->terrain.chunk;
    s->pHazards = &stream->hazard.chunk; s->pLanes = &stream->lane;
    s->pShoulders = &stream->shoulder; s->pEvents = &stream->event;
    s->pScenery = &stream->scenery; s->pResidency = &stream->residency;
    s->pPath->nCount = length;
    s->pPath->nSize = (int)offsetof(struct PathChunk, abTile) + 2 * length;
    s->pPath->nEndElevation = (short)(length * grade);
    s->pTileType->dwTag = STRIP_TAG_RBLD;
    s->pTileType->nCount = length;
    s->pTileType->nSize = RBLD_SPRITE_PAIRS + 2 * length;
    for (i = 0; i <= length; ++i) {
        BYTE *pair = stream->path.bytes + offsetof(struct PathChunk, abTile) + i * 2;
        pair[0] = (BYTE)curve; pair[1] = (BYTE)grade;
        pair = stream->terrain.bytes + RBLD_SPRITE_PAIRS + i * 2;
        pair[0] = (BYTE)(index + 1); pair[1] = (BYTE)(index + 2);
    }
    s->pHazards->nCount = 2;
    hazards[0] = (TileHazardRecord){16u << 24 | 0x101u, 32};
    hazards[1] = (TileHazardRecord){60u << 24 | 0x201u, 40};
    /* The stock routine looks ahead past the last advertised record. */
    hazards[2].dwPacked = TILE_HAZARD_POSITION_MASK;
    s->pLanes->nCount = 1;
    s->pLanes->aRecords[0].nEnd = length;
    s->pLanes->aRecords[0].abStart[0] = s->pLanes->aRecords[0].abEnd[0] = 2;
    s->pLanes->aRecords[0].abStart[1] = s->pLanes->aRecords[0].abEnd[1] = 2;
    s->pShoulders->nCount = 1;
    s->pShoulders->aRecords[0].nEnd = length;
    s->pShoulders->aRecords[0].abStartWidth[0] = s->pShoulders->aRecords[0].abEndWidth[0] = 4;
    s->pShoulders->aRecords[0].abStartWidth[1] = s->pShoulders->aRecords[0].abEndWidth[1] = 5;
    s->pEvents->nCount = 1; s->pEvents->nLength = length;
    s->pEvents->aRecords[0] = (struct EventRecord){.nStart = 8, .nEnd = 12, .bType = TILE_EVENT_FINISH, .bParam0 = 1};
    s->pScenery->nCount = 1; s->pScenery->nLength = length;
    s->pScenery->adwRun[0] = 0x003f0000;
    s->pResidency->nCount = 1; s->pResidency->bForwardLead = 94;
    s->pResidency->aRecords[0] = (struct ResidencyRecord){.nTile = 16, .bState = 1, .dwFamily = 7};
}

static void link_road(int road, int before, int after)
{
    fixture->nodes[road].apLink[0] = &fixture->nodes[after];
    fixture->nodes[road].apLink[1] = &fixture->nodes[before];
}

static struct TileNode *make_graph(void)
{
    struct TileNode *nodes = fixture->nodes;
    unsigned i;
    memset(fixture, 0, sizeof(*fixture));
    fatal_status = fork_calls = 0;
    allocation_calls = 0;
    g_bForkBranchLatched = 0;
    g_nLatchedForkBranch = 0;
    for (i = 0; i < sizeof(roads) / sizeof(*roads); ++i) {
        configure_road(&fixture->streams[i], roads[i], lengths[i]);
        nodes[roads[i]].nLength = lengths[i];
        nodes[roads[i]].pSegment = &fixture->streams[i].segment;
    }
    nodes[BEGIN].nType = COURSE_NODE_TYPE3;
    nodes[END].nType = COURSE_NODE_TYPE4;
    link_road(LEAD, BEGIN, ROOT); link_road(ROOT, LEAD, SPLIT);
    link_road(LEFT, SPLIT, MERGE); link_road(RIGHT, SPLIT, MERGE); link_road(TAIL, MERGE, END);
    nodes[SPLIT].nType = FORK_NODE_SPLIT; nodes[SPLIT].pTrunk = &nodes[ROOT];
    nodes[SPLIT].apLink[0] = &nodes[LEFT]; nodes[SPLIT].apLink[1] = &nodes[RIGHT]; nodes[SPLIT].abBranch[1] = 1;
    nodes[MERGE].nType = FORK_NODE_MERGE; nodes[MERGE].pTrunk = &nodes[TAIL];
    nodes[MERGE].apLink[0] = &nodes[LEFT]; nodes[MERGE].apLink[1] = &nodes[RIGHT]; nodes[MERGE].abBranch[0] = 1;
    return &nodes[ROOT];
}

static void check_channel(const struct StripChannel *channel, int index)
{
    const struct TileNode *node = &fixture->nodes[index];
    const struct CourseSegment *s = node->pSegment;
    REQUIRE(channel->pNode == node && channel->path.pChunk == s->pPath);
    REQUIRE(channel->lane.pChunk == s->pLanes && channel->lane.pRecord == s->pLanes->aRecords);
    REQUIRE(channel->shoulder.pChunk == s->pShoulders && channel->shoulder.pRecord == s->pShoulders->aRecords);
    REQUIRE(channel->event.pChunk == s->pEvents && channel->event.pRecord == s->pEvents->aRecords);
    REQUIRE(channel->scenery.pChunk == s->pScenery && channel->residency.pChunk == s->pResidency);
    REQUIRE(channel->tileType.pChunk == s->pTileType &&
            channel->tileType.pSpritePairs == (BYTE *)s->pTileType + RBLD_SPRITE_PAIRS);
    REQUIRE(channel->hazard.pChunk == s->pHazards);
}

static void check_walk_results(void)
{
    struct TileNode *nodes = fixture->nodes;
    int left = nodes[LEFT].pSegment->nId, right = nodes[RIGHT].pSegment->nId;
    REQUIRE(g_pFinishWalkOrigin == &nodes[ROOT] && nodes[ROOT].pSegment->nFinishDistance == 8);
    REQUIRE(nodes[TAIL].pSegment->nFinishDistance == 8 - ROOT_TILES - BRANCH_TILES);
    REQUIRE(nodes[LEFT].pSegment->pFork == &nodes[SPLIT] && nodes[RIGHT].pSegment->pFork == &nodes[SPLIT]);
    REQUIRE((nodes[LEFT].dwFlags & TILE_BRANCH_BOTH) == TILE_BRANCH_FIRST);
    REQUIRE((nodes[RIGHT].dwFlags & TILE_BRANCH_BOTH) == TILE_BRANCH_SECOND);
    REQUIRE(!nodes[TAIL].pSegment->pFork && (nodes[TAIL].dwFlags & TILE_BRANCH_BOTH) == TILE_BRANCH_BOTH);
    REQUIRE(SearchTrackSegmentTree(&nodes[ROOT], right - 1) == &nodes[RIGHT]);
    REQUIRE(!SearchTrackSegmentTree(&nodes[ROOT], NODE_COUNT));
    nodes[RIGHT].pSegment->nId = left;
    REQUIRE(SearchTrackSegmentTree(&nodes[ROOT], left - 1) == &nodes[LEFT]);
    REQUIRE(SearchTrackSegmentTree(&nodes[RIGHT], left - 1) == &nodes[RIGHT]);
    nodes[RIGHT].pSegment->nId = right;
}

static void check_snapshots(void)
{
    struct TileNode *nodes = fixture->nodes;
    int pair, i;
    for (pair = 0; pair < 2; ++pair) {
        struct TileNode *node = &nodes[pair ? MERGE : SPLIT];
        struct ForkSnapshot *snapshot = node->pSnapshot;
        REQUIRE(snapshot && node->nLength == FORK_TILES * TILE);
#if defined(_WIN64)
        REQUIRE((uintptr_t)snapshot > UINT32_MAX);
#endif
        REQUIRE(snapshot->strip.nChannels == 2 && snapshot->strip.pFork == node);
        REQUIRE(snapshot->nClearTile > 0 && snapshot->nClearTile < FORK_TILES);
        REQUIRE(snapshot->strip.nBranchGap > 1000);
        REQUIRE(snapshot->strip.bForkEvent == (pair ? FORK_EVENT_MERGE_SPAN : FORK_EVENT_SPLIT_SPAN));
        for (i = 0; i < 2; ++i) {
            check_channel(&snapshot->strip.aChannels[i], LEFT + i);
            REQUIRE(snapshot->strip.aChannels[i].nPosition == (pair ? BRANCH_TILES - FORK_TILES : FORK_TILES - 1) * TILE);
        }
    }
}

static void check_ring(void)
{
    struct RingSegment *split = g_pSegmentTable[ROOT_TILES];
    unsigned i;
    for (i = 0; i < TILE_RING_COUNT; ++i) {
        struct RingSegment *slot = g_pSegmentTable[i];
        REQUIRE(slot == &g_aRingSegments[i] && slot->nPosition == (int)i * TILE);
        REQUIRE(slot->pPrev->pNext == slot && slot->pNext->pPrev == slot);
        REQUIRE(slot->apTiles[0]->pSegment == slot && slot->apTiles[0]->pNode == &fixture->nodes[i < ROOT_TILES ? ROOT : LEFT]);
        REQUIRE(slot->apTiles[0]->nNodePosition == (int)(i < ROOT_TILES ? i : i - ROOT_TILES) * TILE);
    }
    REQUIRE(split->nForkEvent == FORK_EVENT_AFTER_SPLIT && split->bBranchCount == 2);
    REQUIRE(split->apTiles[1]->pNode == &fixture->nodes[RIGHT]);
    REQUIRE(split->apTiles[0]->apPrev[0] == split->apTiles[1]->apPrev[0]);
    REQUIRE(g_pSegmentTable[16]->apTiles[0]->bHazardCount == 1);
    for (i = 0; i < 2; ++i) {
        const ObjNode *link;
        unsigned count = 0;
        for (link = g_apRejoinEdges[i]->pHead->pNext; link->pNext; link = link->pNext) {
            const RejoinEdgeNode *edge = (const RejoinEdgeNode *)link;
            const struct TileNode *node = edge->pTile->pNode;
            REQUIRE(edge->nEdge == (int)i && TILE_NODE_REJOIN_EDGE(node, i) == edge->pTile);
            ++count;
        }
        REQUIRE(count == i + 1);
    }
    LatchForkBranch(1);
    AdvanceCameraTrack(TILE);
    REQUIRE(g_nTrackScrollBase == TILE && g_nTrackPosition == (48 + 1) * TILE);
    REQUIRE(g_pSegmentTable[0]->nPosition == 128 * TILE);
    AdvanceCameraTrack(-TILE);
    REQUIRE(g_nTrackScrollBase == 0 && g_nTrackPosition == 48 * TILE);
    REQUIRE(g_pSegmentTable[0]->nPosition == 0);
}

static void check_collapse(void)
{
    struct TileStrip *strip = CreateStrip(NULL, &fixture->nodes[ROOT], 1);
    REQUIRE(strip);
    SetForkBranchLatched(strip, 0);
    SeekTileStrip(strip, (ROOT_TILES - 1) * TILE + FRACTION);
    REQUIRE(strip->bForkEvent == FORK_EVENT_BEFORE_SPLIT);
    REQUIRE(AdvanceTileStrip(strip, TILE) && strip->bForkEvent == FORK_EVENT_AFTER_SPLIT);
    REQUIRE(strip->aChannels[0].nPosition == FRACTION && strip->nActive == 1 && strip->nChannels == 2);
    SetForkBranchLatched(strip, 1);
    SeekTileStrip(strip, (ROOT_TILES + FORK_TILES + 1) * TILE + FRACTION);
    REQUIRE(!strip->pFork && strip->nChannels == 1 && strip->nActive == 0);
    check_channel(&strip->aChannels[0], RIGHT);
    REQUIRE(strip->aChannels[0].hazard.nPosition == (FORK_TILES + 1) * TILE + FRACTION);
    PoolFree(strip);
}

static void check_reentry(int merge, int picked)
{
    struct TileNode *node = &fixture->nodes[merge ? MERGE : SPLIT];
    const struct ForkSnapshot *snapshot = node->pSnapshot;
    int boundary = merge ? BRANCH_TILES - FORK_TILES : FORK_TILES;
    const struct StripChannel *saved = &snapshot->strip.aChannels[1 - picked];
    struct TileStrip *strip = CreateStrip(NULL, &fixture->nodes[LEFT + picked], (BYTE)merge);
    REQUIRE(strip);
    SetForkBranchLatched(strip, 0);
    SeekTileStrip(strip, (boundary + (merge ? -1 : 1)) * TILE + FRACTION);
    REQUIRE(strip->nChannels == 1);
    REQUIRE(AdvanceTileStrip(strip, merge ? TILE : -TILE));
    REQUIRE(strip->nChannels == 2 && strip->nActive == picked && strip->pFork == node);
    REQUIRE(strip->bForkEvent == (merge ? FORK_EVENT_MERGE_SPAN : FORK_EVENT_SPLIT_SPAN));
    REQUIRE(strip->nBranchGap == snapshot->strip.nBranchGap && strip->nBranchSpread == snapshot->strip.nBranchSpread);
    check_channel(&strip->aChannels[0], LEFT);
    check_channel(&strip->aChannels[1], RIGHT);
    REQUIRE(strip->aChannels[picked].nPosition == boundary * TILE + FRACTION);
    REQUIRE(strip->aChannels[picked].hazard.nPosition == boundary * TILE + FRACTION);
    REQUIRE(strip->aChannels[1 - picked].nPosition == saved->nPosition + FRACTION);
    REQUIRE(strip->aChannels[1 - picked].hazard.nPosition == saved->hazard.nPosition + FRACTION);
    REQUIRE(strip->aChannels[1 - picked].residency.bForward == merge);
    if (picked && merge) {
        fork_calls = 0;
        SeekTileStrip(strip, BRANCH_TILES * TILE + FRACTION);
        REQUIRE(strip->nChannels == 1 && strip->bForkEvent == FORK_EVENT_AFTER_MERGE);
        REQUIRE(fork_calls == 1 && fork_branch == picked && fork_position == BRANCH_TILES && !fork_forward);
        check_channel(&strip->aChannels[0], TAIL);
        REQUIRE(strip->aChannels[0].nPosition == FRACTION);
    } else if (picked) {
        SeekTileStrip(strip, -TILE + FRACTION);
        REQUIRE(strip->nChannels == 1 && strip->bForkEvent == FORK_EVENT_BEFORE_SPLIT);
        check_channel(&strip->aChannels[0], ROOT);
        REQUIRE(strip->aChannels[0].nPosition == (ROOT_TILES - 1) * TILE + FRACTION);
    }
    PoolFree(strip);
}

static void check_linear_rebind(void)
{
    struct TileStrip *strip = CreateStrip(NULL, &fixture->nodes[ROOT], 0);
    REQUIRE(strip && AdvanceTileStrip(strip, FRACTION));
    REQUIRE(AdvanceTileStrip(strip, -TILE));
    check_channel(&strip->aChannels[0], LEAD);
    REQUIRE(strip->aChannels[0].nPosition == lengths[0] * TILE - FRACTION);
    REQUIRE(AdvanceTileStrip(strip, TILE));
    check_channel(&strip->aChannels[0], ROOT);
    REQUIRE(strip->aChannels[0].nPosition == TILE - FRACTION);
    PoolFree(strip);
}

static void check_released(void)
{
    REQUIRE(!live_allocations && !g_pTileTreeRoot && !g_pTilePool);
    REQUIRE(!g_apRejoinEdges[0] && !g_apRejoinEdges[1] && !g_pRejoinEdgeNodePool);
    REQUIRE(!fixture->nodes[SPLIT].pSnapshot && !fixture->nodes[MERGE].pSnapshot);
    unsigned i;
    REQUIRE(!g_bTileRenderingReady && !g_bTileRenderingInitialized && !g_bTrackWalkCompleted && !g_pFinishWalkOrigin);
    REQUIRE(!g_TileStripForwardTraversal.aChannels[0].pNode && !g_TileStripReverseTraversal.aChannels[0].pNode);
    REQUIRE(!g_TileStripForwardTraversal.aChannels[1].hazard.pChunk && !g_TileStripReverseTraversal.aChannels[1].residency.pChunk);
    for (i = 0; i < sizeof(roads) / sizeof(*roads); ++i) {
        REQUIRE(!TILE_NODE_REJOIN_EDGE(&fixture->nodes[roads[i]], 0) && !TILE_NODE_REJOIN_EDGE(&fixture->nodes[roads[i]], 1));
    }
    for (i = 0; i < TILE_RING_COUNT; ++i) REQUIRE(!g_aRingSegments[i].aTiles[0].pNode && !g_aRingSegments[i].aTiles[1].pNode);
}

static void check_failures(unsigned startup_allocations)
{
    unsigned i;
    for (i = 1; i <= startup_allocations; ++i) {
        struct TileNode *root = make_graph();
        fail_call = i;
        InitializeTileRendering(root, 48 * TILE);
        REQUIRE(fatal_status == ERROR_NOT_ENOUGH_MEMORY);
        check_released();
        ShutdownTileRenderer();
        check_released();
    }
    fail_call = 0;
    make_graph();
    fixture->nodes[LEFT].nLength = FORK_TILES - 1;
    InitializeTileRendering(&fixture->nodes[ROOT], 48 * TILE);
    REQUIRE(fatal_status == ERROR_INVALID_DATA && !allocation_calls);
    check_released();

    fail_walk_allocation = 1;
    InitializeTileRendering(make_graph(), 48 * TILE);
    fail_walk_allocation = 0;
    REQUIRE(fatal_status == ERROR_NOT_ENOUGH_MEMORY);
    check_released();
}

static void check_preferred_finish_branch(void)
{
    struct TileNode *root = make_graph(), *nodes = fixture->nodes;
    nodes[SPLIT].abBranch[0] = 1;
    nodes[SPLIT].abBranch[1] = 0;
    nodes[RIGHT].nLength -= 4;
    nodes[RIGHT].pSegment->nLength = nodes[RIGHT].nLength;
    nodes[RIGHT].pSegment->pPath->nCount = nodes[RIGHT].nLength;
    g_pTileTreeRoot = root;
    REQUIRE(!rr95_track_setup_walks(root));
    REQUIRE(nodes[TAIL].pSegment->nFinishDistance == 8 - ROOT_TILES - nodes[RIGHT].nLength);
    ShutdownTileRenderer();
    check_released();
}

static void check_deep_walk(void)
{
    enum { COUNT = RR95_COURSE_MAX_NODES, ROADS = COUNT - 2 };
    struct CourseSegment *segments = calloc(ROADS, sizeof(*segments));
    struct TileNode *nodes = calloc(COUNT, sizeof(*nodes));
    REQUIRE(nodes && segments);
    nodes[ROADS].nType = COURSE_NODE_TYPE3;
    nodes[ROADS + 1].nType = COURSE_NODE_TYPE4;
    for (unsigned i = 0; i < ROADS; ++i) {
        nodes[i].apLink[0] = &nodes[i + 1 == ROADS ? ROADS + 1 : i + 1];
        nodes[i].apLink[1] = &nodes[i ? i - 1 : ROADS];
        nodes[i].pSegment = &segments[i];
        nodes[i].nLength = segments[i].nLength = 4;
        segments[i].nId = (int)i + 1;
    }
    segments[ROADS - 1].nFinishOffset = 2;
    deep_node_count = COUNT;
    g_pTileTreeRoot = deep_nodes = nodes;
    REQUIRE(!rr95_track_setup_walks(nodes));
    REQUIRE(g_bTrackWalkCompleted && g_pFinishWalkOrigin == nodes);
    REQUIRE(segments[0].nFinishDistance == (ROADS - 1) * 4 + 2);
    REQUIRE(segments[ROADS - 1].nFinishDistance == 2);
    REQUIRE((nodes[ROADS - 1].dwFlags & TILE_BRANCH_BOTH) == TILE_BRANCH_BOTH);
    REQUIRE(SearchTrackSegmentTree(nodes, ROADS - 1) == &nodes[ROADS - 1]);
    REQUIRE(!SearchTrackSegmentTree(nodes, ROADS));
    ShutdownTileRenderer();
    check_released();
    deep_nodes = NULL;
    free(segments);
    free(nodes);
}

static void check_empty_streams(void)
{
    struct TileNode *root = make_graph();
    struct TileStrip strip = {0};
    struct EventState active = {0};
    struct CourseSegment *s = root->pSegment;
    InitEventState(&active, s->pEvents, 1);
    AdvanceEventState(&active, 8 * TILE);
    REQUIRE(active.nType && active.pRecord);
    s->pScenery->nCount = s->pEvents->nCount = s->pHazards->nCount = s->pResidency->nCount = 0;
    struct EventRecord *header = (struct EventRecord *)&s->pEvents->nCount;
    for (BYTE start = 0; start <= 1; ++start) {
        struct EventState event = active;
        BYTE type, param0, param1, param2;
        InitEventState(&event, s->pEvents, start);
        REQUIRE(event.pChunk == s->pEvents && event.pRecord == (start ? s->pEvents->aRecords : header));
        AdvanceEventState(&event, start ? TILE : -TILE);
        GetEventData(&event, &type, &param0, &param1, &param2);
        if (start) REQUIRE(!GetEventFlags(&event) && !type && param0 == 1 && !param1 && !param2);
        else REQUIRE(GetEventFlags(&event) && type == 1 && !param0 && !param1 && !param2);
    }
    REQUIRE(CreateStrip(&strip, root, 0) && AdvanceTileStrip(&strip, TILE));
    REQUIRE(!strip.aChannels[0].scenery.pChunk && strip.aChannels[0].event.pRecord == s->pEvents->aRecords);
    REQUIRE(!strip.aChannels[0].hazard.pChunk && !strip.aChannels[0].residency.pChunk);
    BindChannelNode(&strip.aChannels[0], root, 0);
    REQUIRE(strip.aChannels[0].event.pRecord == header && !strip.aChannels[0].hazard.pChunk && !strip.aChannels[0].residency.pChunk);
}

static void check_hazard_reversal(void)
{
    union HazardStore store = {0};
    struct HazardChunk *chunk = &store.chunk;
    struct HazardState state;
    struct RoadTile tile = {0};
    TileHazardRecord *records = (void *)chunk->adwRecord;
    chunk->nSize = sizeof(store);
    chunk->nCount = 3;
    records[0] = (TileHazardRecord){(2u << 16) | 0x101, 24};
    records[1] = (TileHazardRecord){(5u << 16) | 0x201, 48};
    records[2] = (TileHazardRecord){(5u << 16) | 0x301, 72};

    InitHazardState(&state, chunk, 8, 1);
    AdvanceHazardState(&state, 5 * TILE);
    PlaceTileHazards(&state, &tile);
    REQUIRE(tile.bHazardCount == 2 && tile.aHazard[0].nLane == 48 && tile.aHazard[1].nLane == 72);
    for (unsigned pass = 0; pass < 2; ++pass) {
        AdvanceHazardState(&state, 2 * TILE);
        AdvanceHazardState(&state, -TILE);
        PlaceTileHazards(&state, &tile);
        REQUIRE(!tile.bHazardCount);
        AdvanceHazardState(&state, -TILE);
        PlaceTileHazards(&state, &tile);
        REQUIRE(tile.bHazardCount == 1 && tile.aHazard[0].nLane == 72);
    }
    AdvanceHazardState(&state, -3 * TILE);
    PlaceTileHazards(&state, &tile);
    REQUIRE(tile.bHazardCount == 1 && tile.aHazard[0].nLane == 24);

    InitHazardState(&state, chunk, 6, 0);
    PlaceTileHazards(&state, &tile);
    REQUIRE(tile.bHazardCount == 1 && tile.aHazard[0].nLane == 72);

    records[2].dwPacked |= TILE_HAZARD_DISABLED;
    InitHazardState(&state, chunk, 8, 1);
    AdvanceHazardState(&state, 6 * TILE);
    AdvanceHazardState(&state, -TILE);
    PlaceTileHazards(&state, &tile);
    REQUIRE(!tile.bHazardCount);
}

static void check_stream_bounds(void)
{
    BYTE *page = guard_pages(PAGE), *end = page + PAGE;
    struct RoadTile tile = {0};
    struct PathState path;
    struct TileTypeState terrain;
    struct HazardState hazard;
    struct PathChunk *rp = (void *)(end - 20);
    struct TileTypeChunk *rb = (void *)(end - 24);
    TileHazardRecord *record = (void *)(end - 8);
    struct HazardChunk *rh = (void *)(end - 24);
    BYTE *sprites = (BYTE *)rb + RBLD_SPRITE_PAIRS;
    int curve, grade;

    /* Reverse rebinding can leave a cursor at the boundary after the last tile. */
    rp->nSize = 20; rp->nCount = 2;
    end[-4] = 5; end[-3] = 7; end[-2] = 12; end[-1] = 34;
    InitPathState(&path, rp, 0);
    GetPathCurveAndGrade(&path, &curve, &grade);
    REQUIRE(curve == 12 && grade == 34);
    AdvancePathState(&path, TILE);
    REQUIRE(path.nElevation == 34);
    AdvancePathState(&path, -TILE);
    REQUIRE(path.nElevation == 0);
    path.nPosition = -TILE;
    GetPathCurveAndGrade(&path, &curve, &grade);
    REQUIRE(curve == 5 && grade == 7);

    rb->dwTag = STRIP_TAG_RBLD; rb->nSize = 22; rb->nCount = 2;
    sprites[2] = 56; sprites[3] = 78; sprites[4] = 0xaa; sprites[5] = 0xbb;
    InitTileTypeState(&terrain, rb, 2 * TILE);
    ProcessTileType(&terrain, &tile);
    REQUIRE(tile.abSideSprite[0] == 56 && tile.abSideSprite[1] == 78);

    rh->nCount = 1;
    *record = (TileHazardRecord){0x101, 32};
    InitHazardState(&hazard, rh, 1, 1);
    PlaceTileHazards(&hazard, &tile);
    REQUIRE(tile.bHazardCount == 1 && tile.aHazard[0].nLane == 32);
    AdvanceHazardState(&hazard, TILE);
    REQUIRE(hazard.nIndex == 1);
    AdvanceHazardState(&hazard, -TILE);
    PlaceTileHazards(&hazard, &tile);
    REQUIRE(hazard.nIndex == 0 && tile.bHazardCount == 1 && tile.aHazard[0].nLane == 32);
    InitHazardState(&hazard, rh, 1, 0);
    PlaceTileHazards(&hazard, &tile);
    REQUIRE(hazard.nIndex == 0 && tile.bHazardCount == 1 && tile.aHazard[0].nLane == 32);
    REQUIRE(VirtualFree(page, 0, MEM_RELEASE));
}

int main(void)
{
    struct Allocation backing = guarded(sizeof(*fixture));
    unsigned startup_allocations;
    fixture = (struct Fixture *)backing.data;
    InitializeTileRendering(make_graph(), 48 * TILE);
    REQUIRE(!fatal_status && g_bTileRenderingReady && g_bTileRenderingInitialized && g_bTrackWalkCompleted);
    startup_allocations = allocation_calls;
    REQUIRE(startup_allocations == 8 && live_allocations == startup_allocations);
    check_walk_results();
    check_snapshots();
    check_ring();
    check_linear_rebind();
    check_collapse();
    check_reentry(1, 0); check_reentry(1, 1);
    check_reentry(0, 0); check_reentry(0, 1);
    ShutdownTileRenderer();
    check_released();
    check_failures(startup_allocations);
    check_preferred_finish_branch();
    check_deep_walk();
    check_empty_streams();
    check_hazard_reversal();
    check_stream_bounds();
    InitializeTileRendering(make_graph(), 48 * TILE);
    REQUIRE(!fatal_status && g_bTileRenderingReady && allocation_calls == startup_allocations);
    check_snapshots();
    ShutdownTileRenderer();
    check_released();
    unguard(backing);
    return 0;
}
