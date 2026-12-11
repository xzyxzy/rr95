#ifndef RR_TILEFORK_H
#define RR_TILEFORK_H

#include "TILESTREAM.H"

// FORK_EVENT_* is a tile's place at a fork, the same whichever way the strip moves: none, the first
// trunk tile after a merge, the first branch tile after a split, the last trunk tile before a split,
// the last branch tile before a merge, then a tile inside a split's or a merge's two-branch span.
enum {
    FORK_NODE_SEGMENT = 0, FORK_NODE_SPLIT = 1, FORK_NODE_MERGE = 2,
    FORK_VISITED = 0x1,
    FORK_EVENT_NONE = 0, FORK_EVENT_AFTER_MERGE = 1,
    FORK_EVENT_AFTER_SPLIT = 2, FORK_EVENT_BEFORE_SPLIT = 3,
    FORK_EVENT_BEFORE_MERGE = 4, FORK_EVENT_SPLIT_SPAN = 5, FORK_EVENT_MERGE_SPAN = 6
};

extern BYTE g_bForkBranchLatched;
extern int g_nLatchedForkBranch;
// With RR_TRACK_RECORDS the strips, the fork nodes and the channel states are typed.
#ifdef RR_TRACK_RECORDS
extern struct TileStrip g_TileStripReverseTraversal;
extern struct TileStrip g_TileStripForwardTraversal;

void __fastcall CollapseStripFork(struct TileStrip *pStrip);
void __fastcall SetForkBranchLatched(struct TileStrip *pStrip, BYTE bSet);
#ifdef RR_RENDERREC_H
// Without any one of the next five, SetupTileRendering and GetEventFlags move.
BYTE __fastcall AdvanceTileStrip(struct TileStrip *pStrip, int nStep);
void __fastcall SeekTileStrip(struct TileStrip *pStrip, int nPosition);
BYTE __fastcall IsForwardStrip(struct TileStrip *pStrip);
BYTE __fastcall BuildForkStripSnapshot(struct TileNode *pNode, int nDirection);
BYTE __fastcall WalkTileTrackTree(struct TileNode *pNode);
void __fastcall GetShoulderData(struct ShoulderState *pState, int *pWidths, int *pHeights, BYTE *pEdgeSprite);
#else
#include "RENDERREC.H"
BYTE __fastcall AdvanceTileStrip(struct TileStrip *, int);
// Without SeekTileStrip, InitStripChannel and BuildForkStripSnapshot move.
void __fastcall SeekTileStrip(struct TileStrip *, int);
BYTE __fastcall IsForwardStrip(struct TileStrip *);
BYTE __fastcall BuildForkStripSnapshot(struct TileNode *, int);
BYTE __fastcall WalkTileTrackTree(struct TileNode *);
void __fastcall GetShoulderData(struct ShoulderState *, int *, int *, BYTE *);
#endif
int __fastcall ProcessTileType(struct TileTypeState *pState, struct RoadTile *pTile);
#else
#if defined(_WIN64)
extern struct TileStrip g_TileStripReverseTraversal;
extern struct TileStrip g_TileStripForwardTraversal;
#else
extern int g_TileStripReverseTraversal[STRIP_BUFFER_SIZE / 4];
extern int g_TileStripForwardTraversal[STRIP_BUFFER_SIZE / 4];
#endif

void __fastcall CollapseStripFork(int *pStrip);
void __fastcall SetForkBranchLatched(int *pStrip, BYTE bSet);
#ifdef RR_RENDERREC_H
BYTE __fastcall AdvanceTileStrip(int *pStrip, int nStep);
void __fastcall SeekTileStrip(int *pStrip, int nPosition);
// Without the next two, GAMETICK.C's ProcessGameFrame and ProcessGameTick move.
BYTE __fastcall IsForwardStrip(int *pStrip);
BYTE __fastcall BuildForkStripSnapshot(DWORD *pNode, int nDirection);
BYTE __fastcall WalkTileTrackTree(DWORD *pNode);
// Without GetShoulderData, GAMETICK.C's ProcessGameFrame and ProcessGameTick move.
void __fastcall GetShoulderData(int *pState, int *pWidths, int *pHeights, BYTE *pEdgeSprite);
#else
#include "RENDERREC.H"
BYTE __fastcall AdvanceTileStrip(int *, int);
void __fastcall SeekTileStrip(int *, int);
BYTE __fastcall IsForwardStrip(int *);
BYTE __fastcall WalkTileTrackTree(DWORD *);
void __fastcall GetShoulderData(int *, int *, int *, BYTE *);
#endif
int __fastcall ProcessTileType(int *pState, struct RoadTile *pTile);
#endif

#endif
