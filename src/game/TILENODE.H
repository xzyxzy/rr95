#ifndef RR_TILENODE_H
#define RR_TILENODE_H

// A segment record of the course's SGS chunk, 0x34 bytes: its length and its stream chunks.
// nId counts from one.
struct CourseSegment {
    int nLength;                        /* 0x000, tiles */
#ifdef RR_TRACK_RECORDS
    struct PathChunk *pPath;            /* 0x004 */
    struct SceneryChunk *pScenery;      /* 0x008 */
    struct ResidencyChunk *pResidency;  /* 0x00c */
    struct TileTypeChunk *pTileType;    /* 0x010, RBLD, RHIL, RMTN or RDWD */
    struct ShoulderChunk *pShoulders;   /* 0x014 */
    struct LaneChunk *pLanes;           /* 0x018 */
    struct HazardChunk *pHazards;       /* 0x01c */
    struct TileNode *pFork;             /* 0x020, the split whose branch this is (MarkTileNode) */
    struct EventChunk *pEvents;         /* 0x024 */
#else
    void *pPath;                        /* 0x004, RPTH */
    void *pScenery;                     /* 0x008, RROB */
    void *pResidency;                   /* 0x00c, RRSM */
    void *pTileType;                    /* 0x010, RBLD, RHIL, RMTN or RDWD */
    void *pShoulders;                   /* 0x014, RSLD */
    void *pLanes;                       /* 0x018, RLAN */
    void *pHazards;                     /* 0x01c, RHZD */
    struct TileNode *pFork;             /* 0x020, the split whose branch this is (MarkTileNode) */
    void *pEvents;                      /* 0x024, RSEC */
#endif
    int nFinishDistance;                /* 0x028, CalculateSegmentFinishDistances */
    int nFinishOffset;                  /* 0x02c */
    int nId;                            /* 0x030 */
};

// A node of the course tree (the NOD chunk), typed by nType as COURSE_NODE_*.
// A road node's apLink[0] is the next node and apLink[1] the previous, its pSegment its SGS record
// and nLength its tiles.
// A split's or merge's apLink are its two branches and pTrunk the single road on its other side;
// abBranch[0] is the branch the apNext[2] and apPrev[2] walks, the finish-distance walk
// (CalculateSegmentFinishDistances) and hidden racers take and CopyForkGrades copies from, while a
// visible racer picks a branch by its lane (UpdateRacerNode); abBranch[1] is the one a strip starts
// on; the strips copy both into anBranch.
// On a road node the eight bytes from 0x18 hold instead the tiles the two rejoin edges stand on in it,
// or null, which TILE_NODE_REJOIN_EDGE reads.
struct TileNode {
    int nType;                           /* 0x000 */
    DWORD dwFlags;                       /* 0x004, FORK_VISITED, COURSE_NODE_RELOCATED and _VISITED, TILE_NODE_VISITED, TILE_FINISH_DISTANCE_SET, TILE_BRANCH_* */
    struct TileNode *apLink[2];          /* 0x008 */
    union {
        struct CourseSegment *pSegment;  /* 0x010 */
        struct TileNode *pTrunk;         /* 0x010 */
    };
    int nLength;                         /* 0x014, tiles on a road node, 8.8 on a split or merge */
    signed char abBranch[2];             /* 0x018 */
    BYTE abUnused1A[2];                  /* 0x01a, 1 and 0 on every stock split and merge; never read */
#if defined(_WIN64)
    struct RoadTile *apRejoinEdge[2];                  /* 0x01a, 1 and 0 on every stock split and merge; never read */
#endif
#ifdef RR_TRACK_RECORDS
    struct ForkSnapshot *pSnapshot;      /* 0x01c, a split's or merge's strip snapshot */
#else
    DWORD *pSnapshot;                    /* 0x01c */
#endif
};
#if defined(_WIN64)
#define TILE_NODE_REJOIN_EDGE(pNode, n) ((pNode)->apRejoinEdge[n])
#else
#define TILE_NODE_REJOIN_EDGE(pNode, n) (((struct RoadTile **)(pNode)->abBranch)[n])
#endif
// The dwFlags bit the shutdown walk (ReleaseTreeSnapshots) sets on each node it has released.
#define TILE_NODE_VISITED 0x10

#endif
