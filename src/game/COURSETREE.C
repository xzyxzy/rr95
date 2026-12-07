// COURSETREE.C -- the NOD course graph: node relocation, segment stamping and fork lane counts.
#define RR_DISPLAY_RECORDS
#include <string.h>
#include "DISPLIST.H"
#include "TRACKREC.H"

extern int g_nSegmentNodeVisits;
extern int g_nLastCourseSegmentIndex;

// With its parameter unnamed, RelocateCourseTreeNode, RelocatePointers and GetSegmentEndLaneCounts move.
DWORD *__fastcall PoolAlloc(unsigned int nBytes);

struct RoadTile;

// Without either size check or the enum, this file's functions move.
STATIC_ASSERT(sizeof(struct ShoulderChunk) == 0x34, ShoulderChunkSize);
STATIC_ASSERT(sizeof(struct ResidencyRecord) == 0xc, ResidencyRecordSize);

enum { SEGMENT_RHIL_TAG = 0x5248494c };

// RelocateCourseTreeNode @ 0x00447b80 -- __fastcall(ECX = NOD base, EDX = node offset).
// Mark before descending: shared children and cycles must be relocated only once.
// FUNCTION: ROADRASH 0x00447b80
struct TileNode *__fastcall RelocateCourseTreeNode(BYTE *pBase, DWORD dwOffset)
{
    struct TileNode *pNode = (struct TileNode *)(pBase + dwOffset);

    if (!(pNode->dwFlags & COURSE_NODE_RELOCATED)) {
        pNode->dwFlags |= COURSE_NODE_RELOCATED;
        switch (pNode->nType) {
        case COURSE_NODE_SEGMENT:
            pNode->apLink[0] = RelocateCourseTreeNode(pBase, (DWORD)pNode->apLink[0]);
            pNode->apLink[1] = RelocateCourseTreeNode(pBase, (DWORD)pNode->apLink[1]);
            TILE_NODE_REJOIN_EDGE(pNode, 0) = 0;
            TILE_NODE_REJOIN_EDGE(pNode, 1) = 0;
            return pNode;
        case COURSE_NODE_SPLIT:
        case COURSE_NODE_MERGE:
            pNode->pTrunk = RelocateCourseTreeNode(pBase, (DWORD)pNode->pTrunk);
            pNode->apLink[0] = RelocateCourseTreeNode(pBase, (DWORD)pNode->apLink[0]);
            pNode->apLink[1] = RelocateCourseTreeNode(pBase, (DWORD)pNode->apLink[1]);
            pNode->pSnapshot = 0;
            break;
        case COURSE_NODE_TYPE3:
        case COURSE_NODE_TYPE4:
            break;
        }
    }
    return pNode;
}

// NormalizeSegmentStreams @ 0x00447c20 -- __fastcall(ECX = type-0 node).
// Stamps its length into the lane, shoulder and event streams, grows a single shoulder record and drops
// the events of types -1 to 2 (0 to 2 are light sets) whose nEnd - nStart is under 3.
// FUNCTION: ROADRASH 0x00447c20
void __fastcall NormalizeSegmentStreams(struct TileNode *pNode)
{
    struct CourseSegment *pSegment;
    struct LaneChunk *pLanes;
    struct EventChunk *pEvents;
    struct ShoulderChunk *pRecords;
    struct ShoulderChunk *pNew;
    int nLastLane;
    struct HillChunk *pHill;
    struct EventRecord *pEvent;
    DWORD i;
    int j;
    int nType;
    DWORD nLast;
    DWORD nHillLast;

    g_nLastCourseSegmentIndex = pNode->pSegment->nId - 1;
    g_nSegmentNodeVisits++;
    pSegment = pNode->pSegment;
    pLanes = pSegment->pLanes;
    pEvents = pSegment->pEvents;
    nLastLane = pLanes->nCount - 1;
    if (pLanes->aRecords[nLastLane].nEnd != pNode->nLength) {
        pLanes->aRecords[nLastLane].nEnd = pNode->nLength;
        pLanes->aRecords[nLastLane].nStart = pNode->nLength;
    }
    pRecords = pSegment->pShoulders;
    nLast = pRecords->nCount - 1;
    if (nLast < 1) {
        pNew = (struct ShoulderChunk *)PoolAlloc(sizeof(struct ShoulderChunk) + sizeof(struct ShoulderRecord));
        if (pNew) {
            memcpy(pNew, pRecords, sizeof(struct ShoulderChunk));
            pNew->nCount = 2;
            memcpy(&pNew->aRecords[1], pNew->aRecords, sizeof(struct ShoulderRecord));
            pNew->aRecords[1].nStart = pNode->nLength;
            pNew->aRecords[1].nEnd = pNode->nLength;
            pSegment->pShoulders = pNew;
        }
    } else {
        if (pRecords->aRecords[nLast].nEnd != pNode->nLength) {
            pRecords->aRecords[nLast].nEnd = pNode->nLength;
            pRecords->aRecords[nLast].nStart = pNode->nLength;
        }
        if (pRecords->aRecords[nLast].abEndHeight[0] != pRecords->aRecords[nLast].abStartHeight[0] ||
            pRecords->aRecords[nLast].abStartHeight[1] != pRecords->aRecords[nLast].abEndHeight[1]) {
            pRecords->aRecords[nLast].abEndHeight[0] = pRecords->aRecords[nLast].abStartHeight[0];
            pRecords->aRecords[nLast].abEndHeight[1] = pRecords->aRecords[nLast].abStartHeight[1];
        }
    }
    pHill = pSegment->pTileType;
    if (pHill->dwTag == SEGMENT_RHIL_TAG) {
        nHillLast = pHill->nCount - 1;
        if (nHillLast && (pHill->aRecords[nHillLast - 1].nEnd == pNode->nLength ||
                          !pHill->aRecords[nHillLast].nEnd)) {
            pHill->nCount = nHillLast;
        }
    }
    if (pEvents) {
        if (pEvents->nLength != pNode->nLength) {
            pEvents->nLength = pNode->nLength;
        }
        pEvent = pEvents->aRecords;
        for (i = 0; i < (DWORD)pEvents->nCount; i++, pEvent++) {
            if (pEvent->nEnd - pEvent->nStart - 2 < 1) {
                nType = (signed char)pEvent->bType + 1;
                if (nType >= 0 && nType <= 3) {
                    // Retail indexes from the already-advanced cursor, not the table base.
                    for (j = i; j < pEvents->nCount - 1; j++) {
                        pEvent[j] = pEvent[j + 1];
                    }
                    pEvents->nCount--;
                }
            }
        }
    }
}

STATIC_ASSERT(sizeof(struct HillRecord) == 0x4c, HillRecordSize);

// BindCourseTreeSegments @ 0x00447db0 -- __fastcall(ECX = node, EDX = relocated SGS).
// Segment indices become pointers; fork lane counts are reconciled after their children.
// FUNCTION: ROADRASH 0x00447db0
void __fastcall BindCourseTreeSegments(struct TileNode *pNode, struct SegmentChunk *pSegments)
{
    if (!(pNode->dwFlags & COURSE_NODE_VISITED)) {
        pNode->dwFlags |= COURSE_NODE_VISITED;
        switch (pNode->nType) {
        case COURSE_NODE_SEGMENT:
            pNode->pSegment = pSegments->pRecords + (int)pNode->pSegment;
            NormalizeSegmentStreams(pNode);
            BindCourseTreeSegments(pNode->apLink[0], pSegments);
            BindCourseTreeSegments(pNode->apLink[1], pSegments);
            break;
        case COURSE_NODE_SPLIT:
        case COURSE_NODE_MERGE:
            BindCourseTreeSegments(pNode->pTrunk, pSegments);
            BindCourseTreeSegments(pNode->apLink[0], pSegments);
            BindCourseTreeSegments(pNode->apLink[1], pSegments);
            ReconcileForkLaneCounts(pNode);
            break;
        case COURSE_NODE_TYPE3:
        case COURSE_NODE_TYPE4:
            break;
        }
    }
}

// RelocatePointers @ 0x00447e50 -- __fastcall(ECX = SGS chunk base).
// The 0x34-byte records hold three pointers before the MAF scan and nine after it.
// FUNCTION: ROADRASH 0x00447e50
void __fastcall RelocatePointers(struct SegmentChunk *pSegments)
{
    DWORD dwScratchSize = 0;
    DWORD aBankSizes[4] = { 0, 0, 0, 0 };
    int i;
    struct CourseSegment *pRecord = pSegments->aRecords;
    int j;
    DWORD *pField;
    int nTail;
    DWORD *pTail;
    DWORD dwOffset;

    pSegments->pRecords = pRecord;
    i = 0;
    if (pSegments->nCount > 0) {
        do {
            pField = (DWORD *)&pRecord->pPath;
            j = 3;
            do {
                if (*pField) *pField += (DWORD)pSegments;
                pField++;
            } while (--j);
            ScanResidencyBankSizes(pRecord->pResidency, aBankSizes, &dwScratchSize);
            pTail = (DWORD *)&pRecord->pTileType;
            nTail = 9;
            do {
                dwOffset = *pTail;
                if (dwOffset) *pTail = dwOffset + (DWORD)pSegments;
                pTail++;
            } while (--nTail);
            pRecord->nId = ++i;
            pRecord->nLength = ((struct PathChunk *)pRecord->pPath)->nCount;
            pRecord++;
        } while (i < pSegments->nCount);
    }
    StoreMafStreamSizes(aBankSizes, dwScratchSize);
}

// SetSegmentLaneCounts @ 0x00447ef0 -- __fastcall(ECX = node, DL = left lane count), stack = right lane count.
// Every 0x14-byte LaneRecord gets both counts at its start and end, with zero steps.
// FUNCTION: ROADRASH 0x00447ef0
void __fastcall SetSegmentLaneCounts(struct TileNode *pNode, BYTE bLeft, BYTE bRight)
{
    struct LaneChunk *pLanes = pNode->pSegment->pLanes;
    struct LaneRecord *pRecord;
    DWORD i;

    if (pLanes) {
        pRecord = pLanes->aRecords;
        for (i = 0; i < (DWORD)pLanes->nCount; i++, pRecord++) {
            pRecord->abStart[0] = bLeft;
            pRecord->abStart[1] = bRight;
            pRecord->abEnd[0] = bLeft;
            pRecord->abEnd[1] = bRight;
            pRecord->anStep[0] = 0;
            pRecord->anStep[1] = 0;
        }
    }
}

// GetSegmentEndLaneCounts @ 0x00447f30 -- __fastcall(ECX = node, DL = start flag), stack = left, right outputs.
// The first LaneRecord's start lane counts or the last one's end counts; AL is 0 without an RLAN chunk.
// FUNCTION: ROADRASH 0x00447f30
BYTE __fastcall GetSegmentEndLaneCounts(struct TileNode *pNode, BYTE bStart, DWORD *pLeft, DWORD *pRight)
{
    struct LaneChunk *pLanes = pNode->pSegment->pLanes;
    int nLast;

    if (!pLanes) return 0;
    if (bStart) {
        *pLeft = pLanes->aRecords[0].abStart[0];
        *pRight = pLanes->aRecords[0].abStart[1];
        return 1;
    }
    nLast = pLanes->nCount - 1;
    *pLeft = pLanes->aRecords[nLast].abEnd[0];
    *pRight = pLanes->aRecords[nLast].abEnd[1];
    return 1;
}

// ReconcileForkLaneCounts @ 0x00447f90 -- __fastcall(ECX = fork node).
// Swaps the two branches' lane counts when the right branch has no right lanes or the left branch no left lanes.
// FUNCTION: ROADRASH 0x00447f90
void __fastcall ReconcileForkLaneCounts(struct TileNode *pNode)
{
    DWORD dwRightRight, dwLeftLeft, dwRightLeft, dwLeftRight;
    DWORD dwTrunkLeft, dwTrunkRight;
    struct TileNode *pRight = pNode->apLink[1];
    struct TileNode *pLeft = pNode->apLink[0];
    BYTE bStart = pNode->nType == COURSE_NODE_SPLIT;

    if (GetSegmentEndLaneCounts(pNode->pTrunk, bStart, &dwTrunkLeft, &dwTrunkRight)) {
        bStart = !bStart;
        if (GetSegmentEndLaneCounts(pLeft, bStart, &dwLeftLeft, &dwLeftRight) &&
            GetSegmentEndLaneCounts(pRight, bStart, &dwRightLeft, &dwRightRight) &&
            (!dwRightRight || !dwLeftLeft)) {
            SetSegmentLaneCounts(pLeft, (BYTE)dwRightLeft, (BYTE)dwRightRight);
            SetSegmentLaneCounts(pRight, (BYTE)dwLeftLeft, (BYTE)dwLeftRight);
        }
    }
}

// FinalizeCourseTree @ 0x00448030 -- __cdecl(), called by LoadCourseData.
// FUNCTION: ROADRASH 0x00448030
struct TileNode *FinalizeCourseTree(void)
{
    g_pCourseNodChunk->pRoot = RelocateCourseTreeNode((BYTE *)g_pCourseNodChunk, (DWORD)g_pCourseNodChunk->pRoot);
    RelocatePointers(g_pCourseSgsChunk);
    g_nSegmentNodeVisits = 0;
    BindCourseTreeSegments(g_pCourseNodChunk->pRoot, g_pCourseSgsChunk);
    return g_pCourseNodChunk->pRoot;
}

// Native course/cache allocation @ 0x00475330..0x0047535f, immediately before
// the terminator nodes below. FinalizeCourseTree reads the SGS/NOD slots; the
// asset-table loader publishes them and InitializeMafStreams @ 0x0044a4d0 writes
// the separate config slot. Preserve the unknown zero ranges without assigning
// them field meanings or claiming that the exported loader destinations are private.
// GLOBAL: ROADRASH 0x00475330
struct SegmentChunk *g_pCourseSgsChunk = 0;
// GLOBAL: ROADRASH 0x00475334
struct NodChunk *g_pCourseNodChunk = 0;
// Unreferenced zero word between the course chunk pointers and the stream config.
// GLOBAL: ROADRASH 0x00475338
int DAT_00475338 = 0;
// GLOBAL: ROADRASH 0x0047533c
struct ResidencyChunk *g_pMafStreamConfig = 0;
// Retail keeps these 32 unreferenced zero bytes after the stream config.
// GLOBAL: ROADRASH 0x00475340
char DAT_00475340[32] = {0};

// The tree builders. EA's anniversary image keeps these ten procedures among this file's, at
// 0x0045ebf0..0x0045f3b9. Its incremental link prunes nothing; retail's reference pass drops them all and
// keeps only the two terminator nodes below, the 16 bytes at 0x00475360 that nothing in retail refers to.
// Nothing in either image calls the two builders. The procedure addresses below belong to the anniversary
// image; see tools/filecheck/coursetree/README.md for verification and limits.
enum { SEGMENT_RPTH_TAG = 0x52505448 };

// A terminator node: a TileNode's first two fields and nothing more.
// The eight-byte type and the two names below are also recorded in retail Ghidra.
// This is a secondary-supported inference: retail has no xrefs to these bytes,
// and its image cannot distinguish two objects from one two-entry array.
struct CourseTerminatorNode {
    int nType;      /* 0x000 */
    DWORD dwFlags;  /* 0x004 */
};

// GLOBAL: ROADRASH 0x00475360
struct CourseTerminatorNode g_BranchStartNode = { COURSE_NODE_TYPE3, 0 };
// GLOBAL: ROADRASH 0x00475368
struct CourseTerminatorNode g_BranchEndNode = { COURSE_NODE_TYPE4, 0 };

struct TileNode *__fastcall NewForkNode(int nType);
struct TileNode *__fastcall NewSegmentNode(struct CourseSegment *pSegment);
void __fastcall SetSegmentEndCurve(struct TileNode *pNode, int nTiles, signed char bCurve);
void __fastcall SetSegmentCurve(struct TileNode *pNode, int nUnused, signed char bCurve);
struct CourseSegment *__fastcall CloneCourseSegment(struct CourseSegment *pSource);

// InsertCourseSplit @ 0x0045ebf0 (anniversary) -- __fastcall(ECX = road node).
// Walks forward from the node. A terminator ahead first gets a copy of the node's road appended; a road
// ahead ends the walk with a split between the two, whose new branch is a copy of the node's road that
// runs into an end terminator.
void __fastcall InsertCourseSplit(struct TileNode *pNode)
{
    struct TileNode *pFork;
    struct TileNode *pBranch;
    struct TileNode *pNext;
    struct CourseSegment *pSegment;

    for (;;) {
        switch (pNode->apLink[0]->nType) {
        case COURSE_NODE_SEGMENT:
            pFork = NewForkNode(COURSE_NODE_SPLIT);
            if (!pFork) return;
            pSegment = CloneCourseSegment(pNode->pSegment);
            if (!pSegment) return;
            pBranch = NewSegmentNode(pSegment);
            if (!pBranch) return;
            pBranch->apLink[0] = (struct TileNode *)&g_BranchEndNode;
            pNext = pNode->apLink[0];
            pNode->apLink[0] = pFork;
            pNext->apLink[1] = pFork;
            pBranch->apLink[1] = pFork;
            pFork->pTrunk = pNode;
            pFork->apLink[1] = pNext;
            pFork->apLink[0] = pBranch;
            SetSegmentCurve(pFork->apLink[1], 1, 1);
            SetSegmentCurve(pFork->apLink[0], 1, -1);
            SetSegmentLaneCounts(pFork->apLink[0], 1, 0);
            SetSegmentLaneCounts(pFork->apLink[1], 1, 2);
            SetSegmentLaneCounts(pFork->pTrunk, 2, 2);
            return;
        case COURSE_NODE_SPLIT:
            return;
        case COURSE_NODE_MERGE:
            pNode = pNode->apLink[pNode->abBranch[0]];
            break;
        case COURSE_NODE_TYPE3:
        case COURSE_NODE_TYPE4:
            pSegment = CloneCourseSegment(pNode->pSegment);
            if (!pSegment) return;
            pBranch = NewSegmentNode(pSegment);
            if (!pBranch) return;
            pBranch->apLink[0] = pNode->apLink[0];
            pBranch->apLink[1] = pNode;
            pNode->apLink[0] = pBranch;
            break;
        default:
            return;
        }
    }
}

// InsertCourseMerge @ 0x0045ed30 (anniversary) -- __fastcall(ECX = road node).
// The same walk, ending with a merge: the new branch is a copy of the node's road that starts at a start
// terminator, and both roads straighten over their last 110 tiles.
void __fastcall InsertCourseMerge(struct TileNode *pNode)
{
    struct TileNode *pFork;
    struct TileNode *pBranch;
    struct TileNode *pNext;
    struct CourseSegment *pSegment;

    for (;;) {
        switch (pNode->apLink[0]->nType) {
        case COURSE_NODE_SEGMENT:
            pFork = NewForkNode(COURSE_NODE_MERGE);
            if (!pFork) return;
            pSegment = CloneCourseSegment(pNode->pSegment);
            if (!pSegment) return;
            pBranch = NewSegmentNode(pSegment);
            if (!pBranch) return;
            pBranch->apLink[1] = (struct TileNode *)&g_BranchStartNode;
            pNext = pNode->apLink[0];
            SetSegmentEndCurve(pNode, 110, 0);
            SetSegmentEndCurve(pBranch, 110, 0);
            pNode->apLink[0] = pFork;
            pNext->apLink[1] = pFork;
            pBranch->apLink[0] = pFork;
            SetSegmentEndCurve(pNode, 1, -1);
            SetSegmentEndCurve(pBranch, 1, 1);
            pFork->pTrunk = pNext;
            pFork->apLink[0] = pNode;
            pFork->apLink[1] = pBranch;
            SetSegmentLaneCounts(pFork->apLink[0], 2, 1);
            SetSegmentLaneCounts(pFork->apLink[1], 0, 1);
            SetSegmentLaneCounts(pFork->pTrunk, 2, 2);
            return;
        case COURSE_NODE_SPLIT:
            pNode = pNode->apLink[pNode->abBranch[0]];
            break;
        case COURSE_NODE_MERGE:
            return;
        case COURSE_NODE_TYPE3:
        case COURSE_NODE_TYPE4:
            pSegment = CloneCourseSegment(pNode->pSegment);
            if (!pSegment) return;
            pBranch = NewSegmentNode(pSegment);
            if (!pBranch) return;
            pBranch->apLink[0] = pNode->apLink[0];
            pBranch->apLink[1] = pNode;
            pNode->apLink[0] = pBranch;
            break;
        default:
            return;
        }
    }
}

// NewForkNode @ 0x0045f050 (anniversary) -- __fastcall(ECX = COURSE_NODE_SPLIT or _MERGE), EAX = node or null.
// An unlinked fork 100 tiles long that takes branch 0 and starts strips on branch 1.
struct TileNode *__fastcall NewForkNode(int nType)
{
    struct TileNode *pNode = (struct TileNode *)PoolAlloc(sizeof(struct TileNode));

    if (pNode) {
        pNode->nType = nType;
        pNode->dwFlags = 0;
        pNode->apLink[0] = 0;
        pNode->apLink[1] = 0;
        pNode->pTrunk = 0;
        pNode->nLength = 100 << 8;
        pNode->abBranch[0] = 0;
        pNode->abBranch[1] = 1;
        pNode->pSnapshot = 0;
    }
    return pNode;
}

// NewCourseSegment @ 0x0045f0b0 (anniversary) -- __fastcall(ECX = tiles, EDX = RPTH), RET 28.
// Stack = RLAN, RRSM, RROB, tile type, RSLD, RSEC, RHZD; EAX = record or null. nId is left as allocated.
struct CourseSegment *__fastcall NewCourseSegment(int nLength, struct PathChunk *pPath, struct LaneChunk *pLanes,
                                                  struct ResidencyChunk *pResidency, struct SceneryChunk *pScenery,
                                                  struct TileTypeChunk *pTileType, struct ShoulderChunk *pShoulders,
                                                  struct EventChunk *pEvents, struct HazardChunk *pHazards)
{
    struct CourseSegment *pSegment = (struct CourseSegment *)PoolAlloc(sizeof(struct CourseSegment));

    if (pSegment) {
        pSegment->nLength = nLength;
        pSegment->pPath = pPath;
        pSegment->pScenery = pScenery;
        pSegment->pResidency = pResidency;
        pSegment->pTileType = pTileType;
        pSegment->pShoulders = pShoulders;
        pSegment->pLanes = pLanes;
        pSegment->pHazards = pHazards;
        pSegment->pFork = 0;
        pSegment->pEvents = pEvents;
        pSegment->nFinishDistance = 0;
        pSegment->nFinishOffset = 0;
    }
    return pSegment;
}

// NewSegmentNode @ 0x0045f130 (anniversary) -- __fastcall(ECX = segment record), EAX = node or null.
// An unlinked road node of the segment's length, with no rejoin edges.
struct TileNode *__fastcall NewSegmentNode(struct CourseSegment *pSegment)
{
    struct TileNode *pNode = (struct TileNode *)PoolAlloc(sizeof(struct TileNode));

    if (pNode) {
        pNode->nType = COURSE_NODE_SEGMENT;
        pNode->dwFlags = 0;
        pNode->apLink[0] = 0;
        pNode->apLink[1] = 0;
        pNode->pSegment = pSegment;
        pNode->nLength = pSegment->nLength;
        TILE_NODE_REJOIN_EDGE(pNode, 0) = 0;
        TILE_NODE_REJOIN_EDGE(pNode, 1) = 0;
    }
    return pNode;
}

// SetSegmentEndCurve @ 0x0045f1b0 (anniversary) -- __fastcall(ECX = road node, EDX = tiles), stack = curve, RET 4.
// The road's last tiles, or all of them if it has fewer, take the curve and a level grade.
void __fastcall SetSegmentEndCurve(struct TileNode *pNode, int nTiles, signed char bCurve)
{
    struct PathChunk *pPath = (struct PathChunk *)pNode->pSegment->pPath;
    int i = pPath->nCount - nTiles;

    if (i < 0) i = 0;
    for (; i < pPath->nCount; i++) {
        pPath->abTile[i * 2] = bCurve;
        pPath->abTile[i * 2 + 1] = 0;
    }
}

// SetSegmentCurve @ 0x0045f200 (anniversary) -- __fastcall(ECX = road node, EDX never read), stack = curve, RET 4.
// Every tile of the road takes the curve and a level grade. Both callers pass 1 in EDX.
void __fastcall SetSegmentCurve(struct TileNode *pNode, int nUnused, signed char bCurve)
{
    struct PathChunk *pPath = (struct PathChunk *)pNode->pSegment->pPath;
    int i;

    for (i = 0; i < pPath->nCount; i++) {
        pPath->abTile[i * 2] = bCurve;
        pPath->abTile[i * 2 + 1] = 0;
    }
}

// CloneCourseSegment @ 0x0045f250 (anniversary) -- __fastcall(ECX = segment record), EAX = copy or null.
// The copy gets its own RPTH, RSLD, RLAN and RHZD chunks and shares the rest. A failed allocation returns
// null and frees nothing.
struct CourseSegment *__fastcall CloneCourseSegment(struct CourseSegment *pSource)
{
    struct CourseSegment *pSegment = (struct CourseSegment *)PoolAlloc(sizeof(struct CourseSegment));
    DWORD **ppChunk;
    DWORD *pChunk;
    int i;

    if (!pSegment) return 0;
    *pSegment = *pSource;
    ppChunk = (DWORD **)&pSegment->pPath;
    for (i = 0; i < 12; i++, ppChunk++) {
        pChunk = *ppChunk;
        if (pChunk) {
            switch (i) {
            case 0:
            case 4:
            case 5:
            case 6:
                *ppChunk = PoolAlloc(pChunk[1]);
                if (!*ppChunk) return 0;
                memcpy(*ppChunk, pChunk, pChunk[1]);
                break;
            }
        }
    }
    return pSegment;
}

// GetPathTileCount @ 0x0045f320 (anniversary) -- __fastcall(ECX = chunk), EAX = tiles.
int __fastcall GetPathTileCount(struct PathChunk *pPath)
{
    if (pPath->dwTag == SEGMENT_RPTH_TAG) return pPath->nCount;
    return 5320;
}

// IsPathChunk @ 0x0045f3b0 (anniversary) -- __fastcall(ECX = chunk), AL = 1 for an RPTH chunk.
BYTE __fastcall IsPathChunk(struct PathChunk *pPath)
{
    return pPath->dwTag == SEGMENT_RPTH_TAG;
}
