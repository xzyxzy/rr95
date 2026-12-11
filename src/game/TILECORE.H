#ifndef RR_TILECORE_H
#define RR_TILECORE_H

#include "OBJPOOL.H"
#include "DISPLIST.H"

#pragma pack(push, 1)
// A node of one of the two rejoin edges, which bound the stretch of road where a hidden racer is put
// back on it (UpdateRacerMovement): edge 0 trails, edge 1 leads, and an edge has one node for each
// branch it stands on. The node keeps its ring tile in its road node's TILE_NODE_REJOIN_EDGE slot.
typedef struct RejoinEdgeNode {
    ObjNode link;           // 0x00
    int nEdge;              // 0x0c
    int nPosition;          // 0x10
    struct RoadTile *pTile; // 0x14
} RejoinEdgeNode;
// One RHZD record, a pair of TRACKREC.H's HazardChunk.adwRecord.
typedef struct TileHazardRecord {
    DWORD dwPacked;         // 0x00, type, activation and position bits
    DWORD dwData;           // 0x04, level filter and payload
} TileHazardRecord;
#pragma pack(pop)
#if defined(_WIN64)
STATIC_ASSERT(sizeof(RejoinEdgeNode) == 0x28, RejoinEdgeNodeSize);
#else
STATIC_ASSERT(sizeof(RejoinEdgeNode) == 0x18, RejoinEdgeNodeSize);
#endif
STATIC_ASSERT(sizeof(TileHazardRecord) == 8, TileHazardRecordSize);

enum {
    TILE_FINISH_DISTANCE_SET = 0x20,
    TILE_BRANCH_FIRST = 0x40,
    TILE_BRANCH_SECOND = 0x80,
    TILE_BRANCH_BOTH = 0xc0,
    TILE_ON_FIRST_BRANCH = 0x01,
    TILE_ON_SECOND_BRANCH = 0x02,
    // RingSegment.nForkEvent's FORK_EVENT_* values (TILEFORK.H), for TILESTATE.C's rejoin-edge and ring code.
    TILE_BEFORE_MERGE = 4,
    TILE_AFTER_SPLIT = 2,
    TILE_BEFORE_SPLIT = 3,
    TILE_AFTER_MERGE = 1,
    TILE_DEFAULT_LANE_FLAGS = 0x07,
    TILE_HAZARD_POSITION_MASK = 0x7fff0000,
    TILE_HAZARD_DISABLED = 0x3f00,
    TILE_EVENT_FINISH = 6
};

extern ObjList *g_apRejoinEdges[2];
extern ObjList *g_pRejoinEdgeNodePool;
#ifdef RR_TRACKREC_H
extern struct TileNode *g_pFinishWalkOrigin;
#else
#if defined(_WIN64)
extern struct TileNode *g_pFinishWalkOrigin;
#else
extern DWORD *g_pFinishWalkOrigin;
#endif
#endif
extern BYTE g_abLocalPlayer[32];

#ifdef RR_RENDERREC_H
// Without any one of them, TILESTATE.C's AdvanceStripChannel and CopyForkGrades
// move.
void __fastcall LinkListNodeAfter(ObjNode *pAt, ObjNode *pNode);
void __fastcall PrependListNode(ObjList *pList, ObjNode *pNode);
RejoinEdgeNode *__fastcall AllocateRejoinEdgeNode(struct RoadTile *pTile, DWORD dwPosition, int nEdge);
void __fastcall FreeRejoinEdgeNode(RejoinEdgeNode *pNode);
void __fastcall AdvanceRejoinEdgeNode(RejoinEdgeNode *pNode, int nDistance);
void __fastcall AdvanceRejoinEdge(int nEdge, int nDistance);
#else
#include "RENDERREC.H"
// Without LinkListNodeAfter, AdvanceRejoinEdgeNode and InitializeTileRendering move.
// LinkListNodeAfter @ 0x00438a40 -- __fastcall(ECX = anchor, EDX = node).
void __fastcall LinkListNodeAfter(ObjNode *, ObjNode *);
// PrependListNode @ 0x00438a50 -- __fastcall(ECX = list, EDX = node).
void __fastcall PrependListNode(ObjList *, ObjNode *);
void InitializeRejoinEdges(void);
// AllocateRejoinEdgeNode @ 0x00450d30 -- __fastcall(ECX = tile, EDX = position), edge on stack; node in EAX.
RejoinEdgeNode *__fastcall AllocateRejoinEdgeNode(struct RoadTile *, DWORD, int);
// FreeRejoinEdgeNode @ 0x00450db0 -- __fastcall(ECX = edge node).
void __fastcall FreeRejoinEdgeNode(RejoinEdgeNode *);
// AdvanceRejoinEdgeNode @ 0x00450dc0 -- __fastcall(ECX = edge node, EDX = signed distance).
void __fastcall AdvanceRejoinEdgeNode(RejoinEdgeNode *, int);
// AdvanceRejoinEdge @ 0x00450f90 -- __fastcall(ECX = edge, EDX = distance).
void __fastcall AdvanceRejoinEdge(int, int);
#endif
// With RR_TRACK_RECORDS the course chunks and the course tree nodes are typed; TILESTREAM.H
// brings their records.
#ifdef RR_TRACK_RECORDS
#include "TILESTREAM.H"
void __fastcall RandomizeHazardRecords(struct HazardChunk *pChunk);
void __fastcall SortHazardRecords(struct HazardChunk *pChunk);
void __fastcall PrepareHazardRecords(struct HazardChunk *pChunk);
int __fastcall FindFinishTile(struct EventChunk *pChunk);
void __fastcall CopyForkGrades(struct TileNode *pNode);
int __fastcall CalculateSegmentFinishDistances(struct TileNode *pNode, int nDistance);
void __fastcall MarkTileNode(struct TileNode *pNode, struct TileNode *pFork, int nBranch);
#else
void __fastcall RandomizeHazardRecords(DWORD *pChunk);
void __fastcall SortHazardRecords(DWORD *pChunk);
void __fastcall PrepareHazardRecords(DWORD *pChunk);
int __fastcall FindFinishTile(DWORD *pChunk);
void __fastcall CopyForkGrades(DWORD *pNode);
int __fastcall CalculateSegmentFinishDistances(DWORD *pNode, int nDistance);
void __fastcall MarkTileNode(DWORD *pNode, DWORD *pFork, int nBranch);
#endif
void __fastcall ResetTileRendering(struct RoadTile *pTile);
void __fastcall ResetRingSegment(struct RingSegment *pSegment);

#endif
