#ifndef RR_TILEGEOM_H
#define RR_TILEGEOM_H

#include <windows.h>

// TILE_EVENT_CENTER is not read; it stays on purpose: without it, SetupTileRendering, InitializeTileRendering
// and five other functions move.
enum {
    TILE_SHAPE_RBLD = 0, TILE_SHAPE_RMTN_RDWD = 1,
    TILE_SHAPE_TUNNEL = 3, TILE_SHAPE_RHIL = 4,
    TILE_EVENT_START = 0x08, TILE_EVENT_BEFORE_END = 0x10,
    TILE_EVENT_INTERIOR = 0x20, TILE_EVENT_CENTER = 0x22,
    TILE_EVENT_TUNNEL = 0x40
};

extern BYTE g_abArcTanTable[257];
int __fastcall ComputeArcTanAngle(int nValue);
// With RR_TRACK_RECORDS the channel states are typed.
#ifdef RR_TRACK_RECORDS
int __fastcall GetPathElevation(struct PathState *pState);
#else
int __fastcall GetPathElevation(int *pState);
#endif
#ifdef RR_RENDERREC_H
void __fastcall SetSceneryAndHazardHeights(struct RoadTile *pTile);
#ifdef RR_TRACK_RECORDS
void __fastcall PlaceTileScenery(struct SceneryState *pState, struct RoadTile *pTile);
void TileResidencyStub(void);
DWORD __fastcall GetEventFlags(struct EventState *pState);
void __fastcall GetEventData(struct EventState *pState, BYTE *pType, BYTE *pParam0, BYTE *pParam1, BYTE *pParam2);
#else
// Without these declarations, functions move in FIXMATH.C, GAMETICK.C and OBJQUERY.C.
void __fastcall PlaceTileScenery(int *pState, struct RoadTile *pTile);
void TileResidencyStub(void);
DWORD __fastcall GetEventFlags(int *pState);
void __fastcall GetEventData(int *pState, BYTE *pType, BYTE *pParam0, BYTE *pParam1, BYTE *pParam2);
#endif
void SegmentUpdateStub(void);
// Without CopyTileState, SetupTileRendering, InitializeTileRendering and eight
// other functions move.
void __fastcall CopyTileState(struct RoadTile *pCurrent, struct RoadTile *pNext);
void __fastcall UpdateTileRenderState(struct RoadTile *pTile);
#else
#include "RENDERREC.H"
void __fastcall PlaceTileScenery(int *, struct RoadTile *);
void TileResidencyStub(void);
DWORD __fastcall GetEventFlags(int *);
void __fastcall GetEventData(int *, BYTE *, BYTE *, BYTE *, BYTE *);
void SegmentUpdateStub(void);
void __fastcall CopyTileState(struct RoadTile *, struct RoadTile *);
#endif
// ReconcileForkProfiles @ 0x00454890 -- __fastcall(ECX = ring segment); the existing EDX argument is unused.
void __fastcall ReconcileForkProfiles(struct RingSegment *pSegment, DWORD);
BYTE __fastcall InterpolateTrackPoint(int *pStart, int *pEnd, int *pOtherStart, int *pOtherEnd, int *pOut);

#endif
