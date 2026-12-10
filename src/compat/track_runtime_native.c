#include "track_runtime_native.h"
#include "course_runtime_native.h"
#include "course_tree_native.h"
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define RR_TRACK_RECORDS
#include "TILESTREAM.H"
#include "TILEBUILD.H"

#if defined(_WIN64)
_Static_assert(sizeof(struct StripChannel) == 0x258 &&
               offsetof(struct StripChannel, hazard) == 0x210, "native strip channel");
_Static_assert(sizeof(struct TileStrip) == 0x4e0 &&
               offsetof(struct TileStrip, aChannels) == 0x30, "native strip");
_Static_assert(sizeof(struct ForkSnapshot) == 0x4e8 &&
               offsetof(struct ForkSnapshot, nClearTile) == 0x4e0, "native snapshot");
_Static_assert(sizeof(struct RoadTile) == 0x1b0 &&
               offsetof(struct RoadTile, nNodePosition) == 8, "native road tile");
_Static_assert(sizeof(struct RingSegment) == 0x3b0 &&
               offsetof(struct RingSegment, aTiles) == 0x50, "native ring segment");
#endif

static size_t pair_count(int count, int bytes, size_t offset)
{
    size_t available;
    if (count <= 0 || bytes < 0 || offset > (size_t)bytes) return 0;
    available = ((size_t)bytes - offset) / 2;
    return (size_t)count < available ? (size_t)count : available;
}

static size_t pair_offset(int position, size_t count)
{
    size_t tile = position > 0 ? (unsigned)position >> 8 : 0;
    /* Reverse rebinding can remain at the segment's end for one step. */
    return 2 * (tile < count ? tile : count - 1);
}

const signed char *rr95_track_path_pair(const struct PathChunk *path, int position)
{
    static const signed char empty[2];
    size_t offset = offsetof(struct PathChunk, abTile);
    size_t count = path ? pair_count(path->nCount, path->nSize, offset) : 0;
    return count ? (const signed char *)path + offset + pair_offset(position, count) : empty;
}

const BYTE *rr95_track_sprite_pair(const struct TileTypeState *state)
{
    static const BYTE empty[2];
    uintptr_t base = (uintptr_t)state->pChunk;
    uintptr_t start = (uintptr_t)state->pSpritePairs;
    size_t count;
    if (!base || start < base) return empty;
    count = pair_count(state->pChunk->nCount, state->pChunk->nSize, start - base);
    return count ? state->pSpritePairs + pair_offset(state->nPosition, count) : empty;
}

static DWORD hazard_tile(const TileHazardRecord *record)
{
    return (record->dwPacked & TILE_HAZARD_POSITION_MASK) >> 16;
}

void __fastcall AdvanceHazardState(struct HazardState *state, int step)
{
    const struct HazardChunk *chunk = state->pChunk;
    int index = state->nIndex;
    state->nPosition = (int)((DWORD)state->nPosition + (DWORD)step);
    if (!chunk || chunk->nCount <= 0 || (unsigned)index > (unsigned)chunk->nCount) return;

    const TileHazardRecord *records = (const TileHazardRecord *)chunk->adwRecord;
    DWORD tile = (DWORD)(state->nPosition >> 8);
    /* As in Win32, the end of the table sorts after every tile, and a reversal stops on
     * the last record at or before the tile, so a rebuilt tile gets only that record. */
    if (step < 0) {
        while (index > 0 && tile < (index == chunk->nCount ? (DWORD)(TILE_HAZARD_POSITION_MASK >> 16)
                                                          : hazard_tile(&records[index]))) --index;
    } else if (step > 0) {
        while (index < chunk->nCount && tile > hazard_tile(&records[index])) ++index;
    }
    state->nIndex = index;
}

int rr95_track_validate_forks(const struct TileNode *root)
{
    size_t count, i;
    const struct TileNode *nodes = rr95_course_runtime_nodes(root, &count);
    if (!nodes) return 0;
    for (i = 0; i < count; ++i) {
        const struct TileNode *node = &nodes[i];
        unsigned j;
        if (node->nType != FORK_NODE_SPLIT && node->nType != FORK_NODE_MERGE) continue;
        for (j = 0; j < 2; ++j) {
            const struct TileNode *branch = node->apLink[j];
            /* CopyForkGrades uses the first or last 81 pairs before the snapshot
             * walk starts. Runtime node length and RPTH extent must agree. */
            if (!branch || branch->nType != FORK_NODE_SEGMENT || branch->nLength < RR95_FORK_SPAN_TILES ||
                !branch->pSegment || !branch->pSegment->pPath ||
                branch->pSegment->pPath->nCount != branch->nLength) return 0;
        }
    }
    return 1;
}

struct WalkFrame {
    struct TileNode *node, *fork;
    int distance, result;
    unsigned phase;
    DWORD branch_flags;
};

struct TrackWalk {
    struct TileNode *nodes;
    struct WalkFrame *frames;
    size_t count, depth;
};

static int walk_span(struct TrackWalk *walk, const struct TileNode *root)
{
    walk->nodes = rr95_course_runtime_nodes(root, &walk->count);
    return walk->nodes && walk->count && walk->count <= RR95_COURSE_MAX_NODES;
}

static size_t node_index(const struct TrackWalk *walk, const struct TileNode *node)
{
    uintptr_t base = (uintptr_t)walk->nodes, address = (uintptr_t)node;
    uintptr_t offset;
    if (address < base) return walk->count;
    offset = address - base;
    if (offset % sizeof(*node) || offset / sizeof(*node) >= walk->count) return walk->count;
    return offset / sizeof(*node);
}

static int push_frame(struct TrackWalk *walk, struct WalkFrame frame)
{
    if (walk->depth == walk->count || node_index(walk, frame.node) == walk->count) return 0;
    walk->frames[walk->depth++] = frame;
    return 1;
}

static int push_forward(struct TrackWalk *walk, struct TileNode *node)
{
    switch (node->nType) {
    case COURSE_NODE_SEGMENT:
        return push_frame(walk, (struct WalkFrame){.node = node->apLink[0]});
    case COURSE_NODE_SPLIT:
        /* LIFO entries keep the left-before-right order of the original walk. */
        return push_frame(walk, (struct WalkFrame){.node = node->apLink[1]}) &&
               push_frame(walk, (struct WalkFrame){.node = node->apLink[0]});
    case COURSE_NODE_MERGE:
        return push_frame(walk, (struct WalkFrame){.node = node->pTrunk});
    default:
        return node->nType == COURSE_NODE_TYPE3 || node->nType == COURSE_NODE_TYPE4;
    }
}

static DWORD prepare_track(struct TrackWalk *walk, struct TileNode *root)
{
    if (!push_frame(walk, (struct WalkFrame){.node = root})) return ERROR_INVALID_DATA;
    while (walk->depth) {
        struct TileNode *node = walk->frames[--walk->depth].node;
        if (node->dwFlags & FORK_VISITED) continue;
        node->dwFlags |= FORK_VISITED;
        if (node->nType == COURSE_NODE_SEGMENT) {
            int finish;
            PrepareHazardRecords(node->pSegment->pHazards);
            finish = FindFinishTile(node->pSegment->pEvents);
            if (finish) node->pSegment->nFinishOffset = finish;
        } else if (node->nType == COURSE_NODE_SPLIT || node->nType == COURSE_NODE_MERGE) {
            node->nLength = RR95_FORK_SPAN_TILES * 256;
            CopyForkGrades(node);
            if (!BuildForkStripSnapshot(node, node->nType == COURSE_NODE_SPLIT ? 1 : -1))
                return ERROR_NOT_ENOUGH_MEMORY;
        }
        if (!push_forward(walk, node)) return ERROR_INVALID_DATA;
    }
    return ERROR_SUCCESS;
}

enum FinishPhase { FINISH_ENTER, FINISH_STORE, FINISH_ADD, FINISH_MERGE, FINISH_BRANCH, FINISH_RESTORE };

static int store_distance(int64_t distance, int *out)
{
    if (distance < INT_MIN || distance > INT_MAX) return 0;
    *out = (int)distance;
    return 1;
}

/* Keep the recursive walk's preferred branch and its return value separate
 * from the other branch, which still needs its distances populated. */
static int calculate_finish_distances(struct TrackWalk *walk, struct TileNode *root)
{
    size_t budget = 8 * walk->count;
    int result = 0;
    if (!push_frame(walk, (struct WalkFrame){.node = root, .distance = -1})) return 0;
    while (walk->depth) {
        struct WalkFrame *frame = &walk->frames[walk->depth - 1];
        struct TileNode *node = frame->node;
        if (!budget--) return 0;
        switch (frame->phase) {
        case FINISH_STORE:
        case FINISH_ADD:
            if (frame->phase == FINISH_ADD && !store_distance((int64_t)frame->result + result, &frame->result))
                return 0;
            result = node->pSegment->nFinishDistance = frame->result;
            break;
        case FINISH_BRANCH:
            frame->phase = FINISH_RESTORE;
            frame->result = result;
            if (!push_frame(walk, (struct WalkFrame){.node = node->apLink[(unsigned)node->abBranch[1]],
                                                     .distance = frame->distance})) return 0;
            continue;
        case FINISH_RESTORE:
            result = frame->result;
            break;
        case FINISH_MERGE:
            break;
        case FINISH_ENTER:
            if (frame->distance < 0) {
                g_pFinishWalkOrigin = node;
                frame->distance = 0;
            }
            switch (node->nType) {
            case COURSE_NODE_SEGMENT: {
                int next_distance = 0;
                if (node->dwFlags & TILE_FINISH_DISTANCE_SET) {
                    result = node == g_pFinishWalkOrigin ? 0 : node->pSegment->nFinishDistance;
                    break;
                }
                node->dwFlags |= TILE_FINISH_DISTANCE_SET;
                frame->phase = FINISH_STORE;
                if (frame->distance > 0) {
                    frame->result = -frame->distance;
                    if (!store_distance((int64_t)node->nLength + frame->distance, &next_distance)) return 0;
                } else if (node->pSegment->nFinishOffset) {
                    frame->result = node->pSegment->nFinishOffset;
                    if (!store_distance((int64_t)node->nLength - frame->result, &next_distance)) return 0;
                } else {
                    frame->phase = FINISH_ADD;
                    frame->result = node->nLength;
                }
                if (!push_frame(walk, (struct WalkFrame){.node = node->apLink[0], .distance = next_distance})) return 0;
                continue;
            }
            case COURSE_NODE_SPLIT:
                if ((unsigned)node->abBranch[0] > 1 || (unsigned)node->abBranch[1] > 1) return 0;
                frame->phase = FINISH_BRANCH;
                if (!push_frame(walk, (struct WalkFrame){.node = node->apLink[(unsigned)node->abBranch[0]],
                                                         .distance = frame->distance})) return 0;
                continue;
            case COURSE_NODE_MERGE:
                frame->phase = FINISH_MERGE;
                if (!push_frame(walk, (struct WalkFrame){.node = node->pTrunk, .distance = frame->distance})) return 0;
                continue;
            case COURSE_NODE_TYPE3:
            case COURSE_NODE_TYPE4:
                result = 0;
                break;
            default:
                return 0;
            }
            break;
        }
        --walk->depth;
    }
    return 1;
}

static int mark_branches(struct TrackWalk *walk, struct TileNode *root)
{
    size_t budget = 4 * walk->count;
    if (!push_frame(walk, (struct WalkFrame){.node = root, .branch_flags = TILE_BRANCH_BOTH})) return 0;
    while (walk->depth) {
        struct WalkFrame route = walk->frames[--walk->depth];
        struct TileNode *node = route.node;
        if (!budget--) return 0;
        if (node->dwFlags & TILE_BRANCH_BOTH) continue;
        while (node->nType == COURSE_NODE_SEGMENT) {
            if (!budget--) return 0;
            node->dwFlags |= route.branch_flags;
            node->pSegment->pFork = route.fork;
            node = node->apLink[0];
            if (node_index(walk, node) == walk->count) return 0;
        }
        if (node->nType == COURSE_NODE_SPLIT) {
            if (!push_frame(walk, (struct WalkFrame){.node = node->apLink[1], .fork = node,
                                                    .branch_flags = TILE_BRANCH_SECOND}) ||
                !push_frame(walk, (struct WalkFrame){.node = node->apLink[0], .fork = node,
                                                    .branch_flags = TILE_BRANCH_FIRST})) return 0;
        } else if (node->nType == COURSE_NODE_MERGE) {
            if (!push_frame(walk, (struct WalkFrame){.node = node->pTrunk, .branch_flags = TILE_BRANCH_BOTH})) return 0;
        } else if (node->nType != COURSE_NODE_TYPE3 && node->nType != COURSE_NODE_TYPE4) {
            return 0;
        }
    }
    return 1;
}

DWORD rr95_track_setup_walks(struct TileNode *root)
{
    struct TrackWalk walk = {0};
    DWORD status;
    if (!walk_span(&walk, root)) return ERROR_INVALID_DATA;
    walk.frames = calloc(walk.count, sizeof(*walk.frames));
    if (!walk.frames) return ERROR_NOT_ENOUGH_MEMORY;

    status = prepare_track(&walk, root);
    if (!status) {
        g_bTrackWalkCompleted = 1;
        if (!calculate_finish_distances(&walk, root) || !mark_branches(&walk, root)) status = ERROR_INVALID_DATA;
    }
    free(walk.frames);
    if (status) g_bTrackWalkCompleted = 0;
    return status;
}

struct TileNode *__fastcall SearchTrackSegmentTree(struct TileNode *start, int id)
{
    struct TrackWalk walk = {0};
    struct TileNode *result = NULL;
    BYTE *seen;
    if ((unsigned)id >= RR95_COURSE_MAX_SEGMENTS || !walk_span(&walk, g_pTileTreeRoot ? g_pTileTreeRoot : start))
        return NULL;
    walk.frames = calloc(walk.count, sizeof(*walk.frames) + 1);
    if (!walk.frames) return NULL;
    seen = (BYTE *)(walk.frames + walk.count);
    if (push_frame(&walk, (struct WalkFrame){.node = start})) {
        while (walk.depth) {
            struct TileNode *node = walk.frames[--walk.depth].node;
            size_t index = node_index(&walk, node);
            if (seen[index]) continue;
            seen[index] = 1;
            if (node->nType == COURSE_NODE_SEGMENT && node->pSegment->nId == id + 1) {
                result = node;
                break;
            }
            if (!push_forward(&walk, node)) break;
        }
    }
    free(walk.frames);
    return result;
}

/* Teardown must not allocate or walk either direction of a partially built graph. */
void rr95_track_release_nodes(const struct TileNode *root)
{
    size_t count, i;
    struct TileNode *nodes = rr95_course_runtime_nodes(root, &count);
    for (i = 0; i < count; ++i) {
        struct TileNode *node = &nodes[i];
        if (node->nType == FORK_NODE_SEGMENT) {
            TILE_NODE_REJOIN_EDGE(node, 0) = NULL;
            TILE_NODE_REJOIN_EDGE(node, 1) = NULL;
        } else if (node->nType == FORK_NODE_SPLIT || node->nType == FORK_NODE_MERGE) {
            ReleaseForkSnapshot(node);
        }
    }
}

void rr95_track_reset_traversal(void)
{
    unsigned i;
    g_pTileTreeRoot = g_pFinishWalkOrigin = NULL;
    memset(&g_TileStripForwardTraversal, 0, sizeof(g_TileStripForwardTraversal));
    memset(&g_TileStripReverseTraversal, 0, sizeof(g_TileStripReverseTraversal));
    for (i = 0; i < TILE_RING_COUNT; ++i) {
        g_aRingSegments[i].aTiles[0].pNode = NULL;
        g_aRingSegments[i].aTiles[1].pNode = NULL;
    }
    g_bTrackWalkCompleted = g_bTileRenderingInitialized = g_bTileRenderingReady = 0;
    g_bForkBranchLatched = 0;
    g_nLatchedForkBranch = 0;
}

void ShutdownTileRenderer(void);

void rr95_track_setup_failed(DWORD status)
{
    ShutdownTileRenderer();
    ReleaseGameResources((int)status);
}
