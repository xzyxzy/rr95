#ifndef RR_TILESTREAM_H
#define RR_TILESTREAM_H

#include <windows.h>

// STRIP_DATA_SIZE is not read; it stays on purpose: without it, AdvanceLaneState, GetEventFlags and six
// other functions move.
enum {
    STRIP_TAG_RBLD = 0x52424c44,
    STRIP_TAG_RDWD = 0x52445744,
    STRIP_TAG_RHIL = 0x5248494c,
    STRIP_TAG_RMTN = 0x524d544e,
    STRIP_BUFFER_SIZE = 0x410,
    STRIP_CHANNEL_SIZE = 0x1f4,
    STRIP_DATA_SIZE = 0x104
};

DWORD *__fastcall PoolAlloc(unsigned int nBytes);
int GetRandomInt(void);

#ifdef RR_TRACK_RECORDS
// The units that read the course chunks or the strip states field by field define RR_TRACK_RECORDS;
// the other units keep the untyped ones: with TRACKREC.H, BIKEMOVE.C and GAMETICK.C compile differently.
#include "TRACKREC.H"
// InitHillState @ 0x00450fc0 -- __fastcall(ECX = terrain state, EDX = hill chunk), position on stack.
void __fastcall InitHillState(struct TileTypeState *, struct HillChunk *, int);
// InitTileTypeState @ 0x004510c0 -- __fastcall(ECX = terrain state, EDX = terrain chunk), position on stack.
void __fastcall InitTileTypeState(struct TileTypeState *, struct TileTypeChunk *, int);
// CreateTileTypeState @ 0x004511f0 -- __fastcall(ECX = state or null, EDX = terrain chunk), state in EAX.
struct TileTypeState *__fastcall CreateTileTypeState(struct TileTypeState *, struct TileTypeChunk *);
// InitPathState @ 0x00451970 -- __fastcall(ECX = path state, EDX = path chunk), start flag on stack.
void __fastcall InitPathState(struct PathState *, struct PathChunk *, BYTE);
// CreatePathState @ 0x004519b0 -- __fastcall(ECX = state or null, EDX = path chunk), state in EAX.
struct PathState *__fastcall CreatePathState(struct PathState *, struct PathChunk *);
// ParseSceneryRun @ 0x00451a90 -- __fastcall(ECX = scenery state, EDX = run index).
void __fastcall ParseSceneryRun(struct SceneryState *, int);
// InitSceneryState @ 0x00451b60 -- __fastcall(ECX = scenery state, EDX = scenery chunk), start flag on stack.
void __fastcall InitSceneryState(struct SceneryState *, struct SceneryChunk *, BYTE);
// CreateSceneryState @ 0x00451bf0 -- __fastcall(ECX = state or null, EDX = scenery chunk), state in EAX.
struct SceneryState *__fastcall CreateSceneryState(struct SceneryState *, struct SceneryChunk *);
// InitHazardState @ 0x00452060 -- __fastcall(ECX = hazard state, EDX = hazard chunk), length and start flag on stack.
void __fastcall InitHazardState(struct HazardState *, struct HazardChunk *, int, BYTE);
// CreateHazardState @ 0x004520a0 -- __fastcall(ECX = state or null, EDX = hazard chunk), state in EAX.
struct HazardState *__fastcall CreateHazardState(struct HazardState *, struct HazardChunk *);
// InitResidencyState @ 0x004522a0 -- __fastcall(ECX = residency state, EDX = residency chunk), position on stack.
void __fastcall InitResidencyState(struct ResidencyState *, struct ResidencyChunk *, int);
// CreateResidencyState @ 0x004522d0 -- __fastcall(ECX = state or null, EDX = residency chunk), forward flag on stack; state in EAX.
struct ResidencyState *__fastcall CreateResidencyState(struct ResidencyState *, struct ResidencyChunk *, BYTE);
// InitEventState @ 0x00452610 -- __fastcall(ECX = event state, EDX = event chunk), start flag on stack.
void __fastcall InitEventState(struct EventState *, struct EventChunk *, BYTE bStart);
struct EventState *__fastcall CreateEventState(struct EventState *pState, struct EventChunk *pChunk);
void __fastcall InitLaneState(struct LaneState *pState, struct LaneChunk *pChunk, BYTE bStart);
struct LaneState *__fastcall CreateLaneState(struct LaneState *pState, struct LaneChunk *pChunk);
void __fastcall InitShoulderState(struct ShoulderState *pState, struct ShoulderChunk *pChunk, BYTE bStart);
struct ShoulderState *__fastcall CreateShoulderState(struct ShoulderState *pState, struct ShoulderChunk *pChunk);
void __fastcall BindChannelNode(struct StripChannel *pState, struct TileNode *pNode, BYTE bStart);
void __fastcall InitStripChannel(struct StripChannel *pState, struct TileNode *pNode, int nChannel, BYTE bForward);
struct TileStrip *__fastcall CreateStrip(struct TileStrip *pStrip, struct TileNode *pNode, BYTE bForward);

void __fastcall AdvancePathState(struct PathState *pState, int nStep);
void __fastcall GetPathCurveAndGrade(struct PathState *pState, int *pCurve, int *pGrade);
void __fastcall AdvanceSceneryState(struct SceneryState *pState, int nStep);
void __fastcall AdvanceHazardState(struct HazardState *pState, int nStep);
void __fastcall AdvanceEventState(struct EventState *pState, int nStep);
void __fastcall GetLaneCounts(struct LaneState *pState, int *pLeft, int *pRight);
void __fastcall AdvanceLaneState(struct LaneState *pState, int nStep);
void __fastcall AdvanceShoulderState(struct ShoulderState *pState, int nStep);
void __fastcall ProcessResidencyTriggers(struct ResidencyState *pState, BYTE bAdvancing);
void __fastcall AdvanceResidencyState(struct ResidencyState *pState, int nStep);
void __fastcall AdvanceMountainState(struct TileTypeState *pState, int nStep);
void __fastcall RandomizeHillBands(struct TileTypeState *pState, int nTile, int nStep);
void __fastcall AdvanceHillState(struct TileTypeState *pState, int nStep);
void __fastcall AdvanceTileTypeState(struct TileTypeState *pState, int nStep);
int __fastcall AdvanceStripChannel(struct StripChannel *pState, int nStep);
#else
void __fastcall InitHillState(int *pState, BYTE *pChunk, int nPosition);
void __fastcall InitTileTypeState(int *pState, BYTE *pChunk, int nPosition);
int *__fastcall CreateTileTypeState(int *pState, BYTE *pChunk);
void __fastcall InitPathState(int *pState, BYTE *pChunk, BYTE bStart);
int *__fastcall CreatePathState(int *pState, BYTE *pChunk);
void __fastcall ParseSceneryRun(int *pState, int nIndex);
void __fastcall InitSceneryState(int *pState, BYTE *pChunk, BYTE bStart);
int *__fastcall CreateSceneryState(int *pState, BYTE *pChunk);
void __fastcall InitHazardState(int *pState, BYTE *pChunk, int nLength, BYTE bStart);
int *__fastcall CreateHazardState(int *pState, BYTE *pChunk);
void __fastcall InitResidencyState(int *pState, BYTE *pChunk, int nPosition);
int *__fastcall CreateResidencyState(int *pState, BYTE *pChunk, BYTE bForward);
void __fastcall InitEventState(int *pState, BYTE *pChunk, BYTE bStart);
int *__fastcall CreateEventState(int *pState, BYTE *pChunk);
void __fastcall InitLaneState(int *pState, BYTE *pChunk, BYTE bStart);
int *__fastcall CreateLaneState(int *pState, BYTE *pChunk);
void __fastcall InitShoulderState(int *pState, BYTE *pChunk, BYTE bStart);
int *__fastcall CreateShoulderState(int *pState, BYTE *pChunk);
void __fastcall BindChannelNode(int *pState, DWORD *pNode, BYTE bStart);
void __fastcall InitStripChannel(int *pState, DWORD *pNode, int nChannel, BYTE bForward);
int *__fastcall CreateStrip(int *pStrip, DWORD *pNode, BYTE bForward);

void __fastcall AdvancePathState(int *pState, int nStep);
void __fastcall GetPathCurveAndGrade(int *pState, int *pCurve, int *pGrade);
void __fastcall AdvanceSceneryState(int *pState, int nStep);
void __fastcall AdvanceHazardState(int *pState, int nStep);
void __fastcall AdvanceEventState(int *pState, int nStep);
void __fastcall GetLaneCounts(int *pState, int *pLeft, int *pRight);
void __fastcall AdvanceLaneState(int *pState, int nStep);
void __fastcall AdvanceShoulderState(int *pState, int nStep);
void __fastcall ProcessResidencyTriggers(int *pState, BYTE bAdvancing);
void __fastcall AdvanceResidencyState(int *pState, int nStep);
// Without the next three, functions move in BIKEMOVE.C, GAMETICK.C, POOL.C and ROADSIDESPRITE.C.
void __fastcall AdvanceMountainState(int *pState, int nStep);
void __fastcall RandomizeHillBands(int *pState, int nTile, int nStep);
void __fastcall AdvanceHillState(int *pState, int nStep);
void __fastcall AdvanceTileTypeState(int *pState, int nStep);
int __fastcall AdvanceStripChannel(int *pState, int nStep);
#endif

#endif
