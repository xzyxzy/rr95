#include "track_runtime_native.h"
#include "course_runtime_native.h"
#include <string.h>
#define RR_TRACK_RECORDS
#include "TILESTREAM.H"
#include "TILEBUILD.H"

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

static size_t pair_offset(int position, size_t count)
{
    size_t tile = position > 0 ? (unsigned)position >> 8 : 0;
    /* Reverse rebinding can remain at the segment's end for one step. */
    return 2 * (tile < count ? tile : count - 1);
}

signed char *rr95_track_path_pair(struct PathChunk *path, int position)
{
    return (signed char *)path + offsetof(struct PathChunk, abTile) + pair_offset(position, (size_t)path->nCount);
}

BYTE *rr95_track_sprite_pair(const struct TileTypeState *state)
{
    size_t offset = (size_t)(state->pSpritePairs - (BYTE *)state->pChunk);
    size_t count = ((size_t)state->pChunk->nSize - offset) / 2;
    return state->pSpritePairs + pair_offset(state->nPosition, count);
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

void rr95_track_allocation_failed(void)
{
    ShutdownTileRenderer();
    ReleaseGameResources(ERROR_NOT_ENOUGH_MEMORY);
}
