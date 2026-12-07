#ifndef RR_TRACKREC_H
#define RR_TRACKREC_H

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

// The course segment streams and the states that walk them. Every chunk starts with its tag,
// its size and a count. RR_TRACK_CHUNKS_ONLY stops after the chunks, for COURSETREE.C. A unit that defines
// RR_RESIDENCY_RECORDS_ONLY before including this header gets only the two RRSM records.
#ifndef RR_RESIDENCY_RECORDS_ONLY
#include "LANEREC.H"

// One run of an RSLD cross-section stream: shoulder widths and heights on each side at both
// ends, stepped per tile, and the edge sprites.
struct ShoulderRecord {
    int nStart;             /* 0x000, first tile */
    int nEnd;               /* 0x004, last tile */
    BYTE abStartWidth[2];   /* 0x008 */
    BYTE abEndWidth[2];     /* 0x00a */
    BYTE abStartHeight[2];  /* 0x00c */
    BYTE abEndHeight[2];    /* 0x00e */
    BYTE abEdgeSprite[2];   /* 0x010 */
    BYTE abUnused12[2];     /* 0x012 */
    int anStep[4];          /* 0x014, 16.16 steps per tile, the widths then the heights */
};

// An RSLD chunk: one segment's cross-section runs.
struct ShoulderChunk {
    DWORD dwTag;                        /* 0x000 */
    int nSize;                          /* 0x004 */
    int nCount;                         /* 0x008 */
    int nUnused0C;                      /* 0x00c */
    struct ShoulderRecord aRecords[1];  /* 0x010 */
};

// An RPTH road path chunk: two signed bytes per tile, its curve and its grade. The grades
// integrate into the elevation that the header holds at both ends.
struct PathChunk {
    DWORD dwTag;            /* 0x000 */
    int nSize;              /* 0x004 */
    int nCount;             /* 0x008, tiles */
    short nStartElevation;  /* 0x00c */
    short nEndElevation;    /* 0x00e */
    signed char abTile[2];  /* 0x010, per tile: curve, grade */
};

// An RROB scenery chunk: one packed placement dword per run (ParseSceneryRun).
struct SceneryChunk {
    DWORD dwTag;      /* 0x000 */
    int nSize;        /* 0x004 */
    int nCount;       /* 0x008 */
    int nLength;      /* 0x00c, tiles */
    DWORD dwUnused10; /* 0x010 */
    DWORD adwRun[1];  /* 0x014 */
};

// An RHZD hazard chunk: eight-byte records, TILECORE.H's TileHazardRecord.
struct HazardChunk {
    DWORD dwTag;         /* 0x000 */
    int nSize;           /* 0x004 */
    int nCount;          /* 0x008 */
    DWORD dwUnused0C;    /* 0x00c */
    DWORD adwRecord[2];  /* 0x010 */
};

#endif

// One RRSM residency trigger: at nTile, one strip loads a MAF family into one of the stream banks that the
// roadside art (scenery, side sprites, tunnels, rails, hazards) is fetched from by bank and entry.
struct ResidencyRecord {
    int nTile;          /* 0x000 */
    BYTE bState;        /* 0x004, 1 the forward strip's (advancing), 2 the reverse strip's (reversing); 3 and 4 once its prepare request is posted */
    BYTE bBank;         /* 0x005 */
    BYTE abUnused06[2]; /* 0x006 */
    DWORD dwFamily;     /* 0x008, family id in the low word */
};

// An RRSM chunk: one segment's residency triggers.
struct ResidencyChunk {
    DWORD dwTag;                         /* 0x000 */
    int nSize;                           /* 0x004 */
    int nCount;                          /* 0x008 */
    BYTE bStreamCount;                   /* 0x00c, MAF stream banks; InitializeMafStreams allocates the root node's count, at most four */
    BYTE bUnused0D;                      /* 0x00d, 93 or 94 in the stock courses */
    BYTE bForwardLead;                   /* 0x00e, a forward trigger's bank loads once the camera is this many tiles, less 8, short of it, and is prepared twice g_nMafPrefetchMargin tiles earlier */
    BYTE bUnused0F;                      /* 0x00f */
    DWORD adwUnused10[2];                /* 0x010 */
    struct ResidencyRecord aRecords[1];  /* 0x018 */
};

#ifndef RR_RESIDENCY_RECORDS_ONLY
// One RSEC event, in its own header for the light set code.
#include "EVENTREC.H"

// An RSEC chunk: one segment's event track.
struct EventChunk {
    DWORD dwTag;                     /* 0x000 */
    int nSize;                       /* 0x004 */
    int nCount;                      /* 0x008 */
    int nLength;                     /* 0x00c, tiles */
    DWORD dwEmptyEvent;              /* 0x010, zero in the stock courses; an empty chunk bound from its end reads 0x008..0x013 as one record spanning the segment, with these bytes as its type and parameters */
    struct EventRecord aRecords[1];  /* 0x014 */
};

// One band's duration and profile ranges in an RHIL run. The first value is a band's offset, the
// second its height.
struct StripRange {
    BYTE bLow;          /* 0x000, first value floor, in units of 32 */
    BYTE bHigh;         /* 0x001, first value ceiling, in units of 32 */
    BYTE bSpread;       /* 0x002, first slope spread, in units of 8 */
    signed char bLow2;  /* 0x003, second value floor, in units of 16 */
    signed char bHigh2; /* 0x004, second value ceiling, in units of 16 */
    BYTE bSpread2;      /* 0x005, second slope spread, in units of 8 */
    BYTE bMinTime;      /* 0x006, shortest duration in tiles */
    BYTE bMaxTime;      /* 0x007, longest duration in tiles */
};

// One RHIL hill run: a band sprite per side and eight band ranges, four per side.
#define HILL_SIDE_COUNT 2
#define HILL_RANGES_PER_SIDE 4

struct HillRecord {
    int nStart;            /* 0x000, first tile */
    int nEnd;              /* 0x004, last tile */
    BYTE abSprite[2];      /* 0x008, left and right */
    BYTE abUnused0A[2];    /* 0x00a */
    struct StripRange aRanges[HILL_SIDE_COUNT * HILL_RANGES_PER_SIDE]; /* 0x00c */
};

// An RHIL chunk: one segment's hill runs.
struct HillChunk {
    DWORD dwTag;                    /* 0x000 */
    int nSize;                      /* 0x004 */
    int nCount;                     /* 0x008 */
    DWORD adwUnused0C[2];           /* 0x00c */
    struct HillRecord aRecords[1];  /* 0x014 */
};

// One RMTN or RDWD run of a side: random spread and limit bytes for the tile's three bank
// values. Each value starts at half its limit.
struct MountainRecord {
    DWORD dwStart;   /* 0x000, first tile */
    BYTE bUnused04;  /* 0x004 */
    BYTE bSpread0;   /* 0x005 */
    BYTE bLimit0;    /* 0x006, in units of 2; also part of anBank[n][1] */
    BYTE bSpread1;   /* 0x007 */
    BYTE bLimit1;    /* 0x008, in units of 4 */
    BYTE bOffset1;   /* 0x009, in units of 4 */
    BYTE bSpread2;   /* 0x00a */
    BYTE bLimit2;    /* 0x00b, in units of 4 */
    int nOffset2;    /* 0x00c */
};

// An RBLD, RHIL, RMTN or RDWD tile-type chunk. The run counts and runs are RMTN and RDWD
// only, and a sprite pair per tile follows the runs; RBLD's pairs start at RBLD_SPRITE_PAIRS
// and RHIL is a HillChunk.
#define RBLD_SPRITE_PAIRS 0x10
struct TileTypeChunk {
    DWORD dwTag;                        /* 0x000 */
    int nSize;                          /* 0x004 */
    int nCount;                         /* 0x008 */
    int anRunCount[2];                  /* 0x00c, left and right */
    DWORD dwUnused14;                   /* 0x014 */
    struct MountainRecord aRecords[1];  /* 0x018, the left runs, then the right */
};

#ifndef RR_TRACK_CHUNKS_ONLY
// The course tree the strips walk.
#include "TILENODE.H"

// The state that walks an RPTH chunk, 0x0c bytes.
struct PathState {
    struct PathChunk *pChunk;  /* 0x000 */
    int nElevation;            /* 0x004, the tiles' grades summed so far */
    int nPosition;             /* 0x008, 8.8 */
};

// The state that walks an RLAN chunk, 0x1c bytes.
struct LaneState {
    struct LaneChunk *pChunk;    /* 0x000 */
    int nLength;                 /* 0x004, 8.8, the last run's end */
    int nPosition;               /* 0x008, 8.8 */
    int nIndex;                  /* 0x00c, current run */
    struct LaneRecord *pRecord;  /* 0x010, current run */
    int anLanes[2];              /* 0x014, left and right lane counts in 16.16 */
};

// The state that walks an RSLD chunk, 0x24 bytes.
struct ShoulderState {
    struct ShoulderChunk *pChunk;    /* 0x000 */
    int nLength;                     /* 0x004, 8.8, the last run's end */
    int nPosition;                   /* 0x008, 8.8 */
    int nIndex;                      /* 0x00c, current run */
    struct ShoulderRecord *pRecord;  /* 0x010, current run */
    int anWidth[2];                  /* 0x014, 16.16 */
    int anHeight[2];                 /* 0x01c, 16.16 */
};

// The state that walks an RSEC chunk, 0x14 bytes.
struct EventState {
    struct EventChunk *pChunk;    /* 0x000 */
    int nPosition;                /* 0x004, 8.8 */
    int nIndex;                   /* 0x008, current record */
    int nType;                    /* 0x00c, the record's type plus one inside it, else 0; written as a byte */
    struct EventRecord *pRecord;  /* 0x010, current record */
};

// The state that walks an RRSM chunk, 0x14 bytes.
struct ResidencyState {
    struct ResidencyChunk *pChunk;  /* 0x000 */
    int nPosition;                  /* 0x004, 8.8 */
    int nIndex;                     /* 0x008, current trigger */
    int nTile;                      /* 0x00c */
    BYTE bForward;                  /* 0x010 */
    BYTE abPad11[3];                /* 0x011 */
};

// The state that walks an RROB chunk, 0x30 bytes. ParseSceneryRun unpacks the current run's
// placement dword into the bytes from 0x14.
struct SceneryState {
    struct SceneryChunk *pChunk; /* 0x000 */
    DWORD dwUnused04;            /* 0x004 */
    int nPosition;               /* 0x008, 8.8 */
    int nIndex;                  /* 0x00c, current run */
    DWORD dwUnused10;            /* 0x010 */
    BYTE bAlternate;             /* 0x014, bit 31: the side flips every other placement */
    BYTE bMirror;                /* 0x015, bit 30: the scenery is drawn mirrored */
    BYTE bWide;                  /* 0x016, bit 29: the wider spacing scale */
    BYTE bSide;                  /* 0x017, bit 28: 1 places the run left of the road */
    BYTE bCount;                 /* 0x018, bits 24-27: placements in the run less one; its end tile is inclusive */
    BYTE bShape;                 /* 0x019, bits 16-23; 0x3f past either end of the chunk */
    BYTE bUnused1A;              /* 0x01a */
    BYTE bRepeat;                /* 0x01b, bits 12-15 when bCount is set: a placement every bRepeat + 1 tiles */
    BYTE bJitter;                /* 0x01c, bit 11: random spacing */
    BYTE bLastSlot;              /* 0x01d, bits 8-10: scenery slots per placement, less one */
    BYTE bScale;                 /* 0x01e, bits 4-7 */
    BYTE bUnused1F;              /* 0x01f, ParseSceneryRun zeroes it with each run; nothing reads it */
    int nSpacing;                /* 0x020, lateral spacing: the first slot sits this far out from the road edge, less 0xe0, and each next one this far beyond it (half to all of it with bJitter) */
    int nRunStart;               /* 0x024, first tile of the current run */
    int nRunEnd;                 /* 0x028 */
    int nTile;                   /* 0x02c */
};

// The state that walks a tile-type chunk, 0x104 bytes. RMTN and RDWD use the runs and the bank
// values, RHIL the hill record and its band ranges, RBLD only the sprite pairs.
struct TileTypeState {
    struct TileTypeChunk *pChunk;     /* 0x000 */
    int nTag;                         /* 0x004, the chunk's tag, -1 without one */
    BYTE *pSpritePairs;               /* 0x008, a sprite pair per tile */
    int nPosition;                    /* 0x00c, 8.8 */
    int nTile;                        /* 0x010 */
    int nHillIndex;                   /* 0x014, current RHIL record */
    int nLeftRun;                     /* 0x018, current left run */
    int nRightRun;                    /* 0x01c, current right run */
    struct MountainRecord *apRun[2];  /* 0x020 */
    int anValue0[2];                  /* 0x028, per side: the tile's anBank[n][0] */
    int anValue2[2];                  /* 0x030, anBank[n][2] less the run's nOffset2 */
    int anValue1[2];                  /* 0x038, anBank[n][1] less the run's bias */
    struct HillRecord *pHill;         /* 0x040, current RHIL record */
    int aanRangeStart[HILL_SIDE_COUNT][HILL_RANGES_PER_SIDE]; /* 0x044, tile each side's band range began */
    int aanRangeEnd[HILL_SIDE_COUNT][HILL_RANGES_PER_SIDE];   /* 0x064 */
    int aanValue[2][4][2];            /* 0x084, each band's profile point: offset and height */
    int aanSlope[2][4][2];            /* 0x0c4, their steps per tile */
};

// The state that walks an RHZD chunk, 0x28 bytes.
struct HazardState {
    struct HazardChunk *pChunk;  /* 0x000 */
    int nPosition;               /* 0x004, 8.8 */
    int nIndex;                  /* 0x008, next record */
    DWORD adwUnused0C[7];        /* 0x00c */
};

// One of a strip's two channels, 0x1f4 bytes: a road position and the states of its node's chunks.
struct StripChannel {
    int nChannel;                       /* 0x000 */
    struct TileNode *pNode;             /* 0x004 */
    int nPosition;                      /* 0x008, 8.8 within pNode */
    int nCenter;                        /* 0x00c, lateral center; becomes the tiles' nCenter */
    struct LaneState lane;              /* 0x010 */
    struct PathState path;              /* 0x02c */
    struct ShoulderState shoulder;      /* 0x038 */
    struct EventState event;            /* 0x05c */
    struct ResidencyState residency;    /* 0x070 */
    struct SceneryState scenery;        /* 0x084 */
    struct TileTypeState tileType;      /* 0x0b4 */
    struct HazardState hazard;          /* 0x1b8 */
    BYTE abUnused1E0[0x14];             /* 0x1e0 */
};

// A strip, 0x410 bytes (STRIP_BUFFER_SIZE): the course walked from the course tree. It follows both
// branches, one per channel, from a split until it is past the split's span with the branch latched,
// and again through a merge's span to the merge; in reverse the mirror image.
struct TileStrip {
    int nPosition;                     /* 0x000, 8.8 */
    int nActive;                       /* 0x004, the channel on the chosen branch */
    BYTE bBranchLatched;               /* 0x008, set when nActive takes g_nLatchedForkBranch (at a fork or from LatchForkBranch) or a re-entered fork span publishes it there, cleared when the strip leaves or collapses the fork; nothing reads it */
    BYTE bCollapsePending;             /* 0x009, a fork collapse still to do; CollapseStripFork clears it once g_bForkBranchLatched lets it run */
    BYTE bForward;                     /* 0x00a */
    signed char bForkEvent;            /* 0x00b, FORK_EVENT_* for the current tile */
    int nForkDepth;                    /* 0x00c, tiles to the fork's clear point */
    struct TileNode *pFork;            /* 0x010, the split or merge being crossed */
    int nBranchSpread;                 /* 0x014, the branches' RPTH curve difference summed per tile */
    int nBranchGap;                    /* 0x018, nBranchSpread summed per tile: the branches' lateral separation */
    int nChannels;                     /* 0x01c, 2 from a split until past its span with the branch latched and through a merge's span, else 1 */
    int anBranch[2];                   /* 0x020, the fork's abBranch */
    struct StripChannel aChannels[2];  /* 0x028 */
};

// A split's or merge's strip snapshot, 0x414 bytes (BuildForkStripSnapshot).
struct ForkSnapshot {
    struct TileStrip strip;  /* 0x000 */
    int nClearTile;          /* 0x410, first tile where the branches clear each other */
};
#endif
#endif

#endif
