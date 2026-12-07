#ifndef RR_TILEBUILD_H
#define RR_TILEBUILD_H

#include "TILECORE.H"
#include "TILEFORK.H"
#include "TILEGEOM.H"

// TILE_RING_STRIDE, TILE_RECORD_SIZE and the TILE_LANE_* offsets are not read; they stay on purpose, since each
// enum constant counts a declaration.
enum {
    TILE_RING_COUNT = 128, TILE_RING_STRIDE = 0x2f8,
    TILE_RECORD_SIZE = 0x164, TILE_LANE_FIRST = 0x30, TILE_LANE_SECOND = 0x194,
    TILE_HAZARD_SPAWN = 0x80000000UL, TILE_HAZARD_BOX_LIMIT = 2
};

extern struct RingSegment *g_pSegmentTable[TILE_RING_COUNT];
extern struct RingSegment g_aRingSegments[TILE_RING_COUNT];
extern BYTE g_bTrackWalkCompleted, g_bTileRenderingInitialized, g_bTileRenderingReady;
extern int g_nFinishLinePosition, g_nTrackScrollBase, g_nTrackPosition, g_nRenderFarClip;
extern ObjList *g_pTilePool;
extern struct TileNode *g_pTileTreeRoot;
// With RR_TRACK_RECORDS the tile, the strip, its channels and the hazard state are typed.
#ifdef RR_TRACK_RECORDS
void __fastcall SpawnHazardActor(int nKind, int nSprite, int nLane, int nOffset, struct RoadTile *pTile);
void __fastcall PlaceTileHazards(struct HazardState *pState, struct RoadTile *pTile);
void __fastcall SetupTileRendering(struct RoadTile *pTile, struct StripChannel *pState, char bForward);
// TILESTATE.C calls it before its definition; this declaration also keeps
// AdvanceStripChannel and PlaceTileHazards on their compiled bodies.
void __fastcall UpdateTrackSegment(DWORD dwPosition, struct TileStrip *pStrip);
void __fastcall InitializeTileRendering(struct TileNode *pCourseTree, int nBase);
#else
// Without the next three, GAMETICK.C's ProcessGameFrame, ProcessGameTick and SumMemoryRange move.
void __fastcall SpawnHazardActor(int nKind, int nSprite, int nLane, int nOffset, struct RoadTile *pTile);
void __fastcall PlaceTileHazards(int *pState, BYTE *pTile);
void __fastcall SetupTileRendering(BYTE *pTile, int *pState, char bForward);
void __fastcall UpdateTrackSegment(DWORD dwPosition, int *pStrip);
void __fastcall InitializeTileRendering(DWORD *pCourseTree, int nBase);
#endif

#endif
