#define RR_TRACK_RECORDS
#include "TILESTREAM.H"
#include <windows.h>
#include "OBJPOOL.H"
#define RR_DISPLAY_RECORDS
#include "TILECORE.H"
#include "TILEFORK.H"
#include "TILEGEOM.H"
#include "MAFSTREAM.H"
#include "TILEBUILD.H"
#include <string.h>

// Tile-streaming state @ 0x00476cb8..0x00476ceb, then the rejoin-edge, terrain, path, hazard, event, lane,
// shoulder, strip-channel and fork-traversal procedures in retail order. Keep the data after DISPCEL's
// render-ready byte in the native link. The ring and seam builders follow at the end. This unit is
// named after its data; it is not a claim to have recovered an original filename.

// Small-entity template @ 0x00476cb8 -- AllocateEntity reads only these seven words.
// GLOBAL: ROADRASH 0x00476cb8
DWORD g_adwTilePlacementTemplate[7] = {0, 1, 20, 0, 0, 0, 0};
// GLOBAL: ROADRASH 0x00476cd4
BYTE g_bForkBranchLatched = 0;
// Image constant: both references at 0x0045233c/0x0045234e are reads; retail stores 10.
// GLOBAL: ROADRASH 0x00476cd8
int g_nMafPrefetchMargin = 10;
// GLOBAL: ROADRASH 0x00476cdc
BYTE g_bTileRenderingReady = 0;
// GLOBAL: ROADRASH 0x00476ce0
struct TileNode *g_pTileTreeRoot = 0;
// GLOBAL: ROADRASH 0x00476ce4
int g_nLatchedForkBranch = 0;
// GLOBAL: ROADRASH 0x00476ce8
ObjList *g_pTilePool = 0;

// ReleaseRejoinEdges @ 0x00450c90 -- no arguments, declared __cdecl.
// Each rejoin edge returns its nodes, frees its list header when empty and is
// forgotten; the edge node pool is destroyed and forgotten.
// FUNCTION: ROADRASH 0x00450c90
void ReleaseRejoinEdges(void)
{
    if (g_apRejoinEdges[0]) {
        ReturnAllNodesToPool(g_apRejoinEdges[0]);
        FreeListIfEmpty(g_apRejoinEdges[0]);
        g_apRejoinEdges[0] = 0;
    }
    if (g_apRejoinEdges[1]) {
        ReturnAllNodesToPool(g_apRejoinEdges[1]);
        FreeListIfEmpty(g_apRejoinEdges[1]);
        g_apRejoinEdges[1] = 0;
    }
    if (g_pRejoinEdgeNodePool) {
        DestroyObjectPool(g_pRejoinEdgeNodePool);
        g_pRejoinEdgeNodePool = 0;
    }
}

// TILE_NODE_REJOIN_EDGE's two slots end the 0x20-byte TileNode. Checked here: this is the one
// declaration DISPLIST.H leaves room for; without it, or with one more, AdvanceRejoinEdgeNode moves.
STATIC_ASSERT(sizeof(struct TileNode) == 0x20, TileNodeSize);

// InitializeRejoinEdges @ 0x00450d00 -- __cdecl(), a pool of four edge nodes and the two edge lists.
// FUNCTION: ROADRASH 0x00450d00
void InitializeRejoinEdges(void)
{
    g_pRejoinEdgeNodePool = CreateObjectPool(sizeof(RejoinEdgeNode), 4, 0);
    g_apRejoinEdges[0] = InitializeList(0);
    g_apRejoinEdges[1] = InitializeList(0);
}

// AllocateRejoinEdgeNode @ 0x00450d30 -- __fastcall(ECX = tile, EDX = position), stack = edge.
// A missing edge list consumes a pool node without returning it, as in retail.
// FUNCTION: ROADRASH 0x00450d30
RejoinEdgeNode *__fastcall AllocateRejoinEdgeNode(struct RoadTile *pTile, DWORD dwPosition, int nEdge)
{
    RejoinEdgeNode *pNode;
    DWORD dwTilePosition;

    if (!g_pRejoinEdgeNodePool) return 0;
    pNode = (RejoinEdgeNode *)AcquirePoolNode(g_pRejoinEdgeNodePool);
    if (!pNode) return 0;
    if (!g_apRejoinEdges[nEdge]) return 0;
    PrependListNode(g_apRejoinEdges[nEdge], &pNode->link);
    pNode->nEdge = nEdge;
    pNode->pTile = pTile;
    dwTilePosition = pTile->nNodePosition;
    pNode->nPosition = dwTilePosition;
    pNode->nPosition = dwPosition ^ dwTilePosition;
    pNode->nPosition &= 0xffffff00;
    pNode->nPosition ^= dwPosition;
    return pNode;
}

// FreeRejoinEdgeNode @ 0x00450db0 -- __fastcall(ECX = edge node), retail's destroy thunk.
// FUNCTION: ROADRASH 0x00450db0
void __fastcall FreeRejoinEdgeNode(RejoinEdgeNode *pNode)
{
    ReturnNodeToPool(&pNode->link);
}

// AdvanceRejoinEdgeNode @ 0x00450dc0 -- __fastcall(ECX = edge node, EDX = signed distance).
// Endpoint and fork handling differs by direction and by edge; do not merge the arms.
// FUNCTION: ROADRASH 0x00450dc0
void __fastcall AdvanceRejoinEdgeNode(RejoinEdgeNode *pNode, int nDistance)
{
    int nPrevious = pNode->nPosition >> 8;
    struct RoadTile *pPrevious;
    struct RoadTile *pNext;
    struct RingSegment *pSegment;
    RejoinEdgeNode *pAdded;
    int nOtherBranch;

    pNode->nPosition += nDistance;
    if ((pNode->nPosition >> 8) == nPrevious) return;
    pPrevious = pNode->pTile;
    TILE_NODE_REJOIN_EDGE((struct TileNode *)pPrevious->pNode, pNode->nEdge) = 0;
    if (nDistance > 0) {
        if (pPrevious->pSegment->nForkEvent == TILE_BEFORE_MERGE &&
            (pPrevious->bLaneFlags & TILE_ON_SECOND_BRANCH)) {
            FreeRejoinEdgeNode(pNode);
            return;
        }
        pNext = pNode->pTile->apNext[0];
        pNode->pTile = pNext;
        if (pPrevious->pNode != pNext->pNode) pNode->nPosition = 0;
        if (pPrevious == pNext) {
            if (pNode->nEdge) {
                TILE_NODE_REJOIN_EDGE((struct TileNode *)pPrevious->pNode, pNode->nEdge) = pPrevious;
            } else {
                TILE_NODE_REJOIN_EDGE((struct TileNode *)pPrevious->pNode, 0) = 0;
                TILE_NODE_REJOIN_EDGE((struct TileNode *)pPrevious->pNode, 1) = 0;
            }
            FreeRejoinEdgeNode(pNode);
            return;
        }
        TILE_NODE_REJOIN_EDGE((struct TileNode *)pNext->pNode, pNode->nEdge) = pNext;
        pSegment = pNode->pTile->pSegment;
        if ((signed char)pPrevious->pSegment->bBranchCount < (signed char)pSegment->bBranchCount) {
            nOtherBranch = (pNode->pTile->bLaneFlags & TILE_ON_FIRST_BRANCH) != 0;
            pAdded = AllocateRejoinEdgeNode(pSegment->apTiles[nOtherBranch], pNode->nPosition, pNode->nEdge);
            if (pAdded) {
                TILE_NODE_REJOIN_EDGE((struct TileNode *)pAdded->pTile->pNode, pAdded->nEdge) = pAdded->pTile;
                if (pNode->nEdge && pPrevious->pSegment->nForkEvent != TILE_BEFORE_SPLIT) {
                    TILE_NODE_REJOIN_EDGE((struct TileNode *)pAdded->pTile->pNode, 0) = pAdded->pTile;
                }
            }
        }
    } else {
        if (pPrevious->pSegment->nForkEvent == TILE_AFTER_SPLIT &&
            (pPrevious->bLaneFlags & TILE_ON_SECOND_BRANCH)) {
            FreeRejoinEdgeNode(pNode);
            return;
        }
        pNext = pNode->pTile->apPrev[0];
        pNode->pTile = pNext;
        if (pPrevious->pNode != pNext->pNode) {
            pNode->nPosition = (((struct TileNode *)pNext->pNode)->nLength - 1) * 0x100;
        }
        if (pPrevious == pNext) {
            if (!pNode->nEdge) {
                TILE_NODE_REJOIN_EDGE((struct TileNode *)pPrevious->pNode, pNode->nEdge) = pPrevious;
            } else {
                TILE_NODE_REJOIN_EDGE((struct TileNode *)pPrevious->pNode, 0) = 0;
                TILE_NODE_REJOIN_EDGE((struct TileNode *)pPrevious->pNode, 1) = 0;
            }
            FreeRejoinEdgeNode(pNode);
            return;
        }
        TILE_NODE_REJOIN_EDGE((struct TileNode *)pNext->pNode, pNode->nEdge) = pNext;
        pSegment = pNode->pTile->pSegment;
        if ((signed char)pPrevious->pSegment->bBranchCount < (signed char)pSegment->bBranchCount) {
            nOtherBranch = (pNode->pTile->bLaneFlags & TILE_ON_FIRST_BRANCH) != 0;
            pAdded = AllocateRejoinEdgeNode(pSegment->apTiles[nOtherBranch], pNode->nPosition, pNode->nEdge);
            if (pAdded) {
                TILE_NODE_REJOIN_EDGE((struct TileNode *)pAdded->pTile->pNode, pAdded->nEdge) = pAdded->pTile;
                if (!pNode->nEdge && pPrevious->pSegment->nForkEvent != TILE_AFTER_MERGE) {
                    TILE_NODE_REJOIN_EDGE((struct TileNode *)pAdded->pTile->pNode, 1) = pAdded->pTile;
                }
            }
        }
    }
}

// AdvanceRejoinEdge @ 0x00450f90 -- __fastcall(ECX = edge, EDX = distance).
// Save the successor before AdvanceRejoinEdgeNode can return the current node to its pool.
// FUNCTION: ROADRASH 0x00450f90
void __fastcall AdvanceRejoinEdge(int nEdge, int nDistance)
{
    ObjNode *pNode;
    ObjNode *pNext;

    if (g_apRejoinEdges[nEdge]) {
        pNode = g_apRejoinEdges[nEdge]->pHead->pNext;
        while (pNode->pNext) {
            pNext = pNode->pNext;
            AdvanceRejoinEdgeNode((RejoinEdgeNode *)pNode, nDistance);
            pNode = pNext;
        }
    }
}

// InitHillState @ 0x00450fc0 -- __fastcall(ECX = tile-type state, EDX = RHIL), stack = position.
// Eight range pairs consume sixteen random values; both remainder operations use unsigned DIV.
// FUNCTION: ROADRASH 0x00450fc0
void __fastcall InitHillState(struct TileTypeState *pState, struct HillChunk *pChunk, int nPosition)
{
    int nSides = 2;
    int nSide, nRange;
    int nBands = 4;
    struct HillRecord *pHill;
    struct StripRange *pRange;
    DWORD dwMin, dwMax;
    int nMin, nMax;

    pState->pSpritePairs = 0;
    pState->apRun[0] = 0;
    pState->apRun[1] = 0;
    if (!nPosition) pState->nHillIndex = 0;
    else pState->nHillIndex = pChunk->nCount - 1;
    pState->pHill = &pChunk->aRecords[pState->nHillIndex];
    for (nSide = 0; nSide < nSides; nSide++) {
        for (nRange = 0; nRange < nBands; nRange++) {
            pHill = pState->pHill;
            pRange = &pHill->aRanges[nSide * nBands + nRange];
            pState->aanRangeStart[nSide][nRange] = nPosition;
            pState->aanRangeEnd[nSide][nRange] = nPosition;
            dwMin = pRange->bLow * 32;
            dwMax = pRange->bHigh * 32;
            pState->aanValue[nSide][nRange][0] = (DWORD)GetRandomInt() % (dwMax - dwMin + 1) + dwMin;
            nMin = pRange->bLow2 * 16;
            nMax = pRange->bHigh2 * 16;
            pState->aanValue[nSide][nRange][1] = (DWORD)GetRandomInt() % (DWORD)(nMax - nMin + 1) + nMin;
        }
    }
}

// InitTileTypeState @ 0x004510c0 -- __fastcall(ECX = tile-type state, EDX = type chunk), stack = position.
// RMTN/RDWD have two 16-byte-record tables before their sprite pairs; RHIL uses random ranges.
// FUNCTION: ROADRASH 0x004510c0
void __fastcall InitTileTypeState(struct TileTypeState *pState, struct TileTypeChunk *pChunk, int nPosition)
{
    int nSide;
    int nSides = 2;

    pState->pChunk = pChunk;
    if (!pChunk) {
        pState->nTag = -1;
        return;
    }
    pState->nTag = pChunk->dwTag;
    switch (pState->nTag) {
    case STRIP_TAG_RBLD:
        pState->apRun[0] = 0;
        pState->apRun[1] = 0;
        pState->pSpritePairs = (BYTE *)pChunk + RBLD_SPRITE_PAIRS;
        break;
    case STRIP_TAG_RDWD:
    case STRIP_TAG_RMTN:
        if (!nPosition) {
            pState->nLeftRun = 0;
            pState->nRightRun = 0;
        } else {
            pState->nLeftRun = pChunk->anRunCount[0] - 1;
            pState->nRightRun = pChunk->anRunCount[1] - 1;
        }
        pState->apRun[0] = &pChunk->aRecords[pState->nLeftRun];
        pState->apRun[1] = &pChunk->aRecords[pChunk->anRunCount[0] + pState->nRightRun];
        pState->pSpritePairs = (BYTE *)&pChunk->aRecords[pChunk->anRunCount[1] + pChunk->anRunCount[0]];
        for (nSide = 0; nSide < nSides; nSide++) {
            pState->anValue0[nSide] = ((int)pState->apRun[nSide]->bLimit0 * 2) / 2;
            pState->anValue2[nSide] = ((int)pState->apRun[nSide]->bLimit2 * 4) / 2;
            pState->anValue1[nSide] = ((int)pState->apRun[nSide]->bLimit1 * 4) / 2;
        }
        break;
    case STRIP_TAG_RHIL:
        InitHillState(pState, (struct HillChunk *)pChunk, nPosition);
        break;
    }
    pState->nPosition = nPosition;
    pState->nTile = nPosition >> 8;
}

// CreateTileTypeState @ 0x004511f0 -- __fastcall(ECX = optional 0x104-byte state, EDX = type chunk).
// FUNCTION: ROADRASH 0x004511f0
struct TileTypeState *__fastcall CreateTileTypeState(struct TileTypeState *pState, struct TileTypeChunk *pChunk)
{
    struct TileTypeState *pResult = pState;

    if (!pState) pResult = (struct TileTypeState *)PoolAlloc(sizeof(struct TileTypeState));
    if (pResult) InitTileTypeState(pResult, pChunk, 0);
    return pResult;
}

STATIC_ASSERT(sizeof(struct StripRange) == 8, StripRangeSize);
STATIC_ASSERT(sizeof(struct MountainRecord) == 0x10, MountainRecordSize);

// AdvanceMountainState @ 0x00451220 -- __fastcall(ECX = RMTN/RDWD state, EDX = signed step).
// Six unsigned random remainders per tile crossing, clamped independently on the two sides.
// FUNCTION: ROADRASH 0x00451220
void __fastcall AdvanceMountainState(struct TileTypeState *pState, int nStep)
{
    unsigned int nTile;
    int nSide;
    struct MountainRecord *pRecord;
    unsigned int nRange;
    int nLimit;
    int nCurrent;

    if (pState->apRun) {
        nTile = pState->nPosition >> 8;
        if ((unsigned int)pState->nTile != nTile) {
            nSide = 0;
            do {
                if ((DWORD)pState->pChunk->anRunCount[nSide] > 1) {
                    if (nStep > 0) {
                        if (pState->apRun[nSide][1].dwStart <= nTile) {
                            ++(&pState->nLeftRun)[nSide];
                            ++pState->apRun[nSide];
                        }
                    } else if (nTile < pState->apRun[nSide]->dwStart) {
                        --(&pState->nLeftRun)[nSide];
                        --pState->apRun[nSide];
                    }
                }
                pRecord = pState->apRun[nSide];
                nRange = pRecord->bSpread0;
                pState->anValue0[nSide] += (DWORD)GetRandomInt() % (nRange * 2 + 1) - nRange;
                nRange = pRecord->bSpread2;
                pState->anValue2[nSide] += (DWORD)GetRandomInt() % (nRange * 2 + 1) - nRange;
                nRange = pRecord->bSpread1;
                pState->anValue1[nSide] += (DWORD)GetRandomInt() % (nRange * 2 + 1) - nRange;
                if (pState->anValue0[nSide] < 0) pState->anValue0[nSide] = 0;
                else {
                    nCurrent = pState->anValue0[nSide];
                    nLimit = pRecord->bLimit0 * 2;
                    if (nLimit < nCurrent) pState->anValue0[nSide] = nLimit;
                }
                if (pState->anValue2[nSide] < 0) pState->anValue2[nSide] = 0;
                else {
                    nLimit = pRecord->bLimit2 * 4;
                    if (nLimit < pState->anValue2[nSide]) pState->anValue2[nSide] = nLimit;
                }
                if (pState->anValue1[nSide] < 0) pState->anValue1[nSide] = 0;
                else {
                    nLimit = pRecord->bLimit1 * 4;
                    if (nLimit < pState->anValue1[nSide]) pState->anValue1[nSide] = nLimit;
                }
                ++nSide;
            } while (nSide < HILL_SIDE_COUNT);
        }
        pState->nTile = nTile;
    }
}

// RandomizeHillBands @ 0x00451380 -- __fastcall(ECX = RHIL state, EDX = tile), stack = signed step.
// Duration/remainder arithmetic is unsigned; clamped slope division is signed and truncates toward zero.
// FUNCTION: ROADRASH 0x00451380
void __fastcall RandomizeHillBands(struct TileTypeState *pState, int nTile, int nStep)
{
    int nSide, nRange;
    struct StripRange *pRange;
    unsigned int nMin;
    int nDuration, nLow, nHigh, nSlope, nEnd;

    for (nSide = 0; nSide <= 1; ++nSide) {
        for (nRange = 0; nRange < HILL_RANGES_PER_SIDE; ++nRange) {
            if (pState->aanRangeEnd[nSide][nRange] <= nTile || nTile <= pState->aanRangeStart[nSide][nRange]) {
                pRange = &pState->pHill->aRanges[nSide * HILL_RANGES_PER_SIDE + nRange];
                nMin = pRange->bMinTime;
                nDuration = nMin + (DWORD)GetRandomInt() % (pRange->bMaxTime - nMin + 1);
                if (nStep > 0) {
                    if (nTile + nDuration > pState->pHill->nEnd) nDuration = pState->pHill->nEnd - nTile;
                    pState->aanRangeStart[nSide][nRange] = nTile;
                    pState->aanRangeEnd[nSide][nRange] = nTile + nDuration;
                    if (!nDuration) return;
                } else {
                    nDuration = -nDuration;
                    if (nTile + nDuration < pState->pHill->nStart) nDuration = pState->pHill->nStart - nTile;
                    pState->aanRangeEnd[nSide][nRange] = nTile;
                    pState->aanRangeStart[nSide][nRange] = nTile + nDuration;
                    if (!nDuration) return;
                }
                nSlope = pRange->bSpread * 8;
                nSlope = (DWORD)GetRandomInt() % (nSlope * 2 + 1) - nSlope;
                nLow = pRange->bLow * 32;
                nHigh = pRange->bHigh * 32;
                nEnd = pState->aanValue[nSide][nRange][0] + nSlope * nDuration;
                if (nEnd < nLow) nSlope = (nLow - pState->aanValue[nSide][nRange][0]) / nDuration;
                else if (nEnd > nHigh) nSlope = (nHigh - pState->aanValue[nSide][nRange][0]) / nDuration;
                pState->aanSlope[nSide][nRange][0] = nSlope;
                nSlope = pRange->bSpread2 * 8;
                nSlope = (DWORD)GetRandomInt() % (nSlope * 2 + 1) - nSlope;
                nLow = pRange->bLow2 * 16;
                nHigh = pRange->bHigh2 * 16;
                nEnd = pState->aanValue[nSide][nRange][1] + nSlope * nDuration;
                if (nEnd < nLow) nSlope = (nLow - pState->aanValue[nSide][nRange][1]) / nDuration;
                else if (nEnd > nHigh) nSlope = (nHigh - pState->aanValue[nSide][nRange][1]) / nDuration;
                pState->aanSlope[nSide][nRange][1] = nSlope;
            }
        }
    }
}

// AdvanceHillState @ 0x004515a0 -- __fastcall(ECX = RHIL state, EDX = signed step).
// The post-increment/decrement tests deliberately use the previous tile value.
// FUNCTION: ROADRASH 0x004515a0
void __fastcall AdvanceHillState(struct TileTypeState *pState, int nStep)
{
    struct HillRecord *pRecord = pState->pHill;
    int nTile, nCount;
    int nRecords, nIndex;
    int nPrevious;
    int nBands = 4;

    if (pRecord) {
        nTile = pState->nPosition >> 8;
        nRecords = pState->pChunk->nCount;
        if (nRecords > 1) {
            if (nStep > 0) {
                nIndex = pState->nHillIndex;
                if (nIndex < nRecords - 1) {
                    if (pRecord[1].nStart <= nTile) {
                        pState->pHill = pRecord + 1;
                        pState->nHillIndex = nIndex + 1;
                    }
                    RandomizeHillBands(pState, nTile, nStep);
                    while (pState->nTile++ < nTile) {
                        for (nCount = 0; nCount < nBands; nCount++) {
                            pState->aanValue[0][nCount][0] += pState->aanSlope[0][nCount][0];
                            pState->aanValue[0][nCount][1] += pState->aanSlope[0][nCount][1];
                            pState->aanValue[1][nCount][0] += pState->aanSlope[1][nCount][0];
                            pState->aanValue[1][nCount][1] += pState->aanSlope[1][nCount][1];
                        }
                    }
                }
            } else if (nStep < 0 && pState->nHillIndex > 0) {
                if (nTile < pRecord->nStart) {
                    --pState->nHillIndex;
                    pState->pHill = pRecord - 1;
                }
                RandomizeHillBands(pState, nTile, nStep);
                while (nTile < (nPrevious = pState->nTile--)) {
                    for (nCount = 0; nCount < nBands; nCount++) {
                        pState->aanValue[0][nCount][0] -= pState->aanSlope[0][nCount][0];
                        pState->aanValue[0][nCount][1] -= pState->aanSlope[0][nCount][1];
                        pState->aanValue[1][nCount][0] -= pState->aanSlope[1][nCount][0];
                        pState->aanValue[1][nCount][1] -= pState->aanSlope[1][nCount][1];
                    }
                }
            }
        }
        pState->nTile = nTile;
    }
}

// AdvanceTileTypeState @ 0x004516e0 -- __fastcall(ECX = type state, EDX = signed step).
// FUNCTION: ROADRASH 0x004516e0
void __fastcall AdvanceTileTypeState(struct TileTypeState *pState, int nStep)
{
    if (!pState) return;
    pState->nPosition += nStep;
    switch (pState->nTag) {
    case STRIP_TAG_RDWD:
    case STRIP_TAG_RMTN:
        AdvanceMountainState(pState, nStep);
        break;
    case STRIP_TAG_RHIL:
        AdvanceHillState(pState, nStep);
        break;
    }
}

// SetTileTerrainBanks @ 0x00451710 -- __fastcall(ECX = RMTN/RDWD state, EDX = optional tile).
// FUNCTION: ROADRASH 0x00451710
int __fastcall SetTileTerrainBanks(struct TileTypeState *pState, struct RoadTile *pTile)
{
    struct MountainRecord *pRecord;
    BYTE *pPair;

    if (pTile) {
        pPair = pState->pSpritePairs + ((pState->nPosition & ~0x80) >> 7);
        pTile->abSideSprite[0] = pPair[0];
        pTile->abSideSprite[1] = pPair[1];
        pRecord = pState->apRun[0];
        pTile->anBank[0][0] = pState->anValue0[0];
        pTile->anBank[0][1] = pState->anValue1[0] + (pRecord->bLimit0 + pRecord->bOffset1 * 2) * 2;
        pTile->anBank[0][2] = pRecord->nOffset2 + pState->anValue2[0];
        pRecord = pState->apRun[1];
        pTile->anBank[1][0] = pState->anValue0[1];
        pTile->anBank[1][1] = pState->anValue1[1] + (pRecord->bLimit0 + pRecord->bOffset1 * 2) * 2;
        pTile->anBank[1][2] = pRecord->nOffset2 + pState->anValue2[1];
        pTile->bShape = 1;
    }
    return 0;
}

// ReadStripSpriteIdPair @ 0x004517b0 -- __fastcall(ECX = RBLD state, EDX = tile).
// FUNCTION: ROADRASH 0x004517b0
void __fastcall ReadStripSpriteIdPair(struct TileTypeState *pState, struct RoadTile *pTile)
{
    BYTE *pPair = pState->pSpritePairs + ((pState->nPosition & ~0x80) >> 7);
    BYTE bSecond;

    pTile->abSideSprite[0] = pPair[0];
    bSecond = pPair[1];
    pTile->bShape = 0;
    pTile->abSideSprite[1] = bSecond;
}

// SetTileHillProfile @ 0x004517e0 -- __fastcall(ECX = RHIL state, EDX = tile).
// Three cross-section edges per side use the retail signed integer slope approximation.
// FUNCTION: ROADRASH 0x004517e0
void __fastcall SetTileHillProfile(struct TileTypeState *pState, struct RoadTile *pTile)
{
    int nCount, nSide, nLastX, nLastY, nX, nY, nDX, nDY, nMin, nShade;
    int (*pValue)[2] = pState->aanValue[0];
    POINT *pPoint = pTile->aptProfile;
    int nBands = 3;

    nCount = nBands;
    do {
        pPoint[0].x = pTile->anOuterEdge[0] - pValue[0][0];
        pPoint[1].x = pValue[4][0] + pTile->anOuterEdge[1];
        pPoint[0].y = pValue[0][1];
        pPoint[1].y = pValue[4][1];
        pValue++;
        pPoint += 2;
    } while (--nCount);
    pTile->bShape = 4;
    pTile->anShoulderHeight[0] = 0;
    pTile->anShoulderHeight[1] = 0;
    pTile->abSideSprite[0] = pState->pHill->abSprite[0];
    pTile->abSideSprite[1] = pState->pHill->abSprite[1];
    for (nSide = 0; nSide < ROAD_SIDE_COUNT; ++nSide) {
        nLastX = pTile->anOuterEdge[nSide];
        nLastY = 0;
        for (nCount = 0; nCount < nBands; ++nCount) {
            nX = pTile->aptProfile[nCount * 2 + nSide].x;
            nY = pTile->aptProfile[nCount * 2 + nSide].y;
            nDX = nX - nLastX;
            if (nDX < 0) nDX = -nDX;
            nDY = nY - nLastY;
            if (nDY < 0) nDY = -nDY;
            nShade = nDY << 16;
            nMin = nDY < nDX ? nDY : nDX;
            nShade = nShade / ((nMin >> 1) - nDY - nDX) + 0x10000;
            if (nShade < 0) nShade = 0;
            nShade = (nShade << 5) >> 16;
            if (nShade > 31) nShade = 31;
            pTile->anBandShade[nCount * 2 + nSide] = nShade;
            nLastX = nX;
            nLastY = nY;
        }
    }
}

// ProcessTileType @ 0x00451910 -- __fastcall(ECX = optional type state, EDX = optional tile).
// The result is always zero, including the RMTN/RDWD null-tile query used during fork walks.
// FUNCTION: ROADRASH 0x00451910
int __fastcall ProcessTileType(struct TileTypeState *pState, struct RoadTile *pTile)
{
    if (pTile) pTile->bShape = 0xff;
    if (!pState) return 0;
    switch (pState->nTag) {
    case STRIP_TAG_RDWD:
        SetTileTerrainBanks(pState, pTile);
        break;
    case STRIP_TAG_RBLD:
        ReadStripSpriteIdPair(pState, pTile);
        break;
    case STRIP_TAG_RHIL:
        SetTileHillProfile(pState, pTile);
        break;
    case STRIP_TAG_RMTN:
        SetTileTerrainBanks(pState, pTile);
        break;
    }
    return 0;
}

// InitPathState @ 0x00451970 -- __fastcall(ECX = state, EDX = RPTH), stack = start flag.
// RPTH endpoint elevations are signed 16-bit values; a null chunk changes only the pointer.
// FUNCTION: ROADRASH 0x00451970
void __fastcall InitPathState(struct PathState *pState, struct PathChunk *pChunk, BYTE bStart)
{
    pState->pChunk = pChunk;
    if (pChunk) {
        if (bStart) {
            pState->nElevation = pChunk->nStartElevation;
            pState->nPosition = 0;
        } else {
            pState->nElevation = pChunk->nEndElevation;
            pState->nPosition = pChunk->nCount << 8;
        }
    }
}

// CreatePathState @ 0x004519b0 -- __fastcall(ECX = optional 0x0c-byte state, EDX = RPTH).
// FUNCTION: ROADRASH 0x004519b0
struct PathState *__fastcall CreatePathState(struct PathState *pState, struct PathChunk *pChunk)
{
    struct PathState *pResult = pState;

    if (!pState) pResult = (struct PathState *)PoolAlloc(sizeof(struct PathState));
    if (pResult) {
        pResult->nElevation = 0;
        InitPathState(pResult, pChunk, 1);
    }
    return pResult;
}

// BIKEPHYSICS.C's height for a lane with no surface. Keep this definition local,
// as in the shared stream unit before its native-order split.
#define SURFACE_WALL 999
// An event state's nType is the RSEC type plus one (EVENTREC.H).
enum {
    TILE_EVENT_TYPE_LIGHTS = 1, TILE_EVENT_TYPE_TUNNEL = 4,
    TILE_EVENT_TYPE_RAILED = 5, // LEVELRENDER.C repeats it
    TILE_EVENT_TYPE_FINISH = TILE_EVENT_FINISH + 1
};

// AdvancePathState @ 0x004519f0 -- __fastcall(ECX = RPTH state, EDX = signed step).
// A crossing integrates one signed grade byte, even when the step spans multiple tiles.
// FUNCTION: ROADRASH 0x004519f0
void __fastcall AdvancePathState(struct PathState *pState, int nStep)
{
    int nOld = pState->nPosition >> 8;
    int nPosition = pState->nPosition + nStep;

    pState->nPosition = nPosition;
    if ((nPosition >> 8) != nOld) {
        if (nStep > 0) {
            pState->nElevation += pState->pChunk->abTile[nOld * 2 + 1];
            return;
        }
        pState->nElevation -= pState->pChunk->abTile[((nPosition & ~0x80) >> 7) + 1];
    }
}

// GetPathCurveAndGrade @ 0x00451a40 -- __fastcall(ECX = RPTH state, EDX = curve output), stack = grade output.
// FUNCTION: ROADRASH 0x00451a40
void __fastcall GetPathCurveAndGrade(struct PathState *pState, int *pCurve, int *pGrade)
{
    struct PathChunk *pChunk = pState->pChunk;
    signed char *pPair;

    if (!pChunk) {
        *pCurve = 0;
        *pGrade = 0;
        return;
    }
    pPair = &pChunk->abTile[(pState->nPosition & ~0x80) >> 7];
    *pCurve = pPair[0];
    *pGrade = pPair[1];
}

// GetPathElevation @ 0x00451a80 -- __fastcall(ECX = RPTH state), integrated elevation in EAX.
// FUNCTION: ROADRASH 0x00451a80
int __fastcall GetPathElevation(struct PathState *pState)
{
    return pState->nElevation;
}

// ParseSceneryRun @ 0x00451a90 -- __fastcall(ECX = RROB state, EDX = record index).
// Decode the packed header without clearing bytes the original leaves untouched.
// FUNCTION: ROADRASH 0x00451a90
void __fastcall ParseSceneryRun(struct SceneryState *pState, int nIndex)
{
    BYTE bRun;
    DWORD dwHeader = pState->pChunk->adwRun[nIndex];

    pState->bAlternate = (BYTE)(dwHeader >> 31);
    pState->bMirror = (BYTE)(dwHeader >> 30) & 1;
    pState->bWide = (BYTE)(dwHeader >> 29) & 1;
    pState->bSide = (BYTE)(dwHeader >> 28) & 1;
    pState->bShape = (BYTE)(dwHeader >> 16);
    pState->bJitter = (BYTE)(dwHeader >> 11) & 1;
    pState->bLastSlot = (BYTE)(dwHeader >> 8) & 7;
    pState->bScale = (BYTE)(dwHeader >> 4) & 15;
    bRun = (BYTE)(dwHeader >> 24) & 15;
    pState->bCount = bRun;
    if (bRun) {
        pState->nSpacing = dwHeader & 15;
        if (dwHeader & 0x20000000) pState->nSpacing = (pState->nSpacing + 4) * 256;
        else pState->nSpacing *= 64;
    } else {
        pState->nSpacing = ((dwHeader & 0xf000) >> 8) + (dwHeader & 15);
        if (dwHeader & 0x20000000) pState->nSpacing = (pState->nSpacing + 32) * 32;
        else pState->nSpacing *= 8;
    }
    if (bRun) pState->bRepeat = (BYTE)(dwHeader >> 12) & 15;
    else pState->bRepeat = 0;
    pState->bUnused1F = 0;
}

// InitSceneryState @ 0x00451b60 -- __fastcall(ECX = state, EDX = RROB), stack = start flag.
// The reverse path uses the last tile (length - 1), not the boundary after it.
// FUNCTION: ROADRASH 0x00451b60
void __fastcall InitSceneryState(struct SceneryState *pState, struct SceneryChunk *pChunk, BYTE bStart)
{
    pState->pChunk = pChunk;
    if (pChunk) {
        if (bStart) {
            pState->nIndex = 0;
            pState->nPosition = 0;
            ParseSceneryRun(pState, 0);
            pState->nRunStart = 0;
            pState->nTile = 0;
            pState->nRunEnd = (pState->bRepeat + 1) * pState->bCount + (pState->nPosition >> 8);
        } else {
            pState->nIndex = pChunk->nCount - 1;
            pState->nPosition = (pChunk->nLength - 1) * 256;
            ParseSceneryRun(pState, pState->nIndex);
            pState->nRunEnd = pState->nPosition >> 8;
            pState->nTile = pState->nPosition >> 8;
            pState->nRunStart = (-1 - (int)pState->bRepeat) * pState->bCount + (pState->nPosition >> 8);
        }
    }
}

// CreateSceneryState @ 0x00451bf0 -- __fastcall(ECX = optional 0x30-byte state, EDX = RROB).
// FUNCTION: ROADRASH 0x00451bf0
struct SceneryState *__fastcall CreateSceneryState(struct SceneryState *pState, struct SceneryChunk *pChunk)
{
    struct SceneryState *pResult = pState;

    if (!pState) pResult = (struct SceneryState *)PoolAlloc(sizeof(struct SceneryState));
    if (pResult) InitSceneryState(pResult, pChunk, 1);
    return pResult;
}

// SetSceneryAndHazardHeights @ 0x00451c20 -- __fastcall(ECX = tile); writes surface heights for the scenery and tile object slots.
// Only heights above 998 are cleared; negative surface heights remain signed.
// FUNCTION: ROADRASH 0x00451c20
void __fastcall SetSceneryAndHazardHeights(struct RoadTile *pTile)
{
    char bIndex = 0;
    int nHeight;

    if (pTile->scenery.bCount) {
        do {
            nHeight = GetSurfaceHeightAtOffset(pTile, pTile->scenery.anLane[bIndex] << 8, 0x80);
            if (nHeight >= SURFACE_WALL) nHeight = 0;
            pTile->scenery.anHeight[bIndex] = nHeight;
            ++bIndex;
        } while ((int)bIndex < (int)pTile->scenery.bCount);
    }
    bIndex = 0;
    if (pTile->bHazardCount) {
        do {
            nHeight = GetSurfaceHeightAtOffset(pTile, pTile->aHazard[bIndex].nLane << 8, 0x80);
            if (nHeight >= SURFACE_WALL) nHeight = 0;
            pTile->aHazard[bIndex].nHeight = nHeight;
            ++bIndex;
        } while ((int)bIndex < (int)pTile->bHazardCount);
    }
}

// PlaceTileScenery @ 0x00451cb0 -- __fastcall(ECX = RROB state, EDX = tile).
// This fills at most eight scenery slots for valid packed headers; every jittered slot consumes a random draw.
// FUNCTION: ROADRASH 0x00451cb0
void __fastcall PlaceTileScenery(struct SceneryState *pState, struct RoadTile *pTile)
{
    int nDistance, nRepeat, nX, nIndex;
    unsigned int nSide, nHalf;

    pTile->scenery.bCount = 0;
    if (!pState->pChunk) return;
    nDistance = pState->nTile - pState->nRunStart;
    nRepeat = pState->bRepeat;
    if (nRepeat > 0 && nDistance % (nRepeat + 1)) return;
    if ((pState->bShape & 0x3f) == 0x3f) return;
    if (!pState->bAlternate) nSide = pState->bSide;
    else if (nDistance & 1) nSide = pState->bSide;
    else nSide = 1 - pState->bSide;
    if (nSide) nX = pTile->anRoadEdge[0] - pState->nSpacing + 0xe0;
    else nX = pTile->anRoadEdge[1] + pState->nSpacing - 0xe0;
    pTile->scenery.bBoxCount = 0;
    pTile->scenery.pBoxes = 0;
    for (nIndex = 0; nIndex < pState->bLastSlot + 1; nIndex++) {
        pTile->scenery.anLane[nIndex] = nX;
        pTile->scenery.bSize = pState->bScale;
        pTile->scenery.bFlags = 0;
        if (pState->bMirror) pTile->scenery.bFlags = 1;
        if (!nSide) pTile->scenery.bFlags |= 2;
        pTile->scenery.bShape = pState->bShape;
        if (pState->bJitter) {
            if (nSide) {
                nHalf = (unsigned int)pState->nSpacing >> 1;
                nX -= nHalf + (unsigned int)GetRandomInt() % (pState->nSpacing - nHalf + 1);
            } else {
                nHalf = (unsigned int)pState->nSpacing >> 1;
                nX += nHalf + (unsigned int)GetRandomInt() % (pState->nSpacing - nHalf + 1);
            }
        } else if (nSide) nX -= pState->nSpacing;
        else nX += pState->nSpacing;
    }
    pTile->scenery.bCount = pState->bLastSlot + 1;
}

// AdvanceSceneryState @ 0x00451e20 -- __fastcall(ECX = RROB state, EDX = signed step).
// The record-bound comparisons are unsigned; running off either end stores the 0x3f marker.
// FUNCTION: ROADRASH 0x00451e20
void __fastcall AdvanceSceneryState(struct SceneryState *pState, int nStep)
{
    struct SceneryChunk *pChunk = pState->pChunk;
    int nOld, nPosition;
    unsigned int nTile;

    if (pChunk) {
        nOld = pState->nPosition >> 8;
        nPosition = pState->nPosition + nStep;
        pState->nPosition = nPosition;
        nTile = nPosition >> 8;
        if (nTile != (unsigned int)nOld) {
            pState->nTile = nTile;
            if (nStep > 0) {
                if ((unsigned int)pState->nRunEnd < nTile) {
                    if (pChunk->nCount - 1 <= pState->nIndex) {
                        pState->bShape = 0x3f;
                        return;
                    }
                    ParseSceneryRun(pState, ++pState->nIndex);
                    pState->nRunStart = pState->nPosition >> 8;
                    pState->nRunEnd = (pState->bRepeat + 1) * pState->bCount + (pState->nPosition >> 8);
                }
            } else if (nTile < (unsigned int)pState->nRunStart) {
                if (pState->nIndex <= 0) {
                    pState->bShape = 0x3f;
                    return;
                }
                ParseSceneryRun(pState, --pState->nIndex);
                pState->nRunEnd = pState->nPosition >> 8;
                pState->nRunStart = (-1 - (int)pState->bRepeat) * pState->bCount + (pState->nPosition >> 8);
            }
        }
    }
}

// RandomizeHazardRecords @ 0x00451ee0 -- __fastcall(ECX = hazard chunk).
// Keep the packed position and activation rolls separate; level-ineligible entries consume one roll.
// FUNCTION: ROADRASH 0x00451ee0
void __fastcall RandomizeHazardRecords(struct HazardChunk *pChunk)
{
    int nLevel;
    DWORD dwPacked;
    int nOffset;
    int nPosition = 0;
    BYTE bEligible;
    TileHazardRecord *pRecord;
    int nThreshold;
    int nSpread;
    int i = 0;

    if (pChunk->nCount > 0) {
        pRecord = (TileHazardRecord *)pChunk->adwRecord;
        do {
            dwPacked = pRecord->dwPacked;
            nPosition += (dwPacked & 0x7f000000) >> 24;
            nSpread = ((dwPacked & 0xf0000) >> 15) + 1;
            nOffset = GetRandomInt() % nSpread + nPosition;
            dwPacked = pRecord->dwPacked;
            nThreshold = (dwPacked & 0xf00000) >> 20;
            if ((dwPacked & 0x80000000) && (dwPacked & 0xf) >= 11) {
                nThreshold += (int)g_abLocalPlayer[PLAYER_LEVEL] - 4;
            } else {
                nThreshold += g_abLocalPlayer[PLAYER_LEVEL];
            }
            pRecord->dwPacked = (((DWORD)nOffset << 16) ^ dwPacked) & TILE_HAZARD_POSITION_MASK ^ dwPacked;
            bEligible = 1;
            nLevel = (pRecord->dwData & 0x7000) >> 12;
            if (nLevel > 0 && (int)g_abLocalPlayer[PLAYER_LEVEL] - nLevel != -1) bEligible = 0;
            if (!bEligible || GetRandomInt() % 10 > nThreshold) pRecord->dwPacked |= TILE_HAZARD_DISABLED;
            ++pRecord;
            i++;
        } while (i < pChunk->nCount);
    }
}

// SortHazardRecords @ 0x00451fc0 -- __fastcall(ECX = hazard chunk).
// Swap complete eight-byte records by the masked position, retaining flags and payloads.
// FUNCTION: ROADRASH 0x00451fc0
void __fastcall SortHazardRecords(struct HazardChunk *pChunk)
{
    TileHazardRecord *pFirst;
    int j;
    int nNext;
    int i = 0;
    TileHazardRecord *pNext;
    TileHazardRecord temp;

    if (pChunk->nCount - 1 > 0) {
        do {
            nNext = i + 1;
            j = nNext;
            if (j < pChunk->nCount) {
                pNext = (TileHazardRecord *)pChunk->adwRecord + j;
                pFirst = (TileHazardRecord *)pChunk->adwRecord + i;
                do {
                    if ((pNext->dwPacked & TILE_HAZARD_POSITION_MASK) < (pFirst->dwPacked & TILE_HAZARD_POSITION_MASK)) {
                        temp = *pFirst;
                        *pFirst = *pNext;
                        *pNext = temp;
                    }
                    pNext++;
                    j++;
                } while (j < pChunk->nCount);
            }
            i = nNext;
        } while (i < pChunk->nCount - 1);
    }
}

// PrepareHazardRecords @ 0x00452040 -- __fastcall(ECX = hazard chunk or null).
// FUNCTION: ROADRASH 0x00452040
void __fastcall PrepareHazardRecords(struct HazardChunk *pChunk)
{
    if (pChunk) {
        RandomizeHazardRecords(pChunk);
        SortHazardRecords(pChunk);
    }
}

// InitHazardState @ 0x00452060 -- __fastcall(ECX = state, EDX = RHZD), stack = length, start.
// FUNCTION: ROADRASH 0x00452060
void __fastcall InitHazardState(struct HazardState *pState, struct HazardChunk *pChunk, int nLength, BYTE bStart)
{
    pState->pChunk = pChunk;
    if (pChunk) {
        if (bStart) {
            pState->nIndex = 0;
            pState->nPosition = 0;
        } else {
            pState->nIndex = pChunk->nCount - 1;
            pState->nPosition = (nLength - 1) * 256;
        }
    }
}

// CreateHazardState @ 0x004520a0 -- __fastcall(ECX = optional 0x28-byte state, EDX = RHZD).
// FUNCTION: ROADRASH 0x004520a0
struct HazardState *__fastcall CreateHazardState(struct HazardState *pState, struct HazardChunk *pChunk)
{
    struct HazardState *pResult = pState;

    if (!pState) pResult = (struct HazardState *)PoolAlloc(sizeof(struct HazardState));
    if (pResult) InitHazardState(pResult, pChunk, 0, 1);
    return pResult;
}

// A record's lane offset: twelve bits in dwData, signed by TILE_HAZARD_LANE_SIGN.
#define TILE_HAZARD_LANE_MASK 0xfff
#define TILE_HAZARD_LANE_SIGN 0x800

// PlaceTileHazards @ 0x004520d0 -- __fastcall(ECX = RHZD cursor, EDX = tile).
// Spawn records become disabled in-place after dispatch. Box records saturate the
// tile count at two; their nHeight is left to SetSceneryAndHazardHeights. The table is
// walked by position, not by its advertised count, once the initial index is valid.
// FUNCTION: ROADRASH 0x004520d0
void __fastcall PlaceTileHazards(struct HazardState *pState, struct RoadTile *pTile)
{
    struct HazardChunk *pTable;
    TileHazardRecord *pRecord;
    struct TileHazard *pBox;
    BYTE bCount;
    DWORD dwPacked, dwWidth, dwRandom;
    int nPosition, nIndex, nLane;

    pTile->bHazardCount = 0;
    pTable = pState->pChunk;
    if (!pTable) return;
    nPosition = pState->nPosition >> 8;
    nIndex = pState->nIndex;
    if (nIndex < 0 || nIndex >= pTable->nCount) return;
    pRecord = (TileHazardRecord *)pTable->adwRecord + nIndex;
    while (pRecord && ((pRecord->dwPacked & TILE_HAZARD_POSITION_MASK) >> 16) == (DWORD)nPosition) {
        dwPacked = pRecord->dwPacked;
        if ((dwPacked & TILE_HAZARD_DISABLED) != TILE_HAZARD_DISABLED) {
            if (dwPacked & TILE_HAZARD_SPAWN) {
                dwPacked = pRecord->dwData;
                if (dwPacked & TILE_HAZARD_LANE_SIGN) nLane = dwPacked | ~TILE_HAZARD_LANE_MASK;
                else nLane = dwPacked & TILE_HAZARD_LANE_MASK;
                nLane = (pTile->nCenter + nLane) * 256;
                dwPacked = (dwPacked & 0xff0000) >> 14;
                dwWidth = dwPacked * 2;
                dwRandom = GetRandomInt();
                nLane = nLane - dwWidth + dwRandom % (dwWidth * 2 + 1);
                SpawnHazardActor(pRecord->dwPacked & 15, (pRecord->dwPacked >> 8) & 255,
                                 nLane, pRecord->dwData >> 24, pTile);
                pRecord->dwPacked |= TILE_HAZARD_DISABLED;
            } else {
                pBox = &pTile->aHazard[pTile->bHazardCount];
                bCount = pTile->bHazardCount++;
                if (bCount >= TILE_HAZARD_BOX_LIMIT) {
                    ++pRecord;
                    pTile->bHazardCount = TILE_HAZARD_BOX_LIMIT;
                    continue;
                }
                nLane = pRecord->dwData;
                if (nLane & TILE_HAZARD_LANE_SIGN) nLane |= ~TILE_HAZARD_LANE_MASK;
                else nLane &= TILE_HAZARD_LANE_MASK;
                pBox->bFlags = 0;
                if (pRecord->dwPacked & 0x80) pBox->bFlags = 1;
                if (nLane > 0) pBox->bFlags |= 2;
                pBox->nLane = pTile->nCenter + nLane;
                pBox->bShape = (BYTE)(pRecord->dwPacked >> 8);
                pBox->bKind = (BYTE)pRecord->dwPacked & 15;
                pBox->bBoxCount = 0;
                pBox->pBoxes = 0;
            }
        }
        ++pRecord;
    }
}

// AdvanceHazardState @ 0x00452230 -- __fastcall(ECX = RHZD state, EDX = signed step).
// The packed distance is unsigned and excludes bit 31; the forward index may reach count.
// FUNCTION: ROADRASH 0x00452230
void __fastcall AdvanceHazardState(struct HazardState *pState, int nStep)
{
    unsigned int nTile = pState->nPosition + nStep;
    struct HazardChunk *pChunk;
    TileHazardRecord *pRecord;
    int nIndex;

    pChunk = pState->pChunk;
    pState->nPosition = nTile;
    if (pChunk) {
        nTile = (int)nTile >> 8;
        nIndex = pState->nIndex;
        pRecord = (TileHazardRecord *)pChunk->adwRecord + nIndex;
        if (nStep <= 0) {
            if (nStep < 0 && nIndex) {
                while (nTile < ((pRecord->dwPacked & TILE_HAZARD_POSITION_MASK) >> 16)) {
                    nIndex = pState->nIndex - 1;
                    --pRecord;
                    pState->nIndex = nIndex;
                    if (!nIndex) return;
                }
            }
        } else if (nIndex < pChunk->nCount) {
            do {
                if (nTile <= ((pRecord->dwPacked & TILE_HAZARD_POSITION_MASK) >> 16)) return;
                nIndex = pState->nIndex;
                ++pRecord;
                pState->nIndex = nIndex + 1;
            } while (nIndex + 1 < pChunk->nCount);
        }
    }
}

// InitResidencyState @ 0x004522a0 -- __fastcall(ECX = state, EDX = RRSM), stack = position.
// A nonzero position selects the last record, irrespective of its sign.
// FUNCTION: ROADRASH 0x004522a0
void __fastcall InitResidencyState(struct ResidencyState *pState, struct ResidencyChunk *pChunk, int nPosition)
{
    pState->pChunk = pChunk;
    if (pChunk) {
        if (!nPosition) pState->nIndex = 0;
        else pState->nIndex = pChunk->nCount - 1;
        pState->nPosition = nPosition;
        pState->nTile = nPosition >> 8;
    }
}

// CreateResidencyState @ 0x004522d0 -- __fastcall(ECX = optional 0x14-byte state, EDX = RRSM), stack = forward.
// FUNCTION: ROADRASH 0x004522d0
struct ResidencyState *__fastcall CreateResidencyState(struct ResidencyState *pState, struct ResidencyChunk *pChunk, BYTE bForward)
{
    struct ResidencyState *pResult = pState;

    if (!pState) pResult = (struct ResidencyState *)PoolAlloc(sizeof(struct ResidencyState));
    if (pResult) {
        InitResidencyState(pResult, pChunk, 0);
        pResult->bForward = bForward;
    }
    return pResult;
}

enum {
    TRIGGER_FORWARD = 1, TRIGGER_REVERSE = 2,
    TRIGGER_FORWARD_PREPARED = 3, TRIGGER_REVERSE_PREPARED = 4,
    MAF_REQUEST_PREPARE = 1
};
int __fastcall LoadMafBankSync(int nFamily, int nBank);
void __fastcall PostMafBankRequest(int nFamily, int nBank, int nKind);

// ProcessResidencyTriggers @ 0x00452310 -- __fastcall(ECX = RRSM state, DL = camera advancing).
// The forward strip prepares and loads its triggers' banks while advancing, the reverse strip its own while reversing.
// FUNCTION: ROADRASH 0x00452310
void __fastcall ProcessResidencyTriggers(struct ResidencyState *pState, BYTE bAdvancing)
{
    int nLast;
    // Retail keeps the forward flag in the low byte of a dword slot.
    int bStripForward;
    int nBoundary;
    int nLookahead;
    struct ResidencyChunk *pChunk = pState->pChunk;
    struct ResidencyRecord *pRecord;
    BYTE bContinue;

    if (!pChunk) return;
    *(BYTE *)&bStripForward = pState->bForward;
    if (*(BYTE *)&bStripForward) {
        nBoundary = pChunk->bForwardLead + pState->nTile - 0x58;
        nLookahead = nBoundary + g_nMafPrefetchMargin * 2;
    } else {
        nBoundary = pState->nTile + 0x28;
        nLookahead = nBoundary - g_nMafPrefetchMargin / 4;
    }
    if (bAdvancing) {
        pRecord = &pChunk->aRecords[pState->nIndex];
        nLast = pChunk->nCount - 1;
        bContinue = 1;
        if (!*(BYTE *)&bStripForward) {
            while (pRecord->nTile <= nBoundary && bContinue) {
                if (pState->nIndex < nLast) {
                    ++pState->nIndex;
                    ++pRecord;
                } else bContinue = 0;
            }
        } else {
            while (pRecord->nTile <= nLookahead && bContinue) {
                bContinue = 0;
                if (!pState->bForward || !g_bTrackWalkCompleted) {
                    bContinue = 1;
                } else {
                    if (pRecord->bState == TRIGGER_FORWARD) {
                        PostMafBankRequest(pRecord->dwFamily & 0xffff, pRecord->bBank, MAF_REQUEST_PREPARE);
                        pRecord->bState = TRIGGER_FORWARD_PREPARED;
                    }
                    if (pRecord->nTile <= nBoundary) {
                        if (pRecord->bState == TRIGGER_FORWARD_PREPARED) {
                            if (g_bTileRenderingInitialized) {
                                PostMafBankRequest(pRecord->dwFamily & 0xffff, pRecord->bBank, MAF_REQUEST_LOAD);
                                pRecord->bState = TRIGGER_FORWARD;
                            } else {
                                LoadMafBankSync(pRecord->dwFamily & 0xffff, pRecord->bBank);
                                pRecord->bState = TRIGGER_FORWARD;
                            }
                            bContinue = 1;
                        } else if (pRecord->bState != TRIGGER_FORWARD) bContinue = 1;
                    }
                }
                if (bContinue) {
                    if (pState->nIndex < nLast) {
                        ++pState->nIndex;
                        ++pRecord;
                    } else bContinue = 0;
                }
            }
        }
    } else {
        pRecord = &pChunk->aRecords[pState->nIndex];
        bContinue = 1;
        if (*(BYTE *)&bStripForward) {
            while (pRecord->nTile >= nBoundary && bContinue) {
                if (pState->nIndex > 0) {
                    --pState->nIndex;
                    --pRecord;
                } else bContinue = 0;
            }
        } else {
            while (pRecord->nTile >= nLookahead && bContinue) {
                bContinue = 0;
                if (!pState->bForward && g_bTrackWalkCompleted) {
                    if (pRecord->bState == TRIGGER_REVERSE) {
                        PostMafBankRequest(pRecord->dwFamily & 0xffff, pRecord->bBank, MAF_REQUEST_PREPARE);
                        pRecord->bState = TRIGGER_REVERSE_PREPARED;
                    }
                    if (pRecord->nTile < nBoundary) return;
                    if (pRecord->bState == TRIGGER_REVERSE_PREPARED) {
                        PostMafBankRequest(pRecord->dwFamily & 0xffff, pRecord->bBank, MAF_REQUEST_LOAD);
                        pRecord->bState = TRIGGER_REVERSE;
                        bContinue = 1;
                    } else if (pRecord->bState != TRIGGER_REVERSE) bContinue = 1;
                } else bContinue = 1;
                if (bContinue) {
                    if (pState->nIndex > 0) {
                        --pState->nIndex;
                        --pRecord;
                    } else bContinue = 0;
                }
            }
        }
    }
}

// TileResidencyStub @ 0x00452570 -- __cdecl; retail is a single RET. SetupTileRendering calls it with
// ECX = the strip channel's residency state, between placing the tile's scenery and reading its curve.
// FUNCTION: ROADRASH 0x00452570
void TileResidencyStub(void) {}

// AdvanceResidencyState @ 0x00452580 -- __fastcall(ECX = RRSM state, EDX = signed step).
// FUNCTION: ROADRASH 0x00452580
void __fastcall AdvanceResidencyState(struct ResidencyState *pState, int nStep)
{
    int nOld = pState->nTile;
    int nPosition = pState->nPosition + nStep;

    pState->nPosition = nPosition;
    pState->nTile = nPosition >> 8;
    if (nOld != pState->nTile && pState->pChunk) {
        if (nStep > 0) {
            ProcessResidencyTriggers(pState, 1);
            return;
        }
        if (nStep < 0) ProcessResidencyTriggers(pState, 0);
    }
}

// FindFinishTile @ 0x004525c0 -- __fastcall(ECX = event chunk or null), finish tile in EAX.
// The finish event's level byte is signed, but the player's zero-based level is unsigned.
// FUNCTION: ROADRASH 0x004525c0
int __fastcall FindFinishTile(struct EventChunk *pChunk)
{
    struct EventRecord *pRecord;
    int nRemaining;

    if (!pChunk) return 0;
    pRecord = pChunk->aRecords;
    nRemaining = pChunk->nCount;
    while (nRemaining > 0) {
        if (pRecord->bType == TILE_EVENT_FINISH &&
            (signed char)pRecord->bParam0 - (int)g_abLocalPlayer[PLAYER_LEVEL] == 1) {
            return pRecord->nStart;
        }
        pRecord++;
        nRemaining--;
    }
    return 0;
}

// InitEventState @ 0x00452610 -- __fastcall(ECX = state, EDX = RSEC), stack = start flag.
// FUNCTION: ROADRASH 0x00452610
void __fastcall InitEventState(struct EventState *pState, struct EventChunk *pChunk, BYTE bStart)
{
    pState->pChunk = pChunk;
    if (pChunk) {
        if (bStart) {
            pState->nPosition = 0;
            pState->nIndex = 0;
        } else {
            pState->nPosition = pChunk->nLength << 8;
            pState->nIndex = pChunk->nCount - 1;
        }
        pState->pRecord = &pChunk->aRecords[pState->nIndex];
    }
}

// CreateEventState @ 0x00452660 -- __fastcall(ECX = optional 0x14-byte state, EDX = RSEC).
// FUNCTION: ROADRASH 0x00452660
struct EventState *__fastcall CreateEventState(struct EventState *pState, struct EventChunk *pChunk)
{
    struct EventState *pResult = pState;

    if (!pState) pResult = (struct EventState *)PoolAlloc(sizeof(struct EventState));
    if (pResult) InitEventState(pResult, pChunk, 1);
    return pResult;
}

// AdvanceEventState @ 0x00452690 -- __fastcall(ECX = RSEC state, EDX = signed step).
// Only the low byte of the active event field is written, and each call crosses at most one record.
// FUNCTION: ROADRASH 0x00452690
void __fastcall AdvanceEventState(struct EventState *pState, int nStep)
{
    int nPosition = pState->nPosition + nStep;
    int nTile = nPosition >> 8;
    int nCount;
    struct EventRecord *pRecord;

    if (pState->pChunk) {
        nCount = pState->pChunk->nCount;
        if (nCount > 1) {
            if (nStep > 0) {
                if (pState->nIndex < nCount - 1 && pState->pRecord[1].nStart <= nTile) {
                    pState->pRecord++;
                    ++pState->nIndex;
                }
            } else if (nStep < 0 && pState->nIndex > 0 && nTile < pState->pRecord->nStart) {
                --pState->nIndex;
                pState->pRecord--;
            }
        }
        pRecord = pState->pRecord;
        if (pRecord->nStart <= nTile && nTile <= pRecord->nEnd) {
            *(BYTE *)&pState->nType = pRecord->bType + 1;
            pState->nPosition = nPosition;
            return;
        }
        *(BYTE *)&pState->nType = 0;
    }
    pState->nPosition = nPosition;
}

// GetEventFlags @ 0x00452710 -- __fastcall(ECX = RSEC state), boundary/profile flags in EAX.
// Type overrides precede endpoint checks, and the end test precedes the start test for zero-length records.
// FUNCTION: ROADRASH 0x00452710
DWORD __fastcall GetEventFlags(struct EventState *pState)
{
    enum { TILE_EVENT_END = 0x80000000 }; // the ring code's, below; one shared definition moves this function
    int nStart;
    int nMiddle;
    char bType;
    int nTile;
    int nEnd;
    DWORD dwHalf;

    if (!pState->pChunk) return 0;
    nTile = pState->nPosition >> 8;
    nStart = pState->pRecord->nStart;
    if (nTile >= nStart) {
        nEnd = pState->pRecord->nEnd;
        if (nTile <= nEnd) {
            bType = (char)pState->nType;
            if (bType == TILE_EVENT_TYPE_TUNNEL) return TILE_EVENT_TUNNEL;
            if (bType == TILE_EVENT_TYPE_RAILED) return 0;
            if (bType == TILE_EVENT_TYPE_FINISH) return 0;
            if (nTile == nEnd) return (DWORD)TILE_EVENT_END;
            if (nTile == nStart) return TILE_EVENT_START;
            if (nEnd - nTile == 1) return TILE_EVENT_BEFORE_END;
            if (bType == TILE_EVENT_TYPE_LIGHTS) {
                dwHalf = nEnd - nTile < nTile - nStart + 1;
                nMiddle = nEnd - nTile * 2 + nStart;
                if (nMiddle == 1 || nMiddle == 0) dwHalf = 2;
            } else dwHalf = 1;
            return dwHalf + TILE_EVENT_INTERIOR;
        }
    }
    return 0;
}

// GetEventData @ 0x004527d0 -- __fastcall(ECX = RSEC state, EDX = type output), stack = three byte outputs.
// FUNCTION: ROADRASH 0x004527d0
void __fastcall GetEventData(struct EventState *pState, BYTE *pType, BYTE *pParam0, BYTE *pParam1, BYTE *pParam2)
{
    if (!pState->pChunk) {
        *pType = 0;
        *pParam0 = 0;
        *pParam1 = 0;
        *pParam2 = 0;
        return;
    }
    *pType = (BYTE)pState->nType;
    *pParam0 = pState->pRecord->bParam0;
    *pParam1 = pState->pRecord->bParam1;
    *pParam2 = pState->pRecord->bParam2;
}

// InitLaneState @ 0x00452820 -- __fastcall(ECX = state, EDX = RLAN), stack = start flag.
// Endpoint bytes expand to 16.16 values; the last record supplies the total length.
// FUNCTION: ROADRASH 0x00452820
void __fastcall InitLaneState(struct LaneState *pState, struct LaneChunk *pChunk, BYTE bStart)
{
    struct LaneRecord *pRecord;

    pState->pChunk = pChunk;
    if (pChunk) {
        if (bStart) {
            pRecord = pChunk->aRecords;
            pState->nIndex = 0;
            pState->pRecord = pRecord;
            pState->anLanes[0] = (int)pRecord->abStart[0] << 16;
            pState->anLanes[1] = (int)pRecord->abStart[1] << 16;
            pState->nPosition = 0;
        } else {
            pState->nIndex = pChunk->nCount - 1;
            pRecord = &pChunk->aRecords[pState->nIndex];
            pState->pRecord = pRecord;
            pState->anLanes[0] = (int)pRecord->abEnd[0] << 16;
            pState->anLanes[1] = (int)pRecord->abEnd[1] << 16;
            pState->nPosition = pRecord->nEnd << 8;
        }
        if (bStart) pRecord = &pChunk->aRecords[pChunk->nCount - 1];
        pState->nLength = pRecord->nEnd << 8;
    }
}

// CreateLaneState @ 0x004528c0 -- __fastcall(ECX = optional 0x1c-byte state, EDX = RLAN).
// FUNCTION: ROADRASH 0x004528c0
struct LaneState *__fastcall CreateLaneState(struct LaneState *pState, struct LaneChunk *pChunk)
{
    struct LaneState *pResult = pState;

    if (!pState) pResult = (struct LaneState *)PoolAlloc(sizeof(struct LaneState));
    if (pResult) InitLaneState(pResult, pChunk, 1);
    return pResult;
}

// GetLaneCounts @ 0x004528f0 -- __fastcall(ECX = RLAN state, EDX = left output), stack = right output.
// FUNCTION: ROADRASH 0x004528f0
void __fastcall GetLaneCounts(struct LaneState *pState, int *pLeft, int *pRight)
{
    if (!pState->pChunk) {
        *pLeft = 0x200;
        *pRight = 0x200;
        return;
    }
    *pLeft = pState->anLanes[0] >> 8;
    *pRight = pState->anLanes[1] >> 8;
}

// AdvanceLaneState @ 0x00452920 -- __fastcall(ECX = RLAN state, EDX = signed step).
// Crossing a record changes only the cursor; endpoint snaps and delta integration are separate cases.
// FUNCTION: ROADRASH 0x00452920
void __fastcall AdvanceLaneState(struct LaneState *pState, int nStep)
{
    int nOld = pState->nPosition >> 8;
    int nPosition = pState->nPosition + nStep;
    struct LaneRecord *pRecord;

    pState->nPosition = nPosition;
    if (pState->pChunk) {
        nPosition >>= 8;
        if (nPosition != nOld) {
            if (nStep > 0) {
                pRecord = pState->pRecord;
                if (nPosition > pRecord->nEnd) {
                    if (pRecord[1].nStart == nPosition) {
                        pState->pRecord = pRecord + 1;
                        ++pState->nIndex;
                    }
                } else if (nPosition < pRecord->nEnd) {
                    pState->anLanes[0] += pRecord->anStep[0];
                    pState->anLanes[1] += pRecord->anStep[1];
                } else {
                    pState->anLanes[0] = (int)pRecord->abEnd[0] << 16;
                    pState->anLanes[1] = (int)pRecord->abEnd[1] << 16;
                }
            } else if (nStep < 0) {
                pRecord = pState->pRecord;
                if (nPosition < pRecord->nEnd) {
                    if (pRecord->nStart < nPosition) {
                        pState->anLanes[0] -= pRecord->anStep[0];
                        pState->anLanes[1] -= pRecord->anStep[1];
                    } else if (pRecord->nStart == nPosition) {
                        pState->anLanes[0] = (int)pRecord->abStart[0] << 16;
                        pState->anLanes[1] = (int)pRecord->abStart[1] << 16;
                    } else {
                        pState->pRecord = pRecord - 1;
                        --pState->nIndex;
                    }
                }
            }
        }
    }
}

// RSLD shoulder-state initialization, queries and advancement, 0x00452a00..0x00452b70.

// InitShoulderState @ 0x00452a00 -- __fastcall(ECX = state, EDX = RSLD), stack = start flag.
// Four endpoint values, two widths and two heights, share each 0x24-byte record.
// FUNCTION: ROADRASH 0x00452a00
void __fastcall InitShoulderState(struct ShoulderState *pState, struct ShoulderChunk *pChunk, BYTE bStart)
{
    struct ShoulderRecord *pRecord;

    pState->pChunk = pChunk;
    if (pChunk) {
        if (bStart) {
            pRecord = pChunk->aRecords;
            pState->nIndex = 0;
            pState->pRecord = pRecord;
            pState->anWidth[0] = (int)pRecord->abStartWidth[0] << 16;
            pState->anWidth[1] = (int)pRecord->abStartWidth[1] << 16;
            pState->anHeight[0] = (int)pRecord->abStartHeight[0] << 16;
            pState->anHeight[1] = (int)pRecord->abStartHeight[1] << 16;
            pState->nPosition = 0;
        } else {
            pState->nIndex = pChunk->nCount - 1;
            pRecord = &pChunk->aRecords[pState->nIndex];
            pState->pRecord = pRecord;
            pState->anWidth[0] = (int)pRecord->abEndWidth[0] << 16;
            pState->anWidth[1] = (int)pRecord->abEndWidth[1] << 16;
            pState->anHeight[0] = (int)pRecord->abEndHeight[0] << 16;
            pState->anHeight[1] = (int)pRecord->abEndHeight[1] << 16;
            pState->nPosition = pRecord->nEnd << 8;
        }
        if (bStart) pRecord = &pChunk->aRecords[pChunk->nCount - 1];
        pState->nLength = pRecord->nEnd << 8;
    }
}

// CreateShoulderState @ 0x00452ad0 -- __fastcall(ECX = optional 0x24-byte state, EDX = RSLD).
// FUNCTION: ROADRASH 0x00452ad0
struct ShoulderState *__fastcall CreateShoulderState(struct ShoulderState *pState, struct ShoulderChunk *pChunk)
{
    struct ShoulderState *pResult = pState;

    if (!pState) pResult = (struct ShoulderState *)PoolAlloc(sizeof(struct ShoulderState));
    if (pResult) InitShoulderState(pResult, pChunk, 1);
    return pResult;
}

// GetShoulderData @ 0x00452b00 -- __fastcall(ECX = RSLD state, EDX = width pair), stack = heights, edge sprites.
// Retail falls through after zeroing the outputs for a null chunk; the record pointer must still be valid.
// FUNCTION: ROADRASH 0x00452b00
void __fastcall GetShoulderData(struct ShoulderState *pState, int *pWidths, int *pHeights, BYTE *pEdgeSprite)
{
    if (!pState->pChunk) {
        pWidths[0] = 0;
        pWidths[1] = 0;
        pHeights[0] = 0;
        pHeights[1] = 0;
        pEdgeSprite[0] = 0;
        pEdgeSprite[1] = 0;
    }
    pWidths[0] = pState->anWidth[0] >> 16;
    pWidths[1] = pState->anWidth[1] >> 16;
    pHeights[0] = pState->anHeight[0] >> 16;
    pHeights[1] = pState->anHeight[1] >> 16;
    pEdgeSprite[0] = pState->pRecord->abEdgeSprite[0];
    pEdgeSprite[1] = pState->pRecord->abEdgeSprite[1];
}

// AdvanceShoulderState @ 0x00452b70 -- __fastcall(ECX = RSLD state, EDX = signed step).
// Four independent 16.16 values, two widths and two heights, share the same one-record transition rules.
// FUNCTION: ROADRASH 0x00452b70
void __fastcall AdvanceShoulderState(struct ShoulderState *pState, int nStep)
{
    int nOld = pState->nPosition >> 8;
    int nPosition = pState->nPosition + nStep;
    struct ShoulderRecord *pRecord;

    pState->nPosition = nPosition;
    if (pState->pChunk) {
        nPosition >>= 8;
        if (nPosition != nOld) {
            if (nStep > 0) {
                pRecord = pState->pRecord;
                if (nPosition > pRecord->nEnd) {
                    if (pRecord[1].nStart == nPosition) {
                        pState->pRecord = pRecord + 1;
                        ++pState->nIndex;
                    }
                } else if (nPosition < pRecord->nEnd) {
                    pState->anWidth[0] += pRecord->anStep[0];
                    pState->anWidth[1] += pRecord->anStep[1];
                    pState->anHeight[0] += pRecord->anStep[2];
                    pState->anHeight[1] += pRecord->anStep[3];
                } else {
                    pState->anWidth[0] = (int)pRecord->abEndWidth[0] << 16;
                    pState->anWidth[1] = (int)pRecord->abEndWidth[1] << 16;
                    pState->anHeight[0] = (int)pRecord->abEndHeight[0] << 16;
                    pState->anHeight[1] = (int)pRecord->abEndHeight[1] << 16;
                }
            } else if (nStep < 0) {
                pRecord = pState->pRecord;
                if (nPosition < pRecord->nEnd) {
                    if (pRecord->nStart < nPosition) {
                        pState->anWidth[0] -= pRecord->anStep[0];
                        pState->anWidth[1] -= pRecord->anStep[1];
                        pState->anHeight[0] -= pRecord->anStep[2];
                        pState->anHeight[1] -= pRecord->anStep[3];
                    } else if (nPosition == pRecord->nStart) {
                        pState->anWidth[0] = (int)pRecord->abStartWidth[0] << 16;
                        pState->anWidth[1] = (int)pRecord->abStartWidth[1] << 16;
                        pState->anHeight[0] = (int)pRecord->abStartHeight[0] << 16;
                        pState->anHeight[1] = (int)pRecord->abStartHeight[1] << 16;
                    } else {
                        pState->pRecord = pRecord - 1;
                        --pState->nIndex;
                    }
                }
            }
        }
    }
}

enum { SCROLL_CONTINUE, SCROLL_REBOUND, SCROLL_FORK, SCROLL_END };

// BindChannelNode @ 0x00452cb0 -- __fastcall(ECX = channel, EDX = course node), stack = start flag.
// Reload the node's SGS pointer between stream calls, matching the retail binding order.
// FUNCTION: ROADRASH 0x00452cb0
void __fastcall BindChannelNode(struct StripChannel *pState, struct TileNode *pNode, BYTE bStart)
{
    pState->pNode = pNode;
    if (bStart) pState->nPosition = 0;
    else pState->nPosition = pNode->nLength << 8;
    InitPathState(&pState->path, pNode->pSegment->pPath, bStart);
    InitLaneState(&pState->lane, pNode->pSegment->pLanes, bStart);
    InitSceneryState(&pState->scenery, pNode->pSegment->pScenery, bStart);
    InitResidencyState(&pState->residency, pNode->pSegment->pResidency, pState->nPosition);
    InitTileTypeState(&pState->tileType, pNode->pSegment->pTileType, pState->nPosition);
    InitEventState(&pState->event, pNode->pSegment->pEvents, bStart);
    InitShoulderState(&pState->shoulder, pNode->pSegment->pShoulders, bStart);
    InitHazardState(&pState->hazard, pNode->pSegment->pHazards, pNode->pSegment->nLength, bStart);
}

// InitStripChannel @ 0x00452d70 -- __fastcall(ECX = channel, EDX = optional node), stack = channel id, forward.
// Construct embedded states in place; this is intentionally not a whole-buffer clear.
// FUNCTION: ROADRASH 0x00452d70
void __fastcall InitStripChannel(struct StripChannel *pState, struct TileNode *pNode, int nChannel, BYTE bForward)
{
    pState->nChannel = nChannel;
    pState->nCenter = 0;
    pState->nPosition = 0;
    pState->pNode = 0;
    CreateLaneState(&pState->lane, 0);
    CreateSceneryState(&pState->scenery, 0);
    CreateResidencyState(&pState->residency, 0, bForward);
    CreatePathState(&pState->path, 0);
    CreateEventState(&pState->event, 0);
    CreateShoulderState(&pState->shoulder, 0);
    CreateTileTypeState(&pState->tileType, 0);
    CreateHazardState(&pState->hazard, 0);
    if (pNode) BindChannelNode(pState, pNode, 1);
}

// AdvanceStripChannel @ 0x00452e10 -- __fastcall(ECX = strip channel, EDX = signed step).
// Reverse rebinding discards the overshoot and applies minus the old channel position.
// FUNCTION: ROADRASH 0x00452e10
int __fastcall AdvanceStripChannel(struct StripChannel *pState, int nStep)
{
    int nResult = SCROLL_CONTINUE;
    int nPosition = pState->nPosition + nStep;
    struct TileNode *pNode = pState->pNode;
    struct TileNode *pNext;
    int nOld;

    if (nPosition >= pNode->nLength * 256) {
        pNext = pNode->apLink[0];
        if (!pNext) return SCROLL_END;
        switch (pNext->nType) {
        case 0: break;
        case 1: return SCROLL_FORK;
        case 2: return SCROLL_FORK;
        default: return SCROLL_END;
        }
        nPosition -= pNode->nLength * 256;
        nStep = nPosition;
        BindChannelNode(pState, pNext, 1);
        nResult = SCROLL_REBOUND;
    } else if (nPosition < 0) {
        pNext = pNode->apLink[1];
        if (!pNext) return SCROLL_END;
        switch (pNext->nType) {
        case 0: break;
        case 1: return SCROLL_FORK;
        case 2: return SCROLL_FORK;
        default: return SCROLL_END;
        }
        nOld = pState->nPosition;
        BindChannelNode(pState, pNext, 0);
        nStep = -nOld;
        nPosition = pState->pNode->nLength * 256 + nStep;
        nResult = SCROLL_REBOUND;
    }
    pState->nPosition = nPosition;
    AdvanceLaneState(&pState->lane, nStep);
    AdvanceSceneryState(&pState->scenery, nStep);
    AdvanceResidencyState(&pState->residency, nStep);
    AdvancePathState(&pState->path, nStep);
    AdvanceEventState(&pState->event, nStep);
    AdvanceShoulderState(&pState->shoulder, nStep);
    AdvanceTileTypeState(&pState->tileType, nStep);
    AdvanceHazardState(&pState->hazard, nStep);
    return nResult;
}

// CreateStrip @ 0x00452f50 -- __fastcall(ECX = optional 0x410-byte strip, EDX = node), stack = forward.
// Both channels are initialized; only aChannels[0] is initially bound to the node.
// FUNCTION: ROADRASH 0x00452f50
struct TileStrip *__fastcall CreateStrip(struct TileStrip *pStrip, struct TileNode *pNode, BYTE bForward)
{
    if (!pStrip) pStrip = (struct TileStrip *)PoolAlloc(sizeof(struct TileStrip));
    if (pStrip) {
        pStrip->nPosition = 0;
        pStrip->bForkEvent = 0;
        pStrip->bForward = bForward;
        pStrip->nChannels = 1;
        pStrip->nActive = 0;
        pStrip->bBranchLatched = 0;
        pStrip->bCollapsePending = 0;
        pStrip->pFork = 0;
        pStrip->anBranch[0] = 0;
        pStrip->anBranch[1] = 0;
        pStrip->nBranchSpread = 0;
        pStrip->nBranchGap = 0;
        InitStripChannel(&pStrip->aChannels[0], 0, 0, bForward);
        InitStripChannel(&pStrip->aChannels[1], 0, 1, bForward);
        BindChannelNode(&pStrip->aChannels[0], pNode, 1);
    }
    return pStrip;
}

// CollapseStripFork @ 0x00452fd0 -- __fastcall(ECX = strip); g_bForkBranchLatched gates the whole collapse.
// FUNCTION: ROADRASH 0x00452fd0
void __fastcall CollapseStripFork(struct TileStrip *pStrip)
{
    if (g_bForkBranchLatched) {
        pStrip->bCollapsePending = 0;
        pStrip->bBranchLatched = 0;
        pStrip->nChannels = 1;
        if (pStrip->nActive) memcpy(&pStrip->aChannels[0], &pStrip->aChannels[1], STRIP_CHANNEL_SIZE);
        pStrip->nActive = 0;
        pStrip->pFork = 0;
    }
}

// SetForkBranchLatched @ 0x00453020 -- __fastcall(ECX = unused strip, DL = flag).
// FUNCTION: ROADRASH 0x00453020
void __fastcall SetForkBranchLatched(struct TileStrip *pStrip, BYTE bSet)
{
    (void)pStrip;
    g_bForkBranchLatched = bSet;
}

void __fastcall SendForkCommand(int nBranch, int nPosition, BYTE bForward);

typedef struct StripLink {
    struct TileNode *pNode;  // 0x00
    int nPosition;           // 0x04
} StripLink;

// AdvanceTileStrip @ 0x00453030 -- __fastcall(ECX = strip, EDX = signed step), status in AL.
// Each fork crossing (a split or a merge, either way) and each re-entry into a span from its snapshot keeps its own order of field stores and channel copies; do not merge the arms.
// FUNCTION: ROADRASH 0x00453030
BYTE __fastcall AdvanceTileStrip(struct TileStrip *pStrip, int nStep)
{
    StripLink link;
    int nBase;
    struct TileNode *pFork;
    int nCurveB, nRight, nAdjust, nActive, nOld, nCrossed, nNext, nCurveA;
    struct ForkSnapshot *pSnapshot;
    int nUnused, nLeft, nNewLeft, nNewRight;

    if (!nStep) return 0;
    nOld = pStrip->nPosition;
    nNext = nOld + nStep;
    nCrossed = (nNext ^ nOld) & ~255;
    if (nCrossed) pStrip->bForkEvent = FORK_EVENT_NONE;
    if (pStrip->nChannels == 2 && nStep < 0 && nCrossed) {
        GetPathCurveAndGrade(&pStrip->aChannels[0].path, &nCurveA, &nUnused);
        GetPathCurveAndGrade(&pStrip->aChannels[1].path, &nCurveB, &nUnused);
        pStrip->nBranchSpread = pStrip->nBranchSpread - nCurveB + nCurveA;
        pStrip->nBranchGap -= pStrip->nBranchSpread;
    }
    // AdvanceStripChannel: 0 still on its node, 1 rebound to the next road node, 2 at a split or merge, 3 at the end.
    switch (AdvanceStripChannel(&pStrip->aChannels[pStrip->nActive], nStep)) {
    case 1:
        pStrip->bCollapsePending = 1;
    case 0:
        break;
    case 2:
        GetLaneCounts(&pStrip->aChannels[pStrip->nActive].lane, &nLeft, &nRight);
        if (nStep > 0) {
            pFork = pStrip->aChannels[pStrip->nActive].pNode->apLink[0];
            pStrip->pFork = pFork;
            if (pFork->pSnapshot) pStrip->nForkDepth = pFork->pSnapshot->nClearTile;
            else pStrip->nForkDepth = 0;
            switch (pFork->nType) {
            case FORK_NODE_SPLIT:
                pStrip->nPosition += nStep;
                pStrip->bForkEvent = FORK_EVENT_AFTER_SPLIT;
                pStrip->nChannels = 2;
                BindChannelNode(&pStrip->aChannels[0], pFork->apLink[0], 1);
                BindChannelNode(&pStrip->aChannels[1], pFork->apLink[1], 1);
                AdvanceStripChannel(&pStrip->aChannels[0], pStrip->nPosition & 255);
                AdvanceStripChannel(&pStrip->aChannels[1], pStrip->nPosition & 255);
                pStrip->nActive = pFork->abBranch[1];
                pStrip->anBranch[0] = pFork->abBranch[0];
                pStrip->anBranch[1] = pFork->abBranch[1];
                if (g_bForkBranchLatched) {
                    pStrip->nActive = g_nLatchedForkBranch;
                    pStrip->bBranchLatched = 1;
                }
                nBase = pStrip->aChannels[0].nCenter;
                GetLaneCounts(&pStrip->aChannels[0].lane, &nNewLeft, &nNewRight);
                nAdjust = (nNewLeft - nLeft) * 250;
                pStrip->aChannels[0].nCenter = (nAdjust / 256) + nBase;
                GetLaneCounts(&pStrip->aChannels[1].lane, &nNewLeft, &nNewRight);
                nAdjust = (nRight - nNewRight) * 250;
                pStrip->aChannels[1].nCenter = (nAdjust / 256) + nBase;
                GetPathCurveAndGrade(&pStrip->aChannels[0].path, &nCurveA, &nUnused);
                GetPathCurveAndGrade(&pStrip->aChannels[1].path, &nCurveB, &nUnused);
                pStrip->nBranchSpread = nCurveB - nCurveA;
                pStrip->nBranchGap = 0;
                break;
            case FORK_NODE_MERGE:
                nActive = pStrip->nActive;
                link = *(StripLink *)&pStrip->aChannels[nActive].pNode;
                pStrip->bForkEvent = FORK_EVENT_AFTER_MERGE;
                pStrip->nChannels = 1;
                pStrip->nPosition += nStep;
                pStrip->nActive = 0;
                pStrip->bBranchLatched = 0;
                SendForkCommand(nActive, pStrip->nPosition >> 8, IsForwardStrip(pStrip));
                if (nActive) memcpy(&pStrip->aChannels[0], &pStrip->aChannels[1], STRIP_CHANNEL_SIZE);
                BindChannelNode(&pStrip->aChannels[0], pFork->pTrunk, 1);
                GetLaneCounts(&pStrip->aChannels[0].lane, &nNewLeft, &nNewRight);
                if (!nActive) nAdjust = nNewLeft - nLeft;
                else nAdjust = nRight - nNewRight;
                nAdjust *= 250;
                pStrip->aChannels[0].nCenter += nAdjust / 256;
                AdvanceStripChannel(&pStrip->aChannels[0], nStep + link.nPosition - link.pNode->nLength * 256);
                break;
            }
            return 1;
        }
        pFork = pStrip->aChannels[pStrip->nActive].pNode->apLink[1];
        pStrip->pFork = pFork;
        if (pFork->pSnapshot) pStrip->nForkDepth = pFork->pSnapshot->nClearTile;
        else pStrip->nForkDepth = 0;
        switch (pFork->nType) {
        case FORK_NODE_SPLIT:
            nActive = pStrip->nActive;
            link = *(StripLink *)&pStrip->aChannels[nActive].pNode;
            pStrip->bForkEvent = FORK_EVENT_BEFORE_SPLIT;
            pStrip->nPosition += nStep;
            pStrip->nChannels = 1;
            pStrip->nActive = 0;
            pStrip->bBranchLatched = 0;
            if (nActive) memcpy(&pStrip->aChannels[0], &pStrip->aChannels[1], STRIP_CHANNEL_SIZE);
            BindChannelNode(&pStrip->aChannels[0], pFork->pTrunk, 0);
            GetLaneCounts(&pStrip->aChannels[1].lane, &nNewLeft, &nNewRight);
            if (!nActive) nAdjust = nNewLeft - nLeft;
            else nAdjust = nRight - nNewRight;
            nAdjust *= 250;
            pStrip->aChannels[0].nCenter += nAdjust / 256;
            AdvanceStripChannel(&pStrip->aChannels[0], link.nPosition + nStep);
            break;
        case FORK_NODE_MERGE:
            pStrip->nPosition += nStep;
            pStrip->bForkEvent = FORK_EVENT_BEFORE_MERGE;
            pStrip->nChannels = 2;
            BindChannelNode(&pStrip->aChannels[0], pFork->apLink[0], 0);
            BindChannelNode(&pStrip->aChannels[1], pFork->apLink[1], 0);
            nAdjust = (nOld & 255) + nStep;
            AdvanceStripChannel(&pStrip->aChannels[0], nAdjust);
            AdvanceStripChannel(&pStrip->aChannels[1], nAdjust);
            pStrip->nActive = pFork->abBranch[1];
            pStrip->anBranch[0] = pFork->abBranch[0];
            pStrip->anBranch[1] = pFork->abBranch[1];
            if (g_bForkBranchLatched) {
                pStrip->nActive = g_nLatchedForkBranch;
                pStrip->bBranchLatched = 1;
            }
            nBase = pStrip->aChannels[0].nCenter;
            GetLaneCounts(&pStrip->aChannels[0].lane, &nNewLeft, &nNewRight);
            nAdjust = (nNewLeft - nLeft) * 250;
            pStrip->aChannels[0].nCenter = (nAdjust / 256) + nBase;
            GetLaneCounts(&pStrip->aChannels[1].lane, &nNewLeft, &nNewRight);
            nAdjust = (nRight - nNewRight) * 250;
            pStrip->aChannels[1].nCenter = (nAdjust / 256) + nBase;
            GetPathCurveAndGrade(&pStrip->aChannels[0].path, &nCurveA, &nUnused);
            GetPathCurveAndGrade(&pStrip->aChannels[1].path, &nCurveB, &nUnused);
            pStrip->nBranchSpread = nCurveA - nCurveB;
            pStrip->nBranchGap = -pStrip->nBranchSpread;
            break;
        }
        return 1;
    default:
        return 1;
    }
    if (pStrip->nChannels == 2) {
        AdvanceStripChannel(&pStrip->aChannels[1 - pStrip->nActive], nStep);
        if (nCrossed) {
            switch (pStrip->pFork->nType) {
            case FORK_NODE_SPLIT:
                pStrip->bForkEvent = FORK_EVENT_SPLIT_SPAN;
                break;
            case FORK_NODE_MERGE:
                pStrip->bForkEvent = FORK_EVENT_MERGE_SPAN;
                break;
            }
            if (nStep > 0) {
                GetPathCurveAndGrade(&pStrip->aChannels[0].path, &nCurveA, &nUnused);
                GetPathCurveAndGrade(&pStrip->aChannels[1].path, &nCurveB, &nUnused);
                pStrip->nBranchGap += pStrip->nBranchSpread;
                pStrip->nBranchSpread += nCurveB - nCurveA;
                link = *(StripLink *)&pStrip->aChannels[pStrip->nActive].pNode;
                pFork = pStrip->pFork;
                switch (pFork->nType) {
                case FORK_NODE_SPLIT:
                    --pStrip->nForkDepth;
                    if (pFork->nLength < link.nPosition) {
                        pStrip->bCollapsePending = 1;
                        CollapseStripFork(pStrip);
                        if (!pStrip->bForward) SetForkBranchLatched(pStrip, 0);
                    }
                    break;
                case FORK_NODE_MERGE:
                    ++pStrip->nForkDepth;
                    if (link.pNode->nLength - (link.nPosition >> 8) == 1) pStrip->bForkEvent = FORK_EVENT_BEFORE_MERGE;
                    break;
                }
            } else {
                pFork = pStrip->pFork;
                link = *(StripLink *)&pStrip->aChannels[pStrip->nActive].pNode;
                switch (pFork->nType) {
                case FORK_NODE_SPLIT:
                    ++pStrip->nForkDepth;
                    if (!(link.nPosition & ~255)) pStrip->bForkEvent = FORK_EVENT_AFTER_SPLIT;
                    break;
                case FORK_NODE_MERGE:
                    --pStrip->nForkDepth;
                    if (pFork->nLength < link.pNode->nLength * 256 - link.nPosition) {
                        pStrip->bCollapsePending = 1;
                        CollapseStripFork(pStrip);
                        if (pStrip->bForward) SetForkBranchLatched(pStrip, 0);
                    }
                    break;
                }
            }
            if (pStrip->bCollapsePending) CollapseStripFork(pStrip);
        }
    } else if (nCrossed) {
        if (nStep > 0) {
            pFork = pStrip->aChannels[0].pNode->apLink[0];
            link = *(StripLink *)&pStrip->aChannels[0].pNode;
            switch (pFork->nType) {
            case FORK_NODE_SPLIT:
                if (link.pNode->nLength - (link.nPosition >> 8) == 1) pStrip->bForkEvent = FORK_EVENT_BEFORE_SPLIT;
                break;
            case FORK_NODE_MERGE:
                if (link.pNode->nLength - (pFork->nLength >> 8) == link.nPosition >> 8) {
                    pSnapshot = pFork->pSnapshot;
                    pStrip->nForkDepth = pSnapshot->nClearTile - link.pNode->nLength + (link.nPosition >> 8);
                    if (pFork->apLink[1] == link.pNode) {
                        pStrip->nActive = 1;
                        memcpy(&pStrip->aChannels[1], &pStrip->aChannels[0], STRIP_CHANNEL_SIZE);
                        memcpy(&pStrip->aChannels[0], &pSnapshot->strip.aChannels[0], STRIP_CHANNEL_SIZE);
                        pStrip->aChannels[0].residency.bForward = pStrip->bForward;
                        AdvanceStripChannel(&pStrip->aChannels[0], nNext & 255);
                        pStrip->aChannels[0].nCenter = pSnapshot->strip.aChannels[0].nCenter - pSnapshot->strip.aChannels[1].nCenter + pStrip->aChannels[1].nCenter;
                    } else {
                        pStrip->nActive = 0;
                        memcpy(&pStrip->aChannels[1], &pSnapshot->strip.aChannels[1], STRIP_CHANNEL_SIZE);
                        pStrip->aChannels[1].residency.bForward = pStrip->bForward;
                        AdvanceStripChannel(&pStrip->aChannels[1], nNext & 255);
                        pStrip->aChannels[1].nCenter = pSnapshot->strip.aChannels[1].nCenter - pSnapshot->strip.aChannels[0].nCenter + pStrip->aChannels[0].nCenter;
                    }
                    g_nLatchedForkBranch = pStrip->nActive;
                    if (pStrip->bForward || (pFork->nLength & ~255) > 0x3000) SetForkBranchLatched(pStrip, 1);
                    pStrip->nChannels = 2;
                    pStrip->pFork = pFork;
                    pStrip->nBranchGap = pSnapshot->strip.nBranchGap;
                    pStrip->nBranchSpread = pSnapshot->strip.nBranchSpread;
                    pStrip->anBranch[0] = pSnapshot->strip.anBranch[0];
                    pStrip->anBranch[1] = pSnapshot->strip.anBranch[1];
                    pStrip->bBranchLatched = 1;
                    pStrip->bCollapsePending = 0;
                    pStrip->bForkEvent = FORK_EVENT_MERGE_SPAN;
                }
                break;
            }
        } else {
            pFork = pStrip->aChannels[0].pNode->apLink[1];
            link = *(StripLink *)&pStrip->aChannels[0].pNode;
            switch (pFork->nType) {
            case FORK_NODE_SPLIT:
                if (!((pFork->nLength ^ link.nPosition) & ~255)) {
                    pSnapshot = pFork->pSnapshot;
                    pStrip->nForkDepth = pSnapshot->nClearTile - (link.nPosition >> 8);
                    if (pFork->apLink[1] == link.pNode) {
                        pStrip->nActive = 1;
                        memcpy(&pStrip->aChannels[1], &pStrip->aChannels[0], STRIP_CHANNEL_SIZE);
                        memcpy(&pStrip->aChannels[0], &pSnapshot->strip.aChannels[0], STRIP_CHANNEL_SIZE);
                        pStrip->aChannels[0].residency.bForward = pStrip->bForward;
                        AdvanceStripChannel(&pStrip->aChannels[0], nNext & 255);
                        pStrip->aChannels[0].nCenter = pSnapshot->strip.aChannels[0].nCenter - pSnapshot->strip.aChannels[1].nCenter + pStrip->aChannels[1].nCenter;
                    } else {
                        pStrip->nActive = 0;
                        memcpy(&pStrip->aChannels[1], &pSnapshot->strip.aChannels[1], STRIP_CHANNEL_SIZE);
                        pStrip->aChannels[1].residency.bForward = pStrip->bForward;
                        AdvanceStripChannel(&pStrip->aChannels[1], nNext & 255);
                        pStrip->aChannels[1].nCenter = pSnapshot->strip.aChannels[1].nCenter - pSnapshot->strip.aChannels[0].nCenter + pStrip->aChannels[0].nCenter;
                    }
                    g_nLatchedForkBranch = pStrip->nActive;
                    if (!pStrip->bForward || (pFork->nLength & ~255) > 0x5000) SetForkBranchLatched(pStrip, 1);
                    pStrip->nChannels = 2;
                    pStrip->pFork = pFork;
                    pStrip->nBranchGap = pSnapshot->strip.nBranchGap;
                    pStrip->nBranchSpread = pSnapshot->strip.nBranchSpread;
                    pStrip->anBranch[0] = pSnapshot->strip.anBranch[0];
                    pStrip->anBranch[1] = pSnapshot->strip.anBranch[1];
                    pStrip->bBranchLatched = 1;
                    pStrip->bCollapsePending = 0;
                    pStrip->bForkEvent = FORK_EVENT_SPLIT_SPAN;
                }
                break;
            case FORK_NODE_MERGE:
                if (!(link.nPosition & ~255)) pStrip->bForkEvent = FORK_EVENT_AFTER_MERGE;
                break;
            }
        }
        if (pStrip->bCollapsePending) CollapseStripFork(pStrip);
    }
    pStrip->nPosition += nStep;
    return 1;
}

// SeekTileStrip @ 0x00453ae0 -- __fastcall(ECX = strip, EDX = absolute position).
// Whole-tile steps are followed by a final remainder call, including a zero remainder.
// FUNCTION: ROADRASH 0x00453ae0
void __fastcall SeekTileStrip(struct TileStrip *pStrip, int nPosition)
{
    unsigned int nDelta = nPosition - pStrip->nPosition;
    unsigned int nCount;

    if ((int)nDelta > 0) {
        if ((int)nDelta >= 256) {
            nCount = nDelta >> 8;
            nDelta -= nCount * 256;
            do {
                AdvanceTileStrip(pStrip, 256);
            } while (--nCount);
        }
        AdvanceTileStrip(pStrip, nDelta);
        return;
    }
    if ((int)nDelta < 0) {
        if ((int)nDelta <= -256) {
            nCount = (0U - nDelta) >> 8;
            nDelta += nCount * 256;
            do {
                AdvanceTileStrip(pStrip, -256);
            } while (--nCount);
        }
        AdvanceTileStrip(pStrip, nDelta);
    }
}

void __fastcall PoolFree(void *pAllocation); // 0x00414980

// BuildForkStripSnapshot @ 0x00453b60 -- __fastcall(ECX = fork node, EDX = direction), boolean in AL.
// FUNCTION: ROADRASH 0x00453b60
BYTE __fastcall BuildForkStripSnapshot(struct TileNode *pNode, int nDirection)
{
    struct ForkSnapshot *pStorage;
    struct TileStrip *pStrip;
    BYTE bFound;
    int nTile;
    int nClearance, nFirstTile;
    int aWidthsA[2], aWidthsB[2], aHeightsA[2], aHeightsB[2];
    BYTE abEdgeSprite[2];

    pStorage = (struct ForkSnapshot *)PoolAlloc(sizeof(struct ForkSnapshot));
    if (!pStorage) return 0;
    // Unproven, not recovered source: a failure check a pointer can never satisfy, the shape of
    // SERIAL.CPP's hPort test. It emits no code, but its read sets retail's frame slots.
    if (pStorage < 0) {
        PoolFree(pStorage);
        return 0;
    }
    bFound = 0;
    pStrip = CreateStrip(&pStorage->strip, pNode->pTrunk, 0);
    pNode->nLength = 0x5100;
    BindChannelNode(&pStrip->aChannels[0], pNode->pTrunk, (BYTE)(nDirection < 0));
    nTile = 0;
    nDirection <<= 8;
    do {
        AdvanceTileStrip(pStrip, nDirection);
        if (!bFound && pStrip->nBranchGap >= 256) {
            nClearance = 0;
            switch (pStrip->aChannels[0].tileType.nTag) {
            case STRIP_TAG_RDWD:
            case STRIP_TAG_RMTN:
                GetShoulderData(&pStrip->aChannels[0].shoulder, aWidthsA, aHeightsA, abEdgeSprite);
                GetShoulderData(&pStrip->aChannels[1].shoulder, aWidthsB, aHeightsB, abEdgeSprite);
                nClearance = ProcessTileType(&pStrip->aChannels[0].tileType, 0);
                nClearance += ProcessTileType(&pStrip->aChannels[1].tileType, 0);
                nClearance += aWidthsB[0];
                nClearance += aWidthsA[1];
                break;
            // Separate RBLD and RHIL arms put the RDWD/RMTN body first; VC4 merges the identical pair.
            case STRIP_TAG_RBLD:
                GetShoulderData(&pStrip->aChannels[0].shoulder, aWidthsA, aHeightsA, abEdgeSprite);
                GetShoulderData(&pStrip->aChannels[1].shoulder, aWidthsB, aHeightsB, abEdgeSprite);
                nClearance = aWidthsB[0] + aWidthsA[1];
                break;
            case STRIP_TAG_RHIL:
                GetShoulderData(&pStrip->aChannels[0].shoulder, aWidthsA, aHeightsA, abEdgeSprite);
                GetShoulderData(&pStrip->aChannels[1].shoulder, aWidthsB, aHeightsB, abEdgeSprite);
                nClearance = aWidthsB[0] + aWidthsA[1];
                break;
            }
            if (nClearance + 256 <= pStrip->nBranchGap) {
                bFound = 1;
                nFirstTile = nTile;
            }
        }
        ++nTile;
    } while (nTile < 81);
    if (!bFound) nFirstTile = nTile - 1;
    pStorage->nClearTile = nFirstTile;
    pNode->nLength = nTile * 256;
    pNode->pSnapshot = pStorage;
    return 1;
}

// IsForwardStrip @ 0x00453d00 -- __fastcall(ECX = strip), boolean in AL.
// FUNCTION: ROADRASH 0x00453d00
BYTE __fastcall IsForwardStrip(struct TileStrip *pStrip)
{
    return pStrip == &g_TileStripForwardTraversal;
}

// CopyForkGrades @ 0x00453d10 -- __fastcall(ECX = split or merge node).
// Copy only the second byte of each RPTH pair; merges use the tails of both branches.
// FUNCTION: ROADRASH 0x00453d10
void __fastcall CopyForkGrades(struct TileNode *pNode)
{
    DWORD nBranch = pNode->abBranch[0];
    signed char *pSource;
    struct TileNode *pSourceNode;
    signed char *pTarget;
    struct TileNode *pTargetNode;
    int nCount;

    if (nBranch > 1) nBranch = 1;
    pSourceNode = pNode->apLink[nBranch];
    pTargetNode = pNode->apLink[1 - nBranch];
    pSource = pSourceNode->pSegment->pPath->abTile + 1;
    pTarget = pTargetNode->pSegment->pPath->abTile + 1;
    nCount = pNode->nLength >> 8;
    if (pNode->nType == COURSE_NODE_MERGE) {
        pSource += (pSourceNode->nLength - nCount) * 2;
        pTarget += (pTargetNode->nLength - nCount) * 2;
    }
    while (nCount > 0) {
        *pTarget = *pSource;
        pSource += 2;
        pTarget += 2;
        nCount--;
    }
}

// ReleaseForkSnapshot @ 0x00453d80 -- __fastcall(ECX = tile node).
// Frees a present fork snapshot; the field is cleared on both paths.
// FUNCTION: ROADRASH 0x00453d80
void __fastcall ReleaseForkSnapshot(struct TileNode *pNode)
{
    if (pNode->pSnapshot) {
        PoolFree(pNode->pSnapshot);
    }
    pNode->pSnapshot = 0;
}

// ReleaseTreeSnapshots @ 0x00453da0 -- __fastcall(ECX = tile node or null).
// Marks road nodes visited while following apLink[0], releases the first fork's
// snapshot and recurses into its trunk and both branches, then walks the apLink[1]
// chain the same way, recursing into pTrunk and apLink[0] and iterating on apLink[1].
// FUNCTION: ROADRASH 0x00453da0
void __fastcall ReleaseTreeSnapshots(struct TileNode *pNode)
{
    struct TileNode *pWalk;

    if (!pNode) {
        return;
    }
    do {
        if (pNode->dwFlags & TILE_NODE_VISITED) {
            return;
        }
        pWalk = pNode;
        while (!pWalk->nType) {
            pWalk->dwFlags |= TILE_NODE_VISITED;
            pWalk = pWalk->apLink[0];
        }
        if (pWalk->nType >= 1 && pWalk->nType <= 2 && !(pWalk->dwFlags & TILE_NODE_VISITED)) {
            pWalk->dwFlags |= TILE_NODE_VISITED;
            ReleaseForkSnapshot(pWalk);
            ReleaseTreeSnapshots(pWalk->pTrunk);
            ReleaseTreeSnapshots(pWalk->apLink[0]);
            ReleaseTreeSnapshots(pWalk->apLink[1]);
        }
        while (!pNode->nType) {
            pNode->dwFlags |= TILE_NODE_VISITED;
            pNode = pNode->apLink[1];
        }
        if (pNode->nType < 1 || pNode->nType > 2 || (pNode->dwFlags & TILE_NODE_VISITED)) {
            return;
        }
        pNode->dwFlags |= TILE_NODE_VISITED;
        ReleaseForkSnapshot(pNode);
        ReleaseTreeSnapshots(pNode->pTrunk);
        ReleaseTreeSnapshots(pNode->apLink[0]);
        pNode = pNode->apLink[1];
    } while (pNode);
}

// WalkTileTrackTree @ 0x00453e60 -- __fastcall(ECX = course node), boolean in AL.
// Visited bits terminate cycles; a snapshot allocation failure stops the walk before its child recursion.
// FUNCTION: ROADRASH 0x00453e60
BYTE __fastcall WalkTileTrackTree(struct TileNode *pNode)
{
    int nFinishTile;

    if (!pNode) return 1;
    if (pNode->dwFlags & FORK_VISITED) return 1;
    pNode->dwFlags |= FORK_VISITED;
    switch (pNode->nType) {
    case FORK_NODE_SEGMENT:
        PrepareHazardRecords(pNode->pSegment->pHazards);
        nFinishTile = FindFinishTile(pNode->pSegment->pEvents);
        if (nFinishTile) pNode->pSegment->nFinishOffset = nFinishTile;
        if (!WalkTileTrackTree(pNode->apLink[0])) return 0;
        break;
    case FORK_NODE_SPLIT:
        pNode->nLength = 0x5100;
        CopyForkGrades(pNode);
        if (!BuildForkStripSnapshot(pNode, 1)) return 0;
        if (!WalkTileTrackTree(pNode->apLink[0])) return 0;
        if (!WalkTileTrackTree(pNode->apLink[1])) return 0;
        break;
    case FORK_NODE_MERGE:
        pNode->nLength = 0x5100;
        CopyForkGrades(pNode);
        if (!BuildForkStripSnapshot(pNode, -1)) return 0;
        if (!WalkTileTrackTree(pNode->pTrunk)) return 0;
        break;
    }
    return 1;
}

// CalculateSegmentFinishDistances @ 0x00453f40 -- __fastcall(ECX = tree node, EDX = distance).
// A negative distance starts the walk; returning to that origin breaks the segment cycle.
// FUNCTION: ROADRASH 0x00453f40
int __fastcall CalculateSegmentFinishDistances(struct TileNode *pNode, int nDistance)
{
    int nResult = 0;

    if (nDistance < 0) {
        nDistance = 0;
        g_pFinishWalkOrigin = pNode;
    }
    switch (pNode->nType) {
    case COURSE_NODE_SEGMENT:
        if (pNode->dwFlags & TILE_FINISH_DISTANCE_SET) {
            if (pNode == g_pFinishWalkOrigin) nResult = 0;
            else nResult = pNode->pSegment->nFinishDistance;
        } else {
            pNode->dwFlags |= TILE_FINISH_DISTANCE_SET;
            if (nDistance > 0) {
                nResult = -nDistance;
                CalculateSegmentFinishDistances(pNode->apLink[0], pNode->nLength + nDistance);
            } else {
                nResult = pNode->pSegment->nFinishOffset;
                if (nResult) {
                    CalculateSegmentFinishDistances(pNode->apLink[0], pNode->nLength - nResult);
                } else {
                    nResult = pNode->nLength;
                    nResult += CalculateSegmentFinishDistances(pNode->apLink[0], 0);
                }
            }
            pNode->pSegment->nFinishDistance = nResult;
        }
        break;
    case COURSE_NODE_SPLIT:
        nResult = CalculateSegmentFinishDistances(pNode->apLink[pNode->abBranch[0]], nDistance);
        CalculateSegmentFinishDistances(pNode->apLink[pNode->abBranch[1]], nDistance);
        break;
    case COURSE_NODE_MERGE:
        nResult = CalculateSegmentFinishDistances(pNode->pTrunk, nDistance);
        break;
    }
    return nResult;
}

// MarkTileNode @ 0x00454040 -- __fastcall(ECX = node, EDX = owning fork), stack = branch.
// Mark linear runs, recurse at splits and clear ownership after a merge.
// FUNCTION: ROADRASH 0x00454040
void __fastcall MarkTileNode(struct TileNode *pNode, struct TileNode *pFork, int nBranch)
{
    DWORD dwFlags;

    if (pNode->dwFlags & TILE_BRANCH_BOTH) return;
    dwFlags = !pFork ? TILE_BRANCH_BOTH : (nBranch ? TILE_BRANCH_SECOND : TILE_BRANCH_FIRST);
    while (pNode->nType == COURSE_NODE_SEGMENT) {
        pNode->dwFlags |= dwFlags;
        pNode->pSegment->pFork = pFork;
        pNode = pNode->apLink[0];
    }
    switch (pNode->nType) {
    case COURSE_NODE_SPLIT:
        MarkTileNode(pNode->apLink[0], pNode, 0);
        MarkTileNode(pNode->apLink[1], pNode, 1);
        break;
    case COURSE_NODE_MERGE:
        MarkTileNode(pNode->pTrunk, 0, 0);
        break;
    }
}

// SegmentUpdateStub @ 0x004540d0 -- __cdecl; retail is a single RET. UpdateTrackSegment, its only
// caller, runs it first, before it fills the segment's ring slot.
// FUNCTION: ROADRASH 0x004540d0
void SegmentUpdateStub(void) {}

// LatchForkBranch @ 0x004540e0 -- __fastcall(ECX = branch); only strips in a two-channel span (a split's
// or a merge's) take the pending selection.
// FUNCTION: ROADRASH 0x004540e0
void __fastcall LatchForkBranch(int nBranch)
{
    g_nLatchedForkBranch = nBranch;
    g_bForkBranchLatched = 1;
    if (g_TileStripForwardTraversal.nChannels == 2) {
        g_TileStripForwardTraversal.nActive = nBranch;
        g_TileStripForwardTraversal.bBranchLatched = 1;
    }
    if (g_TileStripReverseTraversal.nChannels == 2) {
        g_TileStripReverseTraversal.bBranchLatched = 1;
        g_TileStripReverseTraversal.nActive = nBranch;
    }
}

// AdvanceCameraTrack @ 0x00454120 -- __fastcall(ECX = signed camera step).
// A crossed 256-unit boundary advances both strips and both rejoin edges in direction-specific
// order; the forward segment is built at the previous far clip, not the new one.
// FUNCTION: ROADRASH 0x00454120
void __fastcall AdvanceCameraTrack(int nStep)
{
    int nOldFar, nOldBase;

    if (!nStep) return;
    nOldFar = g_nRenderFarClip;
    nOldBase = g_nTrackScrollBase;
    g_nTrackScrollBase += nStep;
    g_nRenderFarClip += nStep;
    g_nTrackPosition += nStep;
    nOldBase ^= g_nTrackScrollBase;
    if (nOldBase & ~255) {
        if (nStep > 0) {
            AdvanceTileStrip(&g_TileStripReverseTraversal, 256);
            AdvanceRejoinEdge(0, 256);
            UpdateTrackSegment(nOldFar, &g_TileStripForwardTraversal);
            AdvanceRejoinEdge(1, 256);
            AdvanceTileStrip(&g_TileStripForwardTraversal, 256);
        } else {
            AdvanceTileStrip(&g_TileStripReverseTraversal, -256);
            AdvanceRejoinEdge(1, -256);
            UpdateTrackSegment(g_nTrackScrollBase, &g_TileStripReverseTraversal);
            AdvanceRejoinEdge(0, -256);
            AdvanceTileStrip(&g_TileStripForwardTraversal, -256);
        }
    }
    if (nStep > 0) {
        if (g_pSegmentTable[TILE_RING_INDEX(g_nTrackPosition)]->nForkEvent == FORK_EVENT_AFTER_MERGE) g_bForkBranchLatched = 0;
    } else {
        if (g_pSegmentTable[TILE_RING_INDEX(g_nTrackPosition)]->nForkEvent == FORK_EVENT_BEFORE_SPLIT) g_bForkBranchLatched = 0;
    }
}

typedef struct TileStatePair {
    DWORD *pNode;        // 0x00
    DWORD dwPosition;    // 0x04
} TileStatePair;

// TILE_EVENT_END is GetEventFlags' last-tile bit; GetEventFlags, above, keeps its own copy in its scope:
// one shared definition moves SetupTileRendering.
enum { TILE_EVENT_END = 0x80000000UL };
#define TILE_EVENT_LEVEL_FLAG 0x20

// SetupTileRendering @ 0x00454240 -- __fastcall(ECX = tile, EDX = strip channel), the strip's bForward on stack.
// Binds both geometric envelopes before the hazards can spawn actors. Tunnel banks
// double their outer envelope before halving shoulder widths. The tile's scenery
// is deliberately placed twice, before and after the event/shape adjustments.
// FUNCTION: ROADRASH 0x00454240
void __fastcall SetupTileRendering(struct RoadTile *pTile, struct StripChannel *pState, char bForward)
{
    int nLeftWidth, nIndex;
    DWORD dwEvents;
    int nLimit, nLeft, nCenter, nSide, nRight, nRightWidth, nRightEdge, nOuter;

    if (bForward && !g_nFinishLinePosition) {
        nLimit = pState->pNode->pSegment->nFinishOffset;
        if (nLimit) g_nFinishLinePosition = pTile->pSegment->nPosition + nLimit * 256;
    }
    *(TileStatePair *)pTile = *(TileStatePair *)&pState->pNode;
    pTile->nNodePosition &= 0xffffff00;
    pTile->nCenter = pState->nCenter;
    GetPathCurveAndGrade(&pState->path, &pTile->nCurve, &pTile->nGrade);
    PlaceTileScenery(&pState->scenery, pTile);
    // Retail passes ECX = &pState->residency to this bare RET.
    ((void (__fastcall *)(struct ResidencyState *))TileResidencyStub)(&pState->residency);
    pTile->nCurveAngle = ComputeArcTanAngle(pTile->nCurve) << 14;
    pTile->nGradeAngle = ComputeArcTanAngle(pTile->nGrade) << 14;
    pTile->nElevation = GetPathElevation(&pState->path);
    GetLaneCounts(&pState->lane, &pTile->nLeftWidth, &pTile->nRightWidth);
    nLeftWidth = pTile->nLeftWidth;
    nCenter = pTile->nCenter;
    nLeft = nCenter + ((-255 - nLeftWidth) / 256) * 250;
    pTile->nLaneLeft = nLeft;
    nRightEdge = pTile->nRightWidth + 255;
    nRight = nCenter + (nRightEdge / 256) * 250;
    pTile->nLaneRight = nRight;
    pTile->nSeamLaneLeft = nLeft;
    pTile->nSeamLaneRight = nRight;
    pTile->bLeftLanes = (BYTE)((DWORD)(nLeftWidth + 255) >> 8);
    pTile->bRightLanes = (BYTE)((DWORD)nRightEdge >> 8);
    nLeft = nCenter + (nLeftWidth * -250) / 256;
    pTile->anRoadEdge[0] = nLeft;
    nRight = (pTile->nRightWidth * 250) / 256 + nCenter;
    pTile->anRoadEdge[1] = nRight;
    pTile->nRoadWidth = nRight - nLeft;
    GetShoulderData(&pState->shoulder, pTile->anShoulderWidth, pTile->anShoulderHeight, pTile->abEdgeSprite);
    pTile->anOuterEdge[0] = pTile->anRoadEdge[0] - pTile->anShoulderWidth[0];
    pTile->anOuterEdge[1] = pTile->anRoadEdge[1] + pTile->anShoulderWidth[1];
    ProcessTileType(&pState->tileType, pTile);
    dwEvents = GetEventFlags(&pState->event);
    pTile->bEventFlags = (BYTE)dwEvents;
    GetEventData(&pState->event, &pTile->bEventType, &pTile->bEventParam, (BYTE *)&pTile->bRailInset, &pTile->bRailFlags);
    if (pTile->bEventType == TILE_EVENT_TYPE_FINISH && (DWORD)pTile->bEventParam - g_abLocalPlayer[PLAYER_LEVEL] == 1)
        pTile->bLaneFlags |= TILE_EVENT_LEVEL_FLAG;
    if (pTile->bEventFlags & TILE_EVENT_TUNNEL) pTile->bShape = TILE_SHAPE_TUNNEL;
    else if (dwEvents && pTile->bShape == TILE_SHAPE_RHIL) {
        for (nIndex = 0; nIndex < PROFILE_POINTS_PER_SIDE; ++nIndex) {
            pTile->aptProfile[nIndex * ROAD_SIDE_COUNT].y = 0;
            pTile->aptProfile[nIndex * ROAD_SIDE_COUNT + 1].y = 0;
        }
    }
    nLeft = pTile->anOuterEdge[0];
    nRight = pTile->anOuterEdge[1];
    if (pTile->bShape == TILE_SHAPE_TUNNEL) {
        nOuter = pTile->anBank[1][2];
        if (nOuter > 0 && pTile->anBank[0][2] > 0) pTile->anBank[0][2] = 0;
        if (nOuter > 0) {
            nSide = 1;
            nLeft = nLeft * 2 - pTile->anRoadEdge[0];
        } else {
            nSide = 0;
            nRight = nRight * 2 - pTile->anRoadEdge[1];
        }
        if (pTile->anBank[nSide][2] < 800) pTile->anBank[nSide][2] = 800;
    }
    nLeftWidth = nLeft - pTile->anBank[0][0];
    nLeft -= pTile->anBank[0][1];
    pTile->anBank[0][0] = nLeftWidth;
    pTile->anBank[0][1] = nLeft;
    pTile->anBank[1][0] += nRight;
    pTile->anBank[1][1] += nRight;
    if (pTile->bShape == TILE_SHAPE_TUNNEL) {
        nLeftWidth = pTile->anShoulderWidth[0] / 2;
        pTile->anShoulderWidth[0] = nLeftWidth;
        nRightWidth = pTile->anShoulderWidth[1] / 2;
        pTile->anShoulderWidth[1] = nRightWidth;
        pTile->anOuterEdge[0] = pTile->anRoadEdge[0] - nLeftWidth;
        pTile->anOuterEdge[1] = pTile->anRoadEdge[1] + nRightWidth;
        if (!pTile->anShoulderHeight[0]) pTile->anShoulderHeight[0] = pTile->anShoulderHeight[1] = 16;
    } else if (pTile->bShape == TILE_SHAPE_RMTN_RDWD) pTile->anShoulderHeight[0] = pTile->anShoulderHeight[1] = 0;
    if (pTile->anBank[0][2] <= 0) pTile->anBank[0][2] = -pTile->nElevation;
    if (pTile->anBank[1][2] <= 0) pTile->anBank[1][2] = -pTile->nElevation;
    PlaceTileScenery(&pState->scenery, pTile);
    PlaceTileHazards(&pState->hazard, pTile);
    nLeft = pTile->anRoadEdge[0];
    nLimit = pTile->anRoadEdge[1];
    for (nIndex = 0; nIndex < pTile->scenery.bCount; ++nIndex) {
        if (pTile->scenery.anLane[nIndex] > nLeft && pTile->scenery.anLane[nIndex] < nLimit)
            AllocateEntity(g_pTilePool, (struct EntityTemplate *)g_adwTilePlacementTemplate, pTile->scenery.anLane[nIndex] << 8, 0x80, pTile);
    }
    if (bForward) {
        SetSceneryAndHazardHeights(pTile->apPrev[0]);
        if (pTile->pSegment->pPrev->bBranchCount == 2)
            SetSceneryAndHazardHeights(pTile->apPrev[1]);
    } else SetSceneryAndHazardHeights(pTile);
    // Retail tests the end bit again after either arm, so the reverse arm, which needs TILE_EVENT_START
    // too, never passes: GetEventFlags returns one value.
    if (((bForward && (dwEvents & TILE_EVENT_END)) || (!bForward && (dwEvents & TILE_EVENT_START))) &&
        (dwEvents & TILE_EVENT_END))
        ProcessTrafficZoneRecord(pState->event.pRecord, pTile);
}

// CopyTileState @ 0x004546d0 -- __fastcall(ECX = current tile, EDX = next tile).
// Runs only when the next tile starts its node in another shape. Flagged RBLD next: it copies the current shape, side
// sprites and profile x, profile y zeroed. RHIL after flagged RBLD: next profile y zeroed, current side sprites to 0xff.
// FUNCTION: ROADRASH 0x004546d0
void __fastcall CopyTileState(struct RoadTile *pCurrentArg, struct RoadTile *pNextArg)
{
    struct RoadTile *pCurrent = pCurrentArg;
    struct RoadTile *pNext = pNextArg;
    BYTE bShape;

    if (pNext->nNodePosition) return;
    bShape = pCurrent->bShape;
    if (bShape == pNext->bShape) return;
    switch (pNext->bShape) {
    case TILE_SHAPE_RBLD:
        if (pNext->bEventFlags) {
            pNext->bShape = bShape;
            pNext->abSideSprite[0] = pCurrent->abSideSprite[0];
            pNext->abSideSprite[1] = pCurrent->abSideSprite[1];
            pNext->aptProfile[0].y = 0;
            pNext->aptProfile[2].y = 0;
            pNext->aptProfile[4].y = 0;
            pNext->aptProfile[1].y = 0;
            pNext->aptProfile[3].y = 0;
            pNext->aptProfile[5].y = 0;
            pNext->aptProfile[0].x = pCurrent->aptProfile[0].x;
            pNext->aptProfile[2].x = pCurrent->aptProfile[2].x;
            pNext->aptProfile[4].x = pCurrent->aptProfile[4].x;
            pNext->aptProfile[1].x = pCurrent->aptProfile[1].x;
            pNext->aptProfile[3].x = pCurrent->aptProfile[3].x;
            pNext->aptProfile[5].x = pCurrent->aptProfile[5].x;
        }
        break;
    case TILE_SHAPE_RHIL:
        if (bShape == TILE_SHAPE_RBLD && pCurrent->bEventFlags) {
            pCurrent->abSideSprite[0] = 0xff;
            pCurrent->abSideSprite[1] = 0xff;
            pNext->aptProfile[0].y = 0;
            pNext->aptProfile[2].y = 0;
            pNext->aptProfile[4].y = 0;
            pNext->aptProfile[1].y = 0;
            pNext->aptProfile[3].y = 0;
            pNext->aptProfile[5].y = 0;
        }
    }
}

// UpdateTileRenderState @ 0x004547e0 -- __fastcall(ECX = tile).
// Widths gain one unit only when their low byte is zero; the byte extents update even for narrowing seams.
// FUNCTION: ROADRASH 0x004547e0
void __fastcall UpdateTileRenderState(struct RoadTile *pTile)
{
    struct RoadTile *pLeft, *pRight;
    int nRightWidth, nEdge, nWidth, nLeftWidth;

    pRight = pTile->apNext[1];
    pLeft = pTile->apNext[0];
    CopyTileState(pTile, pLeft);
    if (pRight != pLeft) CopyTileState(pTile, pRight);
    nEdge = pLeft->nLaneLeft;
    if (nEdge < pTile->nLaneLeft) pTile->nSeamLaneLeft = nEdge;
    else pTile->nSeamLaneLeft = pTile->nLaneLeft;
    nEdge = pRight->nLaneRight;
    if (nEdge > pTile->nLaneRight) pTile->nSeamLaneRight = nEdge;
    else pTile->nSeamLaneRight = pTile->nLaneRight;
    nLeftWidth = pLeft->nLeftWidth;
    nRightWidth = pLeft->nRightWidth;
    if (pRight != pLeft) {
        nLeftWidth += pRight->nLeftWidth;
        nRightWidth += pRight->nRightWidth;
    }
    nWidth = pTile->nLeftWidth;
    if (nLeftWidth != nWidth && !(BYTE)nWidth) {
        pTile->bLeftLanes = (BYTE)((unsigned int)(nLeftWidth + 255) >> 8);
        if (nWidth < nLeftWidth) pTile->nLeftWidth = nWidth + 1;
    }
    nWidth = pTile->nRightWidth;
    if (nRightWidth != nWidth && !(BYTE)nWidth) {
        pTile->bRightLanes = (BYTE)((unsigned int)(nRightWidth + 255) >> 8);
        if (nWidth < nRightWidth) pTile->nRightWidth = nWidth + 1;
    }
}

// ReconcileForkProfiles @ 0x00454890 -- __fastcall(ECX = two-channel segment, EDX = the strip's
// bForward, overwritten before it is read).
// Positive fork depth tapers roadside widths; zero/negative depth reconciles the two RHIL profiles.
// Retail is C around two inline assembly forward copies; the body is written out as assembly.
// Frame after the four saves: [esp+10h] right channel, [esp+14h]/[esp+18h] left/right merge index,
// [esp+1Ch] segment, [esp+20h] gap then right merge point, [esp+24h] depth, [esp+28h] 18-dword
// workspace (merge point, right profile, left profile). EBP holds the left channel.
// FUNCTION: ROADRASH 0x00454890
__declspec(naked) void __fastcall ReconcileForkProfiles(struct RingSegment *pSegment, DWORD dwForward)
{
    __asm {
        sub esp, 60h
        movsx eax, byte ptr [ecx+1Eh]
        mov [esp+0Ch], ecx
        push ebx
        push esi
        mov edx, [ecx+10h]
        mov [esp+1Ch], eax
        push edi
        mov [esp+0Ch], edx
        push ebp
        mov ebp, [ecx+0Ch]
        mov ecx, [esp+24h]
        test ecx, ecx
        nop
        mov al, [ebp+3Ch]
        jle Reconcile
        cmp al, TILE_SHAPE_RHIL
        je ClearInner
        cmp ecx, 2
        jle CheckShape
    ClearInner:
        xor eax, eax
        mov edx, [esp+10h]
        mov [ebp+144h], eax
        mov [edx+140h], eax
    CheckShape:
        mov al, [ebp+3Ch]
        cmp al, TILE_SHAPE_RHIL
        jne PickFork
        mov ecx, [esp+10h]
        lea edx, [ebp+0FCh]
        add ecx, 0F4h
        mov eax, 3
    ClearLoop:
        mov dword ptr [edx], 0
        add ecx, 10h
        add edx, 10h
        dec eax
        mov dword ptr [ecx-10h], 0
        jne ClearLoop
    PickFork:
        mov eax, [esp+1Ch]
        mov eax, [eax+2Ch]
        cmp eax, FORK_EVENT_MERGE_SPAN
        je MergeFork
        cmp eax, FORK_EVENT_BEFORE_MERGE
        je MergeFork
        mov eax, [ebp]
        mov eax, [eax+0Ch]
        jmp ForkPicked
    MergeFork:
        mov eax, [ebp]
        mov eax, [eax+8]
    ForkPicked:
        mov eax, [eax+1Ch]
        mov edx, [esp+24h]
        mov ecx, [eax+410h]
        mov eax, ecx
        sub eax, edx
        shl eax, 10h
        cdq
        idiv ecx
        mov ecx, eax
        test ecx, ecx
        jge ScaleClamped
        xor ecx, ecx
    ScaleClamped:
        mov eax, [esp+1Ch]
        mov edx, [esp+10h]
        mov ebx, [ebp+13Ch]
        nop
        mov edx, [edx+138h]
        mov eax, [eax+24h]
        add edx, ebx
        cmp edx, eax
        jle ScaleWidths
        cdq
        sub eax, edx
        mov edx, [esp+10h]
        sar eax, 1
        cmp ecx, 8000h
        mov [edx+138h], eax
        mov [ebp+13Ch], eax
        jge ScaleWidths
        mov ecx, 8000h
    ScaleWidths:
        mov eax, [ebp+13Ch]
        mov edx, [esp+10h]
        imul eax, ecx
        sar eax, 10h
        mov [ebp+13Ch], eax
        mov eax, [edx+138h]
        imul eax, ecx
        sar eax, 10h
        mov [edx+138h], eax
        mov eax, [ebp+0E4h]
        add eax, [ebp+13Ch]
        mov [ebp+0ECh], eax
        mov eax, [edx+0E0h]
        mov ebx, [edx+138h]
        pop ebp
        sub eax, ebx
        pop edi
        pop esi
        mov [edx+0E8h], eax
        pop ebx
        add esp, 60h
        ret
    Reconcile:
        cmp al, TILE_SHAPE_RHIL
        jne Done
        mov eax, [ebp+0ECh]
        xor ecx, ecx
        mov edx, [esp+10h]
        mov ebx, [esp+1Ch]
        mov [esp+50h], eax
        mov [esp+54h], ecx
        mov eax, [edx+0E8h]
        mov edx, [ebx+24h]
        mov esi, [esp+10h]
        mov [esp+30h], eax
        add eax, edx
        add esi, 0F0h
        add ebp, 0F8h
        mov [esp+34h], ecx
        mov [esp+20h], edx
        mov [esp+30h], eax
        mov edx, ebp
    CopyIn:
        mov eax, [edx]
        mov edi, [edx+4]
        mov [esp+ecx+58h], eax
        lea ebx, [esp+ecx+58h]
        add esi, 10h
        add ecx, 8
        add edx, 10h
        mov [ebx+4], edi
        lea edi, [esp+ecx+30h]
        mov eax, [esi-10h]
        mov ebx, [esi-0Ch]
        mov [edi], eax
        mov eax, [esp+20h]
        mov [edi+4], ebx
        mov ebx, [edi]
        add ebx, eax
        cmp ecx, 18h
        mov [edi], ebx
        jl CopyIn
        mov edi, 1
        xor bl, bl
        lea esi, [esp+58h]
        lea edx, [esp+38h]
        mov [esp+14h], edi
        mov [esp+18h], edi
    Search:
        test bl, bl
        jne TestFound
        mov eax, [edx]
        mov ecx, [esi]
        cmp ecx, eax
        jge SearchTest
        lea ecx, [esp+68h]
        cmp esi, ecx
        jae SearchCompare
        add esi, 8
        mov ecx, [esp+14h]
        inc ecx
        mov [esp+14h], ecx
    SearchCompare:
        cmp [esi], eax
    SearchTest:
        setge bl
        test bl, bl
        jne SearchNext
        lea eax, [esp+48h]
        cmp edx, eax
        jae SearchNext
        add edx, 8
        mov eax, [esp+18h]
        inc eax
        mov [esp+18h], eax
    SearchNext:
        inc edi
        cmp edi, 3
        jle Search
        test bl, bl
        jne Interpolate
        mov ecx, [esp+14h]
        mov edx, [esp+18h]
        mov eax, [esp+ecx*8+50h]
        mov ebx, [esp+edx*8+30h]
        cmp ebx, eax
        setle bl
    TestFound:
        test bl, bl
        je NotFound
    Interpolate:
        mov ecx, [esp+18h]
        mov edx, [esp+14h]
        lea eax, [esp+ecx*8+30h]
        lea esi, [esp+edx*8+50h]
        mov edx, [esp+18h]
        mov [esp+20h], eax
        lea eax, [esp+28h]
        mov ecx, [esp+20h]
        push eax
        push ecx
        lea eax, [esp+edx*8+30h]
        mov ecx, [esp+1Ch]
        push eax
        mov edx, esi
        lea ecx, [esp+ecx*8+54h]
        call InterpolateTrackPoint
        test al, al
        jne Interpolated
        mov eax, [esp+20h]
        mov ecx, [esi]
        mov eax, [eax]
        add eax, ecx
        mov ecx, [esp+14h]
        cdq
        sub eax, edx
        mov edi, [esp+ecx*8+54h]
        sar eax, 1
        mov edx, [esp+18h]
        mov [esp+28h], eax
        mov eax, [esp+edx*8+34h]
        add eax, edi
        cdq
        sub eax, edx
        sar eax, 1
        mov [esp+2Ch], eax
    Interpolated:
        mov eax, [esp+24h]
        test eax, eax
        jne ShiftLeft
        mov dword ptr [esp+2Ch], 0
    ShiftLeft:
        mov eax, [esp+14h]
        cmp eax, 4
        jge ShiftRight
        mov eax, 4
        mov ecx, [esp+14h]
        sub eax, ecx
        mov edi, [esp+28h]
        mov edx, [esp+2Ch]
        mov [esi], edi
        lea ecx, [eax*2-2]
        lea edi, [esi+8]
        mov [esi+4], edx
        rep movsd
    ShiftRight:
        mov eax, [esp+18h]
        cmp eax, 4
        jge Shifted
        mov eax, 4
        mov ecx, [esp+18h]
        sub eax, ecx
        mov edi, [esp+28h]
        mov edx, [esp+2Ch]
        mov esi, [esp+20h]
        lea ecx, [eax*2-2]
        nop
        mov [esi], edi
        lea edi, [esi+8]
        mov [esi+4], edx
        rep movsd
    Shifted:
        test bl, bl
        jne StoreIndices
    NotFound:
        mov eax, 4
        mov [esp+14h], eax
        mov [esp+18h], eax
    StoreIndices:
        mov eax, [esp+1Ch]
        mov cl, [esp+14h]
        mov dl, [esp+18h]
        mov [eax+20h], dl
        mov [eax+1Fh], cl
        xor ecx, ecx
        mov edx, [esp+10h]
        add edx, 0F0h
    CopyOut:
        mov esi, [esp+ecx+58h]
        mov ebx, [esp+ecx+5Ch]
        lea eax, [esp+ecx+58h]
        mov [ebp], esi
        lea eax, [esp+ecx+38h]
        mov [ebp+4], ebx
        add ecx, 8
        add edx, 10h
        mov esi, [eax]
        mov ebx, [eax+4]
        mov eax, [esp+1Ch]
        add ebp, 10h
        mov [edx-10h], esi
        mov [edx-0Ch], ebx
        mov ebx, [eax+24h]
        mov esi, [edx-10h]
        sub esi, ebx
        cmp ecx, 18h
        mov [edx-10h], esi
        jl CopyOut
    Done:
        pop ebp
        pop edi
        pop esi
        pop ebx
        add esp, 60h
        ret
    }
}

// InterpolateTrackPoint @ 0x00454c30 -- __fastcall(ECX = edge start, EDX = edge end), stack = other start/end, output.
// The fourth argument is unused: retail samples the first edge at the mean of the two starting X values.
// FUNCTION: ROADRASH 0x00454c30
BYTE __fastcall InterpolateTrackPoint(int *pStart, int *pEnd, int *pOtherStart, int *pOtherEnd, int *pOut)
{
    int nX = (pOtherStart[0] + pStart[0]) / 2;
    int nSlope = ((pEnd[1] - pStart[1]) * 0x10000) / (pEnd[0] - pStart[0]);

    (void)pOtherEnd;
    pOut[0] = nX;
    pOut[1] = ((nX - pStart[0]) * nSlope >> 16) + pStart[1];
    return 1;
}

// UpdateTrackSegment @ 0x00454c80 -- __fastcall(ECX = track position, EDX = strip state).
// Links the segment's one or two branch tiles to its neighbor's (the previous segment for the forward
// strip, the next for the reverse) before binding channel geometry. Forward and reverse fork cases are
// asymmetric, including which inactive branch tile links to itself. Link quads are updated in the same
// phases as the retail writes.
// FUNCTION: ROADRASH 0x00454c80
void __fastcall UpdateTrackSegment(DWORD dwPosition, struct TileStrip *pStrip)
{
    struct RingSegment *pSegment, *pNeighbor;
    struct RoadTile *pTile, *pOther, *pNeighborTile;

    SegmentUpdateStub();
    pSegment = g_pSegmentTable[TILE_RING_INDEX(dwPosition)];
    pSegment->nPosition = dwPosition & 0xffffff00;
    pSegment->bBranchCount = (BYTE)pStrip->nChannels;
    pSegment->nForkEvent = pStrip->bForkEvent;
    if (pStrip->nChannels == 1) {
        pSegment->nBranchSpread = 0;
        pSegment->nBranchGap = 0;
        pTile = pSegment->aTiles;
        pTile->bLaneFlags = TILE_DEFAULT_LANE_FLAGS;
        pSegment->apTiles[0] = pTile;
        pSegment->apTiles[1] = pTile;
        pSegment->apTiles[2] = pTile;
        pSegment->apTiles[3] = pTile;
    } else {
        pSegment->nBranchSpread = pStrip->nBranchSpread;
        pSegment->nBranchGap = pStrip->nBranchGap;
        pSegment->bChannel = (signed char)pStrip->nActive;
        // Clamped in place: a local for it, beside pNeighborTile, renumbers the jump tables.
        pSegment->bForkDepth = (signed char)(pStrip->nForkDepth <= -128 ? -128 : pStrip->nForkDepth);
        pSegment->apTiles[0] = pSegment->aTiles;
        pTile = pSegment->aTiles;
        pSegment->apTiles[1] = &pSegment->aTiles[1];
        pSegment->apTiles[2] = pSegment->apTiles[pStrip->anBranch[0]];
        pSegment->apTiles[3] = pSegment->apTiles[pStrip->anBranch[1]];
        pSegment->apTiles[0]->bLaneFlags = 1;
        pSegment->apTiles[1]->bLaneFlags = 2;
        pSegment->apTiles[2]->bLaneFlags |= 4;
        pSegment->apTiles[3]->bLaneFlags |= 8;
    }
    if (pStrip->bForward) {
        pNeighbor = pSegment->pPrev;
        if (pStrip->nChannels == 1) {
            if (pNeighbor->bBranchCount == 1) {
                pTile->apPrev[0] = pNeighbor->apTiles[0];
                pTile->apPrev[1] = pNeighbor->apTiles[1];
                pTile->apPrev[2] = pNeighbor->apTiles[2];
                pTile->apPrev[3] = pNeighbor->apTiles[3];
                pNeighborTile = pNeighbor->aTiles;
                pNeighborTile->apNext[0] = pTile;
                pNeighborTile->apNext[1] = pTile;
                pNeighborTile->apNext[2] = pTile;
                pNeighborTile->apNext[3] = pTile;
            } else {
                switch (pSegment->nForkEvent) {
                default:
                    pOther = pNeighbor->apTiles[pNeighbor->bChannel];
                    pTile->apPrev[0] = pOther;
                    pTile->apPrev[1] = pOther;
                    pTile->apPrev[2] = pOther;
                    pTile->apPrev[3] = pOther;
                    pOther->apNext[0] = pTile;
                    pOther->apNext[1] = pTile;
                    pOther->apNext[2] = pTile;
                    pOther->apNext[3] = pTile;
                    pOther = pNeighbor->apTiles[1 - pNeighbor->bChannel];
                    pOther->apNext[0] = pOther;
                    pOther->apNext[1] = pOther;
                    pOther->apNext[2] = pOther;
                    pOther->apNext[3] = pOther;
                    break;
                case TILE_AFTER_MERGE:
                    pTile->apPrev[0] = pNeighbor->apTiles[0];
                    pTile->apPrev[1] = pNeighbor->apTiles[1];
                    pTile->apPrev[2] = pNeighbor->apTiles[2];
                    pTile->apPrev[3] = pNeighbor->apTiles[3];
                    pOther = pNeighbor->aTiles;
                    pOther->apNext[0] = pTile;
                    pOther->apNext[1] = pTile;
                    pOther->apNext[2] = pTile;
                    pOther->apNext[3] = pTile;
                    pNeighborTile = &pNeighbor->aTiles[1];
                    pNeighborTile->apNext[0] = pTile;
                    pNeighborTile->apNext[1] = pTile;
                    pNeighborTile->apNext[2] = pTile;
                    pNeighborTile->apNext[3] = pTile;
                    break;
                case TILE_AFTER_SPLIT:
                case TILE_BEFORE_SPLIT:
                case TILE_BEFORE_MERGE:
                    break;
                }
            }
        } else if (pNeighbor->bBranchCount == 1) {
            switch (pSegment->nForkEvent) {
            default:
                pOther = &pSegment->aTiles[pSegment->bChannel];
                pNeighborTile = pNeighbor->aTiles;
                pOther->apPrev[0] = pNeighborTile;
                pOther->apPrev[1] = pNeighborTile;
                pOther->apPrev[2] = pNeighborTile;
                pOther->apPrev[3] = pNeighborTile;
                pNeighborTile->apNext[0] = pOther;
                pNeighborTile->apNext[1] = pOther;
                pNeighborTile->apNext[2] = pOther;
                pNeighborTile->apNext[3] = pOther;
                pOther = pSegment->apTiles[1 - pSegment->bChannel];
                pOther->apPrev[0] = pOther;
                pOther->apPrev[1] = pOther;
                pOther->apPrev[2] = pOther;
                pOther->apPrev[3] = pOther;
                break;
            case TILE_AFTER_MERGE:
                break;
            case TILE_AFTER_SPLIT:
                pNeighborTile = pNeighbor->aTiles;
                pNeighborTile->apNext[0] = pSegment->apTiles[0];
                pNeighborTile->apNext[1] = pSegment->apTiles[1];
                pNeighborTile->apNext[2] = pSegment->apTiles[2];
                pNeighborTile->apNext[3] = pSegment->apTiles[3];
                pTile->apPrev[0] = pNeighborTile;
                pTile->apPrev[1] = pNeighborTile;
                pTile->apPrev[2] = pNeighborTile;
                pTile->apPrev[3] = pNeighborTile;
                pOther = &pSegment->aTiles[1];
                pOther->apPrev[0] = pNeighborTile;
                pOther->apPrev[1] = pNeighborTile;
                pOther->apPrev[2] = pNeighborTile;
                pOther->apPrev[3] = pNeighborTile;
                break;
            case TILE_BEFORE_SPLIT:
            case TILE_BEFORE_MERGE:
                break;
            }
        } else {
            pOther = pNeighbor->aTiles;
            pTile->apPrev[0] = pOther;
            pTile->apPrev[1] = pOther;
            pTile->apPrev[2] = pOther;
            pTile->apPrev[3] = pOther;
            pOther->apNext[0] = pTile;
            pOther->apNext[1] = pTile;
            pOther->apNext[2] = pTile;
            pOther->apNext[3] = pTile;
            pOther = &pSegment->aTiles[1];
            pNeighborTile = &pNeighbor->aTiles[1];
            pOther->apPrev[0] = pNeighborTile;
            pOther->apPrev[1] = pNeighborTile;
            pOther->apPrev[2] = pNeighborTile;
            pOther->apPrev[3] = pNeighborTile;
            pNeighborTile->apNext[0] = pOther;
            pNeighborTile->apNext[1] = pOther;
            pNeighborTile->apNext[2] = pOther;
            pNeighborTile->apNext[3] = pOther;
        }
    } else {
        pNeighbor = pSegment->pNext;
        if (pStrip->nChannels == 1) {
            if (pNeighbor->bBranchCount == 1) {
                pNeighborTile = pNeighbor->aTiles;
                pTile->apNext[0] = pNeighborTile;
                pTile->apNext[1] = pNeighborTile;
                pTile->apNext[2] = pNeighborTile;
                pTile->apNext[3] = pNeighborTile;
                pNeighborTile->apPrev[0] = pTile;
                pNeighborTile->apPrev[1] = pTile;
                pNeighborTile->apPrev[2] = pTile;
                pNeighborTile->apPrev[3] = pTile;
            } else {
                switch (pSegment->nForkEvent) {
                default:
                    pOther = pNeighbor->apTiles[pNeighbor->bChannel];
                    pTile->apNext[0] = pOther;
                    pTile->apNext[1] = pOther;
                    pTile->apNext[2] = pOther;
                    pTile->apNext[3] = pOther;
                    pOther->apPrev[0] = pTile;
                    pOther->apPrev[1] = pTile;
                    pOther->apPrev[2] = pTile;
                    pOther->apPrev[3] = pTile;
                    pOther = pNeighbor->apTiles[1 - pNeighbor->bChannel];
                    pOther->apPrev[0] = pOther;
                    pOther->apPrev[1] = pOther;
                    pOther->apPrev[2] = pOther;
                    pOther->apPrev[3] = pOther;
                    break;
                case TILE_AFTER_MERGE:
                case TILE_AFTER_SPLIT:
                    break;
                case TILE_BEFORE_SPLIT:
                    pTile->apNext[0] = pNeighbor->apTiles[0];
                    pTile->apNext[1] = pNeighbor->apTiles[1];
                    pTile->apNext[2] = pNeighbor->apTiles[2];
                    pTile->apNext[3] = pNeighbor->apTiles[3];
                    pOther = pNeighbor->aTiles;
                    pOther->apPrev[0] = pTile;
                    pOther->apPrev[1] = pTile;
                    pOther->apPrev[2] = pTile;
                    pOther->apPrev[3] = pTile;
                    pNeighborTile = &pNeighbor->aTiles[1];
                    pNeighborTile->apPrev[0] = pTile;
                    pNeighborTile->apPrev[1] = pTile;
                    pNeighborTile->apPrev[2] = pTile;
                    pNeighborTile->apPrev[3] = pTile;
                    break;
                case TILE_BEFORE_MERGE:
                    break;
                }
            }
        } else if (pNeighbor->bBranchCount == 1) {
            switch (pSegment->nForkEvent) {
            default:
                pOther = &pSegment->aTiles[pSegment->bChannel];
                pNeighborTile = pNeighbor->aTiles;
                pOther->apNext[0] = pNeighborTile;
                pOther->apNext[1] = pNeighborTile;
                pOther->apNext[2] = pNeighborTile;
                pOther->apNext[3] = pNeighborTile;
                pNeighborTile->apPrev[0] = pOther;
                pNeighborTile->apPrev[1] = pOther;
                pNeighborTile->apPrev[2] = pOther;
                pNeighborTile->apPrev[3] = pOther;
                pOther = &pSegment->aTiles[1 - pSegment->bChannel];
                pOther->apNext[0] = pOther;
                pOther->apNext[1] = pOther;
                pOther->apNext[2] = pOther;
                pOther->apNext[3] = pOther;
                break;
            case TILE_AFTER_MERGE:
            case TILE_AFTER_SPLIT:
            case TILE_BEFORE_SPLIT:
                break;
            case TILE_BEFORE_MERGE:
                pNeighborTile = pNeighbor->aTiles;
                pNeighborTile->apPrev[0] = pSegment->apTiles[0];
                pNeighborTile->apPrev[1] = pSegment->apTiles[1];
                pNeighborTile->apPrev[2] = pSegment->apTiles[2];
                pNeighborTile->apPrev[3] = pSegment->apTiles[3];
                pTile->apNext[0] = pNeighborTile;
                pTile->apNext[1] = pNeighborTile;
                pTile->apNext[2] = pNeighborTile;
                pTile->apNext[3] = pNeighborTile;
                pOther = &pSegment->aTiles[1];
                pOther->apNext[0] = pNeighborTile;
                pOther->apNext[1] = pNeighborTile;
                pOther->apNext[2] = pNeighborTile;
                pOther->apNext[3] = pNeighborTile;
                break;
            }
        } else {
            pOther = pNeighbor->aTiles;
            pTile->apNext[0] = pOther;
            pTile->apNext[1] = pOther;
            pTile->apNext[2] = pOther;
            pTile->apNext[3] = pOther;
            pOther->apPrev[0] = pTile;
            pOther->apPrev[1] = pTile;
            pOther->apPrev[2] = pTile;
            pOther->apPrev[3] = pTile;
            pOther = &pSegment->aTiles[1];
            pNeighborTile = &pNeighbor->aTiles[1];
            pOther->apNext[0] = pNeighborTile;
            pOther->apNext[1] = pNeighborTile;
            pOther->apNext[2] = pNeighborTile;
            pOther->apNext[3] = pNeighborTile;
            pNeighborTile->apPrev[0] = pOther;
            pNeighborTile->apPrev[1] = pOther;
            pNeighborTile->apPrev[2] = pOther;
            pNeighborTile->apPrev[3] = pOther;
        }
    }
    SetupTileRendering(pSegment->apTiles[pStrip->nActive],
                       &pStrip->aChannels[pStrip->nActive], pStrip->bForward);
    if ((signed char)pSegment->bBranchCount > 1)
        SetupTileRendering(pSegment->apTiles[1 - pStrip->nActive],
                           &pStrip->aChannels[1 - pStrip->nActive], pStrip->bForward);
    if (pStrip->bForward) pNeighbor = pSegment->pPrev;
    else pNeighbor = pSegment;
    if (pNeighbor->nForkEvent != -1) {
        if (pNeighbor->bBranchCount == 1) UpdateTileRenderState(pNeighbor->apTiles[0]);
        else if (pNeighbor->nForkEvent != TILE_BEFORE_MERGE) {
            UpdateTileRenderState(pNeighbor->apTiles[pStrip->nActive]);
            UpdateTileRenderState(pNeighbor->apTiles[1 - pStrip->nActive]);
        }
    }
    if (pStrip->nChannels > 1) ReconcileForkProfiles(pSegment, pStrip->bForward);
}

// ResetTileRendering @ 0x004551c0 -- __fastcall(ECX = embedded 0x164-byte tile state).
// Leave links intact while resetting geometry limits and per-frame flags.
// FUNCTION: ROADRASH 0x004551c0
void __fastcall ResetTileRendering(struct RoadTile *pTile)
{
    pTile->bEventFlags = 0;
    pTile->abSideSprite[0] = 0;
    pTile->abSideSprite[1] = 0;
    pTile->nRightWidth = 0x200;
    pTile->nLeftWidth = 0x200;
    pTile->nCurveAngle = 0;
    pTile->nCurve = 0;
    pTile->nGrade = 0;
    pTile->nElevation = 0;
    pTile->nCenter = 0;
    pTile->bLaneFlags = TILE_DEFAULT_LANE_FLAGS;
    pTile->anRoadEdge[0] = -500;
    pTile->anRoadEdge[1] = 500;
    pTile->nRoadWidth = 1000;
    pTile->anOuterEdge[0] = -650;
    pTile->anOuterEdge[1] = 650;
    pTile->anShoulderHeight[0] = 0;
    pTile->anShoulderHeight[1] = 0;
    pTile->nLaneRight = 500;
    pTile->nLaneLeft = -500;
    pTile->anShoulderWidth[0] = 150;
    pTile->anShoulderWidth[1] = 150;
}

// ResetRingSegment @ 0x00455260 -- __fastcall(ECX = 0x2f8-byte ring segment).
// Both embedded tiles point back to this segment, with the first initially selected.
// FUNCTION: ROADRASH 0x00455260
void __fastcall ResetRingSegment(struct RingSegment *pSegment)
{
    struct RoadTile *pTile;

    pSegment->nPosition = 0;
    pTile = pSegment->aTiles;
    pSegment->aTiles[0].pSegment = pSegment;
    pSegment->apTiles[2] = pTile;
    pSegment->apTiles[3] = pTile;
    pSegment->apTiles[0] = pTile;
    pSegment->apTiles[1] = pTile;
    pSegment->aTiles[1].pSegment = pSegment;
    pSegment->nBranchGap = 0;
    pSegment->bBranchCount = 1;
    pSegment->nForkEvent = -1;
    pSegment->nBranchSpread = 0;
    ResetTileRendering(pTile);
    ResetTileRendering(&pSegment->aTiles[1]);
}

// ShutdownTileRenderer @ 0x004552b0 -- no arguments, declared __cdecl.
// Destroys the tile pool, releases the rejoin edges and the tree's fork snapshots,
// and forgets the pool and the tree root unconditionally.
// FUNCTION: ROADRASH 0x004552b0
void ShutdownTileRenderer(void)
{
    DestroyObjectPool(g_pTilePool);
    g_pTilePool = 0;
    ReleaseRejoinEdges();
    ReleaseTreeSnapshots(g_pTileTreeRoot);
    g_pTileTreeRoot = 0;
}

// InitializeTileRendering @ 0x004552e0 -- __fastcall(ECX = course tree root, EDX = track origin).
// Builds the 128-record ring, streams a full 0x8000-position window and puts the rejoin
// window's leading edge 91 tiles and its trailing edge 14 tiles past the scroll base.
// Ring records contain two 0x164-byte tiles, one per branch.
// FUNCTION: ROADRASH 0x004552e0
void __fastcall InitializeTileRendering(struct TileNode *pCourseTree, int nBase)
{
    struct RingSegment *pSegment;
    int nIndex, nOffset;
    struct RoadTile *pTile;
    struct RingSegment **pSlot;

    g_nFinishLinePosition = 0;
    g_pTileTreeRoot = pCourseTree;
    g_pTilePool = CreateObjectPool(0xec, 20, 0);
    g_bTrackWalkCompleted = 0;
    WalkTileTrackTree(pCourseTree);
    g_bTrackWalkCompleted = 1;
    CalculateSegmentFinishDistances(pCourseTree, -1);
    MarkTileNode(pCourseTree, 0, 0);
    g_bTileRenderingInitialized = 0;
    InitializeRejoinEdges();
    CreateStrip(&g_TileStripForwardTraversal, pCourseTree, 1);
    CreateStrip(&g_TileStripReverseTraversal, pCourseTree, 0);
    g_nTrackPosition = nBase;
    g_nRenderFarClip = nBase + 0x5000;
    nBase -= 0x3000;
    g_nTrackScrollBase = nBase;
    SeekTileStrip(&g_TileStripForwardTraversal, nBase);
    SeekTileStrip(&g_TileStripReverseTraversal, g_nTrackScrollBase);
    pSegment = g_aRingSegments;
    for (pSlot = g_pSegmentTable; pSlot < g_pSegmentTable + TILE_RING_COUNT; ++pSlot) {
        *pSlot = pSegment;
        ++pSegment;
    }
    for (nIndex = 0; nIndex < TILE_RING_COUNT; ++nIndex) {
        pSegment = g_pSegmentTable[nIndex];
        pSegment->pNext = g_pSegmentTable[(nIndex + 1) & (TILE_RING_COUNT - 1)];
        pSegment->pPrev = g_pSegmentTable[(nIndex - 1) & (TILE_RING_COUNT - 1)];
        pSegment->aTiles[0].apNext[0] = pSegment->pNext->aTiles;
        pSegment->aTiles[0].apNext[1] = pSegment->pNext->aTiles;
        pSegment->aTiles[0].apNext[2] = pSegment->pNext->aTiles;
        pSegment->aTiles[0].apNext[3] = pSegment->pNext->aTiles;
        pSegment->aTiles[1].apNext[0] = &pSegment->pNext->aTiles[1];
        pSegment->aTiles[1].apNext[1] = &pSegment->pNext->aTiles[1];
        pSegment->aTiles[1].apNext[2] = &pSegment->pNext->aTiles[1];
        pSegment->aTiles[1].apNext[3] = &pSegment->pNext->aTiles[1];
        pSegment->aTiles[0].apPrev[0] = pSegment->pPrev->aTiles;
        pSegment->aTiles[0].apPrev[1] = pSegment->pPrev->aTiles;
        pSegment->aTiles[0].apPrev[2] = pSegment->pPrev->aTiles;
        pSegment->aTiles[0].apPrev[3] = pSegment->pPrev->aTiles;
        pSegment->aTiles[1].apPrev[0] = &pSegment->pPrev->aTiles[1];
        pSegment->aTiles[1].apPrev[1] = &pSegment->pPrev->aTiles[1];
        pSegment->aTiles[1].apPrev[2] = &pSegment->pPrev->aTiles[1];
        pSegment->aTiles[1].apPrev[3] = &pSegment->pPrev->aTiles[1];
    }
    pSegment = g_pSegmentTable[TILE_RING_INDEX(g_nTrackScrollBase)];
    for (nOffset = 0; nOffset < 0x8000; nOffset += 256) {
        ResetRingSegment(pSegment);
        pSegment->nPosition = g_nTrackScrollBase + nOffset;
        pSegment = pSegment->pNext;
    }
    for (nOffset = 0; nOffset < 0x8000; nOffset += 256) {
        UpdateTrackSegment(g_nTrackScrollBase + nOffset, &g_TileStripForwardTraversal);
        AdvanceTileStrip(&g_TileStripForwardTraversal, 256);
    }
    pTile = g_pSegmentTable[TILE_RING_INDEX(g_nTrackScrollBase)]->apTiles[0];
    AllocateRejoinEdgeNode(pTile, g_nTrackScrollBase, 1);
    AllocateRejoinEdgeNode(pTile, g_nTrackScrollBase, 0);
    // Both edges start on this tile: its road node's TILE_NODE_REJOIN_EDGE slots 0 and 1.
    ((DWORD *)pTile->pNode)[6] = (DWORD)pTile;
    ((DWORD *)pTile->pNode)[7] = (DWORD)pTile;
    for (nIndex = 0; nIndex < 91; ++nIndex) AdvanceRejoinEdge(1, 256);
    for (nIndex = 0; nIndex < 14; ++nIndex) AdvanceRejoinEdge(0, 256);
    g_bTileRenderingReady = 1;
    g_bTileRenderingInitialized = 1;
}

// The reverse-strip test. EA's anniversary image keeps this procedure directly after IsForwardStrip's
// counterpart. Its incremental link prunes nothing; retail's reference pass drops every procedure
// nothing calls, and the strip it names is still in retail. The address below belongs to the anniversary
// image; see tools/filecheck/striptest/README.md for verification and limits.

// IsReverseStrip @ 0x00474960 (anniversary) -- __fastcall(ECX = strip), boolean in AL.
// Defined after CopyForkGrades: defined ahead of it, it swaps the base and index of one load there.
BYTE __fastcall IsReverseStrip(struct TileStrip *pStrip)
{
    return pStrip == &g_TileStripReverseTraversal;
}
