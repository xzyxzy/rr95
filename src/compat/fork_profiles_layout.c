#include <stddef.h>
#include <windows.h>
#define RR_TRACK_RECORDS
#define RR_RENDERREC_TILES_ONLY
#include "RENDERREC.H"
#include "TRACKREC.H"
#include "TILENODE.H"
#include "TILEGEOM.H"
#include "TILEFORK.H"
#include "fork_profiles_constants.h"

#define CHECK(type, field, offset) \
    _Static_assert(offsetof(struct type, field) == offset, #type "." #field " assembly offset")

CHECK(RingSegment, apTiles[0], RR_SEG_LEFT_TILE);
CHECK(RingSegment, apTiles[1], RR_SEG_RIGHT_TILE);
CHECK(RingSegment, bForkDepth, RR_SEG_DEPTH);
CHECK(RingSegment, bHillBandsA, RR_SEG_LEFT_INDEX);
CHECK(RingSegment, bHillBandsB, RR_SEG_RIGHT_INDEX);
CHECK(RingSegment, nBranchGap, RR_SEG_GAP);
CHECK(RingSegment, nForkEvent, RR_SEG_EVENT);
CHECK(RoadTile, pNode, RR_TILE_NODE);
CHECK(RoadTile, bShape, RR_TILE_SHAPE);
CHECK(RoadTile, anRoadEdge[0], RR_TILE_RIGHT_ROAD);
CHECK(RoadTile, anRoadEdge[1], RR_TILE_LEFT_ROAD);
CHECK(RoadTile, anOuterEdge[0], RR_TILE_RIGHT_OUTER);
CHECK(RoadTile, anOuterEdge[1], RR_TILE_LEFT_OUTER);
CHECK(RoadTile, aptProfile[0], RR_TILE_RIGHT_PROFILE);
CHECK(RoadTile, aptProfile[1], RR_TILE_LEFT_PROFILE);
CHECK(RoadTile, aptProfile[0].y, RR_TILE_RIGHT_PROFILE_Y);
CHECK(RoadTile, aptProfile[1].y, RR_TILE_LEFT_PROFILE_Y);
CHECK(RoadTile, anShoulderWidth[0], RR_TILE_RIGHT_WIDTH);
CHECK(RoadTile, anShoulderWidth[1], RR_TILE_LEFT_WIDTH);
CHECK(RoadTile, anShoulderHeight[0], RR_TILE_RIGHT_HEIGHT);
CHECK(RoadTile, anShoulderHeight[1], RR_TILE_LEFT_HEIGHT);
CHECK(TileNode, apLink[0], RR_NODE_NEXT);
CHECK(TileNode, apLink[1], RR_NODE_PREVIOUS);
CHECK(TileNode, pSnapshot, RR_NODE_SNAPSHOT);
CHECK(ForkSnapshot, nClearTile, RR_SNAPSHOT_CLEAR_TILE);
_Static_assert(sizeof(void *) == 4 && sizeof(int) == 4, "i686 assembly word size");
_Static_assert(sizeof(POINT) == 8 && offsetof(POINT, y) == 4, "assembly point stride");
_Static_assert(PROFILE_POINTS_PER_SIDE == 3 && ROAD_SIDE_COUNT == 2, "assembly profile dimensions");
_Static_assert(TILE_SHAPE_RHIL == RR_FORK_HILL_SHAPE, "assembly hill shape");
_Static_assert(FORK_EVENT_BEFORE_MERGE == RR_FORK_BEFORE_MERGE, "assembly merge event");
_Static_assert(FORK_EVENT_MERGE_SPAN == RR_FORK_MERGE_SPAN, "assembly merge span");
