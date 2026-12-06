#include "fork_profiles.h"
#include "fixed_math.h"

#define RR_TRACK_RECORDS
#define RR_RENDERREC_TILES_ONLY
#include "RENDERREC.H"
#include "TRACKREC.H"
#include "TILEGEOM.H"
#include "TILEFORK.H"

#include <stdint.h>

_Static_assert(sizeof(int) == 4 && sizeof(LONG) == 4, "fork arithmetic uses 32-bit words");
_Static_assert(PROFILE_POINTS_PER_SIDE == 3 && ROAD_SIDE_COUNT == 2, "fork profile dimensions");

static int32_t add32(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t sub32(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

/* IMUL keeps only the low word before SAR, unlike a full-width FixedMul. */
static int32_t scale32(int32_t value, int32_t scale)
{
    return (int32_t)((uint32_t)value * (uint32_t)scale) >> 16;
}

void __fastcall rr95_reconcile_fork_profiles(struct RingSegment *segment, DWORD forward)
{
    struct RoadTile *left = segment->apTiles[0];
    struct RoadTile *right = segment->apTiles[1];
    int depth = segment->bForkDepth;
    int i;
    (void)forward;

    if (depth > 0) {
        struct TileNode *node = left->pNode;
        int32_t numerator, scale;
        if (left->bShape == TILE_SHAPE_RHIL || depth > 2) {
            left->anShoulderHeight[1] = 0;
            right->anShoulderHeight[0] = 0;
        }
        if (left->bShape == TILE_SHAPE_RHIL) {
            for (i = 0; i < PROFILE_POINTS_PER_SIDE; ++i) {
                left->aptProfile[i * ROAD_SIDE_COUNT + 1].y = 0;
                right->aptProfile[i * ROAD_SIDE_COUNT].y = 0;
            }
        }
        node = node->apLink[segment->nForkEvent == FORK_EVENT_MERGE_SPAN ||
                            segment->nForkEvent == FORK_EVENT_BEFORE_MERGE ? 0 : 1];
        numerator = (int32_t)((uint32_t)sub32(node->pSnapshot->nClearTile, depth) << 16);
        scale = rr_shifted_divide(numerator, node->pSnapshot->nClearTile, 0);
        if (scale < 0) scale = 0;
        if (add32(left->anShoulderWidth[1], right->anShoulderWidth[0]) > segment->nBranchGap) {
            left->anShoulderWidth[1] = right->anShoulderWidth[0] = segment->nBranchGap / 2;
            if (scale < 0x8000) scale = 0x8000;
        }
        left->anShoulderWidth[1] = scale32(left->anShoulderWidth[1], scale);
        right->anShoulderWidth[0] = scale32(right->anShoulderWidth[0], scale);
        left->anOuterEdge[1] = add32(left->anRoadEdge[1], left->anShoulderWidth[1]);
        right->anOuterEdge[0] = sub32(right->anRoadEdge[0], right->anShoulderWidth[0]);
    } else if (left->bShape == TILE_SHAPE_RHIL) {
        /* The original REP MOVSD copies propagate one inserted point forward.
         * A memmove would retain later points and change the resulting profile. */
        int l[4][2], r[4][2], point[2];
        int li = 1, ri = 1;
        int found = 0;
        l[0][0] = left->anOuterEdge[1];
        l[0][1] = 0;
        r[0][0] = add32(right->anOuterEdge[0], segment->nBranchGap);
        r[0][1] = 0;
        for (i = 0; i < PROFILE_POINTS_PER_SIDE; ++i) {
            l[i + 1][0] = left->aptProfile[i * ROAD_SIDE_COUNT + 1].x;
            l[i + 1][1] = left->aptProfile[i * ROAD_SIDE_COUNT + 1].y;
            r[i + 1][0] = add32(right->aptProfile[i * ROAD_SIDE_COUNT].x, segment->nBranchGap);
            r[i + 1][1] = right->aptProfile[i * ROAD_SIDE_COUNT].y;
        }
        for (i = 0; i < PROFILE_POINTS_PER_SIDE && !found; ++i) {
            if (l[li][0] < r[ri][0] && li < 3) ++li;
            found = l[li][0] >= r[ri][0];
            if (!found && ri < 3) ++ri;
        }
        if (!found) found = r[ri][0] <= l[li][0];
        if (found) {
            if (!InterpolateTrackPoint(l[li - 1], l[li], r[ri - 1], r[ri], point)) {
                point[0] = add32(r[ri][0], l[li][0]) / 2;
                point[1] = add32(r[ri][1], l[li][1]) / 2;
            }
            if (!depth) point[1] = 0;
            for (i = li; i < 4; ++i) {
                l[i][0] = point[0];
                l[i][1] = point[1];
            }
            for (i = ri; i < 4; ++i) {
                r[i][0] = point[0];
                r[i][1] = point[1];
            }
        } else {
            li = ri = 4;
        }
        segment->bHillBandsA = (signed char)li;
        segment->bHillBandsB = (signed char)ri;
        for (i = 0; i < PROFILE_POINTS_PER_SIDE; ++i) {
            left->aptProfile[i * ROAD_SIDE_COUNT + 1].x = l[i + 1][0];
            left->aptProfile[i * ROAD_SIDE_COUNT + 1].y = l[i + 1][1];
            right->aptProfile[i * ROAD_SIDE_COUNT].x = sub32(r[i + 1][0], segment->nBranchGap);
            right->aptProfile[i * ROAD_SIDE_COUNT].y = r[i + 1][1];
        }
    }
}

#if defined(__x86_64__)
void __fastcall ReconcileForkProfiles(struct RingSegment *segment, DWORD forward)
{
    rr95_reconcile_fork_profiles(segment, forward);
}
#endif
