#if defined(_WIN64)
#include "../compat/pglc_native.h"
#endif
#include "../compat/draw_distance_bridge.h"
#include "../compat/building_end_faces_bridge.h"
#include "../compat/upstream_declarations.h"
#include "RENDERVIEW.H"
#include "RENDERNODE.H"
#include "CAMERAFRAME.H"

extern struct RenderNode *g_pDefaultRenderTemplate;
extern int g_nViewWidth, g_nViewHeight, g_anPerspectiveScale[], g_nFullDetailCutoffSegment;
extern BYTE g_abFloorLog2[];

// TILEGEOM.H's bEventFlags bits and building bShape; including that header moves EmitBuildingFront.
#define TILE_EVENT_START 0x08
#define TILE_EVENT_BEFORE_END 0x10
#define TILE_SHAPE_RBLD 0
// The dwPixc shades these nodes are drawn at; a hill band's shade runs from 0 to EDGE_SHADE_FULL.
#define EDGE_SHADE_FULL 0x1f
#define EDGE_SHADE_CROSS_STREET 0x08
#define EDGE_SHADE_END_FACE 0x06
// The most building faces EmitCrossStreetSpriteRun collects, on near segments; far ones take half.
#define CROSS_STREET_FACES 16
// MAFSTREAM.H's values; including that header moves EmitBuildingFront.
#define MAF_ENTRY_BANK_MASK 0xc0
#define MAF_ENTRY_INDEX_MASK 0x3f

void *__fastcall GetMafLeaf(DWORD dwEntry, DWORD dwTable, DWORD dwLeaf);
void __fastcall FillNodeRectFromSpan(struct RenderNode *pNode, int *pSpan);
struct RenderNode *__fastcall ReserveRenderPoolSlot(struct RenderNode *pTemplate);
struct RenderNode *__fastcall ResolveShapeLodForQuad(void **ppSlots, BYTE *pSprites, int nLeaf, int nIndex, POINT *pQuad);
void __fastcall RebindFirstSpriteCell(struct RenderNode *pNode, int nPixc);
struct RenderNode *__fastcall PrepareSideRowShape(struct TileView *pView, int nSide, POINT *pQuad);

enum { EDGE_TILE_RUN = 16, EDGE_FLAT_COLOR = 0x4d };

// ResolveEventShapeForQuad @ 0x0040b9b0 -- __fastcall(ECX = cached resource slot, EDX = view), stack = leaf, quad, RET 8.
// The tile's shared sprite byte is resolved through BANK_TABLE_EVENT_ART once, then sized by
// the quad's absolute top width and left height.
// FUNCTION: ROADRASH 0x0040b9b0
struct RenderNode *__fastcall ResolveEventShapeForQuad(void **ppResource, struct TileView *pView, int nLeaf, POINT *pQuad)
{
    int nWidth, nHeight;

    if (!*ppResource) {
        *ppResource = rr95_draw_art(pView->pTile, pView->pTile->bEventParam, BANK_TABLE_EVENT_ART, -1, nLeaf);
        if (!*ppResource) return 0;
    }
    nWidth = pQuad[1].x - pQuad[0].x;
    if (nWidth < 0) nWidth = -nWidth;
    nHeight = pQuad[3].y - pQuad[0].y;
    if (nHeight < 0) nHeight = -nHeight;
    return PrepareResourceNode(*ppResource, nWidth, nHeight);
}

// EmitRoadEdgeTileRun @ 0x0040ba10 -- __fastcall(ECX = view, EDX = side).
// Steps up to sixteen edge strips outward from the curb. Plain tiles also lay a ground slab under each strip.
// TILE_EVENT_START tiles step from the next view's depth instead, after one flat quad from the screen edge that spans
// the rows between the crossing corner and the nearer slot's road edge (pOwner[-1].apViews[0]). That arm still
// advances the ground span it never sets, as retail does.
// FUNCTION: ROADRASH 0x0040ba10
void __fastcall EmitRoadEdgeTileRun(struct TileView *pView, int nSide)
{
    struct RoadTile *pTile = pView->pTile;
    struct TileView *pNext = pView->apNext[nSide];
    int nOffset = pTile->anShoulderWidth[nSide];
    int nDepth, aSpan[4];
    POINT aQuad[4];
    struct TileView *pGap;
    struct RenderNode *pNode;
    int nNearStep, nFarStep, nRun;

    if (nOffset < 0) nOffset = -nOffset;
    if (pTile->bEventFlags & TILE_EVENT_START) {
        nDepth = pNext->nDepth;
        nNearStep = rr95_draw_scale(nDepth) << 8;
        nFarStep = rr95_draw_scale(nDepth - nOffset) << 8;
        aQuad[0].x = pNext->aptOuterEdge[nSide].x;
        if (!nSide) aQuad[0].x -= nNearStep;
        aQuad[0].y = pNext->aptRoadEdge[nSide].y;
        aQuad[1].x = aQuad[0].x + nNearStep;
        aQuad[3] = pView->aptCrossCorner[nSide];
        if (!nSide) aQuad[3].x -= nFarStep;
        aQuad[2].x = aQuad[3].x + nFarStep;
        if (VIEW_BOTTOM_Y > aQuad[3].y && (pGap = pView->pOwner[-1].apViews[0]) != 0) {
            POINT aFlat[4];

            if (!nSide) {
                aFlat[2].x = pView->aptOuterEdge[nSide].x;
                aFlat[1].x = aQuad[2].x;
                aFlat[3].y = aFlat[2].y = pGap->aptRoadEdge[nSide].y;
                aFlat[0].y = aFlat[1].y = aQuad[3].y;
                aFlat[0].x = aFlat[3].x = 0;
            } else {
                aFlat[3].x = pView->aptOuterEdge[nSide].x;
                aFlat[0].x = aQuad[3].x;
                aFlat[3].y = aFlat[2].y = pGap->aptRoadEdge[nSide].y;
                aFlat[0].y = aFlat[1].y = aQuad[3].y;
                aFlat[1].x = aFlat[2].x = VIEW_RIGHT_X;
            }
            EmitFlatColorQuad(aFlat, EDGE_FLAT_COLOR);
        }
        if (!nSide) {
            nFarStep = -nFarStep;
            nNearStep = -nNearStep;
        }
        nRun = 0;
        do {
            if (!nSide ? aQuad[1].x <= 0 : VIEW_RIGHT_X <= aQuad[0].x) return;
            pNode = ResolveShapeLodForQuad(pView->pBucket->apLeafShape[2],
                                               pView->pTile->abEdgeSprite, 2, nSide, aQuad);
            PushHorizontalQuadNode(pNode, aQuad);
            aSpan[3] += nFarStep;
            aSpan[1] += nFarStep;
            aQuad[0].x += nNearStep;
            aQuad[1].x += nNearStep;
            aQuad[2].x += nFarStep;
            aQuad[3].x += nFarStep;
        } while (++nRun < EDGE_TILE_RUN);
    } else {
        nDepth = pView->nDepth;
        nFarStep = rr95_draw_scale(nOffset + nDepth) << 8;
        nNearStep = rr95_draw_scale(nDepth) << 8;
        aSpan[1] = pView->aptOuterEdge[nSide].x;
        if (!nSide) aSpan[1] -= nNearStep;
        aSpan[3] = aSpan[1] + nNearStep;
        aSpan[2] = pView->nScreenY;
        aSpan[0] = pView->aptRoadEdge[nSide].y;
        aQuad[0] = pView->aptCrossCorner[nSide];
        if (!nSide) aQuad[0].x -= nFarStep;
        aQuad[1].x = aQuad[0].x + nFarStep;
        aQuad[2].x = aSpan[3];
        aQuad[3].x = aSpan[1];
        aQuad[3].y = aSpan[0];
        if (!nSide) {
            nNearStep = -nNearStep;
            nFarStep = -nFarStep;
        }
        nRun = 0;
        do {
            if (!nSide ? aQuad[1].x <= 0 : VIEW_RIGHT_X <= aQuad[0].x) return;
            pNode = ResolveShapeLodForQuad(pView->pBucket->apLeafShape[3],
                                               pView->pTile->abEdgeSprite, 3, nSide, aQuad);
            pNode = ReserveRenderPoolSlot(pNode);
            FillNodeRectFromSpan(pNode, aSpan);
            pNode = ResolveShapeLodForQuad(pView->pBucket->apLeafShape[2],
                                               pView->pTile->abEdgeSprite, 2, nSide, aQuad);
            PushHorizontalQuadNode(pNode, aQuad);
            aSpan[3] += nNearStep;
            aSpan[1] += nNearStep;
            aQuad[0].x += nFarStep;
            aQuad[1].x += nFarStep;
            aQuad[2].x += nNearStep;
            aQuad[3].x += nNearStep;
        } while (++nRun < EDGE_TILE_RUN);
    }
}

void __fastcall EmitEdgeBlockQuads(struct EdgeBlock *pBlock);
void __fastcall EmitEdgeBlockSprites(struct EdgeBlock *pBlock);
void __fastcall MapNodeToVerticalQuad(struct RenderNode *pSprite, POINT *pCorner);
void __fastcall DispatchRoadsideByTileType(struct TileView *pView, int nSide);

// HILLBANDS.C repeats EDGE_PROP_NEAR, and FORK_EVENT_SPLIT_SPAN is TILEFORK.H's: one shared definition
// of either moves EmitBuildingFront.
enum { EDGE_PROP_NEAR = 0x4d2, FORK_EVENT_SPLIT_SPAN = 5 };

// ResolveShapeLodForQuad @ 0x0040bd80 -- __fastcall(ECX = resource slots, EDX = sprite bytes), stack = leaf, index, quad, RET 0xc.
// Slot nIndex is resolved through BANK_TABLE_EDGE_SPRITES once, then sized by the quad's absolute
// top width and left height.
// FUNCTION: ROADRASH 0x0040bd80
struct RenderNode *__fastcall ResolveShapeLodForQuad(void **ppSlots, BYTE *pSprites, int nLeaf, int nIndex, POINT *pQuad)
{
    int nWidth, nHeight;

    if (!ppSlots[nIndex]) {
        ppSlots[nIndex] = rr95_draw_art(CONTAINING_RECORD(pSprites, struct RoadTile, abEdgeSprite), pSprites[nIndex], BANK_TABLE_EDGE_SPRITES, -1, nLeaf);
        if (!ppSlots[nIndex]) return 0;
    }
    nWidth = pQuad[1].x - pQuad[0].x;
    if (nWidth < 0) nWidth = -nWidth;
    nHeight = pQuad[3].y - pQuad[0].y;
    if (nHeight < 0) nHeight = -nHeight;
    return PrepareResourceNode(ppSlots[nIndex], nWidth, nHeight);
}

// EmitEdgeFacePair @ 0x0040bde0 -- __fastcall(ECX = view, EDX = side), stack = sprite source, RET 4.
// Emits the curb face toward the next view, the band joining the two views, and
// a TILE_EVENT_BEFORE_END tile's end band. Near views hand the two faces to EmitEdgeBlockSprites
// and EmitEdgeBlockQuads; EDGE_FACE_EDGE_SPRITES uses the per-side sprite bytes instead of the
// event art.
// FUNCTION: ROADRASH 0x0040bde0
void __fastcall EmitEdgeFacePair(struct TileView *pView, int nSide, int nSource)
{
    int *pBound = &pView->pOwner->nClipY;
    struct TileView *pNext = pView->apNext[nSide];
    int nBound;
    char bFacing;
    struct RenderNode *pNode;
    POINT aQuad[4];
    struct EdgeBlock block;

    nBound = *pBound;
    aQuad[0] = pNext->aptRoadEdge[nSide];
    aQuad[3] = pView->aptRoadEdge[nSide];
    if (aQuad[0].y < aQuad[3].y && aQuad[0].y <= *pBound) {
        aQuad[1].x = pNext->aptOuterEdge[nSide].x;
        aQuad[2].x = pView->aptOuterEdge[nSide].x;
        if (!nSide) {
            if (aQuad[0].x < 0) return;
            if (VIEW_RIGHT_X < aQuad[1].x) return;
        } else {
            if (aQuad[1].x < 0) return;
            if (VIEW_RIGHT_X < aQuad[0].x) return;
        }
        if (nSource < 0)
            pNode = ResolveShapeLodForQuad(pView->pBucket->apLeafShape[0],
                                               pView->pTile->abEdgeSprite, 0, nSide, aQuad);
        else
            pNode = ResolveEventShapeForQuad(pView->pBucket->apLeafShape[0], pView, 2, aQuad);
        if (pView->nDepth < EDGE_PROP_NEAR) {
            block.nDepth = pNext->nDepth;
            block.pCorners = aQuad;
            block.ptEdge0Top.x = pNext->pTile->anRoadEdge[nSide] + pNext->nWorldX;
            block.ptEdge0Top.y = pNext->pTile->anShoulderHeight[nSide] + pNext->nWorldY;
            block.ptEdge0Bottom.x = pView->pTile->anRoadEdge[nSide] + pView->nWorldX;
            block.ptEdge0Bottom.y = pView->nWorldY + pView->pTile->anShoulderHeight[nSide];
            if (nSide == 1) {
                block.ptEdge1Top.x = pNext->pTile->anShoulderWidth[nSide] + block.ptEdge0Top.x;
                block.ptEdge1Bottom.x = pView->pTile->anShoulderWidth[nSide] + block.ptEdge0Bottom.x;
            } else {
                block.ptEdge1Top.x = block.ptEdge0Top.x - pNext->pTile->anShoulderWidth[nSide];
                block.ptEdge1Bottom.x = block.ptEdge0Bottom.x - pView->pTile->anShoulderWidth[nSide];
            }
            block.pTemplate = pNode;
            block.nSide = nSide;
            EmitEdgeBlockSprites(&block);
        } else PushHorizontalQuadNode(pNode, aQuad);
    }

    if (!nSide) bFacing = aQuad[3].x <= aQuad[0].x;
    else bFacing = aQuad[3].x >= aQuad[0].x;
    if (bFacing && (aQuad[0].y < nBound || aQuad[3].y < nBound)) {
        aQuad[1].x = aQuad[0].x;
        aQuad[1].y = pNext->nScreenY;
        aQuad[2].x = aQuad[3].x;
        aQuad[2].y = pView->nScreenY;
        if (nSource < 0)
            pNode = ResolveShapeLodForQuad(pView->pBucket->apLeafShape[1],
                                               pView->pTile->abEdgeSprite, 1, nSide, aQuad);
        else
            pNode = ResolveEventShapeForQuad(pView->pBucket->apLeafShape[1], pView, 3, aQuad);
        if (pView->nDepth < EDGE_PROP_NEAR) {
            block.ptEdge0Top.x = pNext->pTile->anRoadEdge[nSide] + pNext->nWorldX;
            block.ptEdge0Top.y = pNext->pTile->anShoulderHeight[nSide] + pNext->nWorldY;
            block.ptEdge1Top.x = block.ptEdge0Top.x;
            block.ptEdge1Top.y = pNext->nWorldY;
            block.ptEdge0Bottom.x = pView->pTile->anRoadEdge[nSide] + pView->nWorldX;
            block.ptEdge0Bottom.y = pView->pTile->anShoulderHeight[nSide] + pView->nWorldY;
            block.ptEdge1Bottom.x = block.ptEdge0Bottom.x;
            block.ptEdge1Bottom.y = pView->nWorldY;
            block.nLimitY = nBound;
            block.nDepth = pNext->nDepth;
            block.pCorners = aQuad;
            block.pTemplate = pNode;
            block.bInset = 1;
            block.nSide = nSide;
            EmitEdgeBlockQuads(&block);
        } else AppendMappedQuadNode(pNode, aQuad);
    }

    if ((pView->pTile->bEventFlags & TILE_EVENT_BEFORE_END) && pView->aptRoadEdge[nSide].y < nBound) {
        aQuad[0] = pView->aptRoadEdge[nSide];
        aQuad[1].x = pView->aptOuterEdge[nSide].x;
        aQuad[2].x = aQuad[1].x;
        aQuad[3].x = pView->aptRoadEdge[nSide].x;
        aQuad[3].y = pView->nScreenY;
        pNode = ResolveShapeLodForQuad(pView->pBucket->apLeafShape[1],
                                           pView->pTile->abEdgeSprite, 1, nSide, aQuad);
        PushHorizontalQuadNode(pNode, aQuad);
    }
}

void __fastcall EmitSplitGapFill(struct RenderSlot *pSlot);

#include "DYNFRAME.H"

enum { EDGE_DYNAMIC_FRAME = 12345678, EDGE_FRAME_REDECODE = 0x40 };

// EmitSplitRoadGeometry @ 0x0040c150 -- __fastcall(ECX = render slot, EDX = mode), stack = lean, RET 4.
// Mode 0 draws both halves' inner curbs and the median strip, plus its walls at
// lean 2 on FORK_EVENT_SPLIT_SPAN segments, or the gap fill at any other lean. Mode 1 adds the
// median cap on FORK_EVENT_SPLIT_SPAN segments before the inner roadsides; mode 2 draws only those.
// FUNCTION: ROADRASH 0x0040c150
void __fastcall EmitSplitRoadGeometry(struct RenderSlot *pSlot, int nMode, int nLean)
{
    struct TileView *pFar = pSlot->apViews[1];
    struct TileView *pNear = pSlot->apViews[0];
    struct RoadTile *pNearTile = pNear->pTile;
    struct RoadTile *pFarTile = pFar->pTile;
    struct TileView *pLeft, *pRight;
    POINT aQuad[4];
    struct RenderNode *pNode;

    switch (nMode) {
    case 0:
        switch (nLean) {
        case 1:
        case 2:
            EmitEdgeFacePair(pNear, 1, EDGE_FACE_EDGE_SPRITES);
            EmitEdgeFacePair(pFar, 0, EDGE_FACE_EDGE_SPRITES);
            pLeft = pSlot[1].apViews[0];
            pRight = pSlot[1].apViews[1];
            aQuad[0].x = pLeft->aptOuterEdge[1].x;
            aQuad[0].y = pLeft->aptRoadEdge[1].y;
            aQuad[1].x = pRight->aptOuterEdge[0].x;
            aQuad[1].y = pRight->aptRoadEdge[0].y;
            aQuad[2].x = pFar->aptOuterEdge[0].x;
            aQuad[2].y = pFar->aptRoadEdge[0].y;
            aQuad[3].x = pNear->aptOuterEdge[1].x;
            aQuad[3].y = pNear->aptRoadEdge[1].y;
            pNode = ResolveShapeLodForQuad(pNear->pBucket->apLeafShape[2],
                                                                pNearTile->abEdgeSprite, 2, 1, aQuad);
            AppendMappedQuadNode(pNode, aQuad);
            if (nLean == 2 && pSlot->pSegment->nForkEvent == FORK_EVENT_SPLIT_SPAN) {
                aQuad[0].x = pNear->aptOuterEdge[1].x;
                aQuad[0].y = pNear->aptRoadEdge[1].y;
                aQuad[1] = pNear->aptRoadEdge[1];
                aQuad[2].x = aQuad[1].x;
                aQuad[2].y = pNear->nScreenY;
                aQuad[3].x = aQuad[0].x;
                aQuad[3].y = aQuad[2].y;
                pNode = ResolveShapeLodForQuad(pNear->pBucket->apLeafShape[3],
                                               pNearTile->abEdgeSprite, 3, 1, aQuad);
                AppendMappedQuadNode(pNode, aQuad);
                aQuad[0].x = aQuad[1].x;
                aQuad[3].x = aQuad[2].x;
                aQuad[1].x = pFar->aptOuterEdge[0].x;
                aQuad[2].x = pFar->aptOuterEdge[0].x;
                pNode = ResolveShapeLodForQuad(pFar->pBucket->apLeafShape[3],
                                               pFarTile->abEdgeSprite, 3, 0, aQuad);
                AppendMappedQuadNode(pNode, aQuad);
                aQuad[0].x = aQuad[1].x;
                aQuad[3].x = aQuad[2].x;
                aQuad[1].x = pFar->aptRoadEdge[0].x;
                aQuad[2].x = pFar->aptRoadEdge[0].x;
                pNode = ResolveShapeLodForQuad(pFar->pBucket->apLeafShape[3],
                                               pFarTile->abEdgeSprite, 3, 0, aQuad);
                AppendMappedQuadNode(pNode, aQuad);
            }
            break;
        default:
            EmitSplitGapFill(pSlot);
        }
        return;
    case 1:
        if (pSlot->pSegment->nForkEvent == FORK_EVENT_SPLIT_SPAN) {
            aQuad[0].x = pNear->aptOuterEdge[1].x;
            aQuad[0].y = pNear->aptRoadEdge[1].y - pNear->aptProfile[1].y;
            aQuad[1].x = pFar->aptOuterEdge[0].x;
            aQuad[1].y = aQuad[0].y;
            aQuad[2].x = aQuad[1].x;
            aQuad[2].y = pFar->aptRoadEdge[0].y;
            aQuad[3].x = aQuad[0].x;
            aQuad[3].y = pNear->aptRoadEdge[1].y;
            pNode = PrepareSideRowShape(pNear, 1, aQuad);
            pNode->dwPixc = EDGE_SHADE_FULL;
            RebindFirstSpriteCell(pNode, EDGE_SHADE_FULL);
#if defined(_WIN64)
            if (pNode->pSource && ((struct DynamicFrame *)pNode->pSource)->dwMagic == EDGE_DYNAMIC_FRAME) ((struct DynamicFrame *)pNode->pSource)->dwFlags |= EDGE_FRAME_REDECODE;
#else
            if (((struct DynamicFrame *)pNode->pSource)->dwMagic == EDGE_DYNAMIC_FRAME) ((struct DynamicFrame *)pNode->pSource)->dwFlags |= EDGE_FRAME_REDECODE;
#endif
            MapNodeToVerticalQuad(ReserveRenderPoolSlot(pNode), aQuad);
        }
    case 2:
        DispatchRoadsideByTileType(pNear, 1);
        DispatchRoadsideByTileType(pFar, 0);
    }
}

// RebindFirstSpriteCell @ 0x0040c3f0 -- __fastcall(ECX = node, EDX = its dwPixc).
// Rebinds the node to its owning resource's first sprite cell unless it is the
// shared default template or its dwPixc is EDGE_SHADE_FULL.
// FUNCTION: ROADRASH 0x0040c3f0
void __fastcall RebindFirstSpriteCell(struct RenderNode *pNode, int nPixc)
{
#if defined(_WIN64)
    if (pNode && pNode != g_pDefaultRenderTemplate && nPixc != EDGE_SHADE_FULL) BindFirstSpriteCell(pNode->pResource);
#else
    if (pNode != g_pDefaultRenderTemplate && nPixc != EDGE_SHADE_FULL) BindFirstSpriteCell((struct PglcResource *)pNode->dwFrameOrResource);
#endif
}

// PrepareSideRowShape @ 0x0040c410 -- __fastcall(ECX = view, EDX = side), stack = quad, RET 4.
// Sizes the side's standing sprite by the quad's absolute top width and signed
// right height, falling back to the shared missing node.
// FUNCTION: ROADRASH 0x0040c410
struct RenderNode *__fastcall PrepareSideRowShape(struct TileView *pView, int nSide, POINT *pQuad)
{
    int nWidth = pQuad[1].x - pQuad[0].x;
    struct RenderNode *pNode;

    if (nWidth < 0) nWidth = -nWidth;
    pNode = PrepareResourceNode(pView->pBucket->apRowShape[nSide], nWidth, pQuad[2].y - pQuad[1].y);
    if (!pNode) pNode = g_pDefaultRenderTemplate;
    return pNode;
}

void __fastcall EmitBuildingEndFace(struct TileView *pView, int nSide);

// Defined in ROADSIDESPRITE.C: defined here, ahead of the tunnel portal data, it would move that data.
extern BYTE g_abCrossStreetRunLengths[4];

enum { EDGE_NO_SPRITE = 0xff };

// EmitCrossStreetSpriteRun @ 0x0040c450 -- __fastcall(ECX = view, EDX = side).
// Collects up to eight (sixteen on near segments) building faces outward along
// the cross street in runs of one sprite, then emits them back toward the road,
// one node per run. A sprite whose layout.bSizeIndex is 0 or 1 steps down one index.
// FUNCTION: ROADRASH 0x0040c450
void __fastcall EmitCrossStreetSpriteRun(struct TileView *pView, int nSide)
{
    struct RoadTile *pTile = pView->pTile;
    // Retail reads the sprite byte through the view, not pTile.
    int nSprite = pView->pTile->abSideSprite[nSide];
    int nMask, nRun, nBase, nIndex, nSeed, nPrevious, nLast, nHeight;
    struct RenderNode *pNode;
    int i, nCount, nStep, nScale, nFamily;
    BYTE abIndex[CROSS_STREET_FACES];
    struct PglcResource *apResource[CROSS_STREET_FACES];
    int aSpan[4];
    struct PglcResource *pResource;
    int *pSlotTile;

    if (nSprite == EDGE_NO_SPRITE && !pView->aptProfile[nSide].y) return;
    nFamily = nSprite & MAF_ENTRY_BANK_MASK;
    nBase = nSprite & MAF_ENTRY_INDEX_MASK;
    nMask = (1 << (g_abFloorLog2[nBase] + 1)) - 1;
    nScale = pTile->anShoulderWidth[nSide];
    if (nScale < 0) nScale = -nScale;
    nScale = rr95_draw_scale(pView->nDepth + nScale);
    nStep = nScale << 8;
    if (!nSide) nStep = -nStep;
    pSlotTile = &pView->pOwner->nTile;
    nCount = *pSlotTile > g_nFullDetailCutoffSegment ? CROSS_STREET_FACES / 2 : CROSS_STREET_FACES;
    aSpan[2] = pView->aptCrossCorner[nSide].y;
    aSpan[1] = pView->aptCrossCorner[nSide].x;
    aSpan[3] = nStep + aSpan[1];
    nRun = 0;
    pNode = 0;
    i = 0;
    pResource = 0;
    nPrevious = -1;
    nSeed = *pSlotTile + nSide;
    for (; i < nCount; ++i) {
        if (!(!nSide ? aSpan[3] - nStep > 0 : aSpan[1] - nStep < VIEW_RIGHT_X)) break;
        if (nRun <= 0) {
            nRun = g_abCrossStreetRunLengths[SeededRandomStub(&nSeed) & 3];
            if (!i && nRun < 4) nRun = 4;
            if (i && nBase) {
                nIndex = SeededRandomStub(&nSeed) & nMask;
                while (nIndex > nBase) nIndex -= nBase;
                if (nPrevious == nIndex && --nIndex < 0) nIndex = nBase;
            } else nIndex = nBase;
            pResource = rr95_draw_art(pTile, nIndex | nFamily, BANK_TABLE_SIDE_SPRITES, -1, -1);
#if defined(_WIN64)
            if (!rr95_pglc_is_resource(pResource)) return;
#else
            if (!pResource) return;
#endif
            if (pResource->layout.bSizeIndex <= 1) {
                if (--nIndex < 0) nIndex = nBase;
                pResource = rr95_draw_art(pTile, nIndex | nFamily, BANK_TABLE_SIDE_SPRITES, -1, -1);
#if defined(_WIN64)
                if (!rr95_pglc_is_resource(pResource)) return;
#else
                if (!pResource) return;
#endif
            }
        }
        nPrevious = nIndex;
        apResource[i] = pResource;
        abIndex[i] = (BYTE)nIndex;
        aSpan[1] += nStep;
        --nRun;
    }

    nLast = -1;
    aSpan[3] = aSpan[1];
    aSpan[1] -= nStep;
    while (--i >= 0) {
        nIndex = abIndex[i];
        if (nLast != nIndex) {
            pResource = apResource[i];
            // Retail tests the resource twice.
            if (pResource) nHeight = pResource->layout.bSizeIndex << 4;
            if (pResource) {
                aSpan[0] = aSpan[2] - nHeight * nScale;
                pNode = PrepareResourceNode(pResource, abs(nStep), nHeight * nScale);
                if (!pNode) pNode = g_pDefaultRenderTemplate;
                pNode->dwPixc = EDGE_SHADE_CROSS_STREET;
                RebindFirstSpriteCell(pNode, EDGE_SHADE_CROSS_STREET);
#if defined(_WIN64)
                if (pNode->pSource && ((struct DynamicFrame *)pNode->pSource)->dwMagic == EDGE_DYNAMIC_FRAME) ((struct DynamicFrame *)pNode->pSource)->dwFlags |= EDGE_FRAME_REDECODE;
#else
                if (((struct DynamicFrame *)pNode->pSource)->dwMagic == EDGE_DYNAMIC_FRAME) ((struct DynamicFrame *)pNode->pSource)->dwFlags |= EDGE_FRAME_REDECODE;
#endif
                FillNodeRectFromSpan(pNode, aSpan);
            }
        }
        if (!nSide ? aSpan[1] > 0 : VIEW_RIGHT_X > aSpan[1]) PushRenderNode(pNode);
        aSpan[3] = aSpan[1];
        aSpan[1] -= nStep;
        if (pNode) {
            pNode->nX = aSpan[1];
            SetQuadHorizontalExtent(pNode, aSpan);
        }
        nLast = nIndex;
    }
}

enum { EDGE_ROOF_COLOR = 0xfd, EDGE_ANGLED_CORNERS = TILE_EVENT_START | TILE_EVENT_BEFORE_END };

// EmitBuildingFront @ 0x0040c770 -- __fastcall(ECX = view, EDX = side).
// Draws the end face and roof, then the standing roadside sprite between this
// view and the next. With no sprite on this side only zero-height views get the
// end face and roof, and TILE_EVENT_BEFORE_END tiles only when the next tile is a building tile.
// FUNCTION: ROADRASH 0x0040c770
void __fastcall EmitBuildingFront(struct TileView *pView, int nSide)
{
    struct RoadTile *pTile = pView->pTile;
    int nNear, nFar;
    struct TileView *pNext;
    int nTop, nBottom;
    POINT *pNextEdge;
    LONG *pGround;
    POINT aQuad[4];
    struct RenderNode *pNode;

    if (pTile->abSideSprite[nSide] == EDGE_NO_SPRITE) {
        if (!pView->aptProfile[nSide].y &&
            (!(pTile->bEventFlags & TILE_EVENT_BEFORE_END) || pTile->apNext[0]->bShape == TILE_SHAPE_RBLD)) {
            EmitBuildingEndFace(pView, nSide);
            EmitBuildingRoof(pView, nSide);
        }
        return;
    }
    EmitBuildingEndFace(pView, nSide);
    EmitBuildingRoof(pView, nSide);
    pNext = pView->apNext[nSide];
    nNear = pView->aptProfile[nSide].y;
    nFar = pView->aptProfile[2 + nSide].y;
    if (pTile->bEventFlags & EDGE_ANGLED_CORNERS) {
        if (pTile->bEventFlags & TILE_EVENT_START) {
            aQuad[0].x = pView->aptCrossCorner[nSide].x;
            nTop = pView->aptCrossCorner[nSide].y;
            aQuad[0].y = nTop - nFar;
            aQuad[1].x = pView->aptOuterEdge[nSide].x;
            nBottom = pView->aptRoadEdge[nSide].y;
            aQuad[1].y = nBottom - nNear;
            aQuad[2].y = nBottom;
            aQuad[3].y = nTop;
        } else {
            aQuad[0].x = pNext->aptOuterEdge[nSide].x;
            aQuad[0].y = pNext->aptRoadEdge[nSide].y - nFar;
            aQuad[1].x = pView->aptCrossCorner[nSide].x;
            nBottom = pView->aptCrossCorner[nSide].y;
            aQuad[1].y = nBottom - nNear;
            aQuad[2].y = nBottom;
            aQuad[3].y = pNext->aptRoadEdge[nSide].y;
        }
    } else {
        pNextEdge = &pNext->aptRoadEdge[nSide];
        aQuad[0].x = pNext->aptOuterEdge[nSide].x;
        pGround = &pNextEdge->y;
        aQuad[0].y = *pGround - nFar;
        aQuad[1].x = pView->aptOuterEdge[nSide].x;
        nBottom = pView->aptRoadEdge[nSide].y;
        aQuad[1].y = nBottom - nNear;
        aQuad[2].y = nBottom;
        aQuad[3].y = *pGround;
    }
    if (!nSide) {
        if (aQuad[1].x >= aQuad[0].x) return;
    } else if (aQuad[1].x <= aQuad[0].x) return;
    if (aQuad[1].x > VIEW_RIGHT_X && aQuad[0].x > VIEW_RIGHT_X) return;
    if (aQuad[1].x < 0 && aQuad[0].x < 0) return;
    pNode = PrepareSideRowShape(pView, nSide, aQuad);
    pNode->dwPixc = EDGE_SHADE_FULL;
    RebindFirstSpriteCell(pNode, EDGE_SHADE_FULL);
#if defined(_WIN64)
    if (pNode->pSource && ((struct DynamicFrame *)pNode->pSource)->dwMagic == EDGE_DYNAMIC_FRAME) ((struct DynamicFrame *)pNode->pSource)->dwFlags |= EDGE_FRAME_REDECODE;
#else
    if (((struct DynamicFrame *)pNode->pSource)->dwMagic == EDGE_DYNAMIC_FRAME) ((struct DynamicFrame *)pNode->pSource)->dwFlags |= EDGE_FRAME_REDECODE;
#endif
    pNode = ReserveRenderPoolSlot(pNode);
    MapNodeToVerticalQuad(pNode, aQuad);
}

// EmitBuildingRoof @ 0x0040c930 -- __fastcall(ECX = view, EDX = side).
// Fills the roof from this view's sprite top to the next one's, both heights cut
// by 3/16 when the side's aptProfile[4 + nSide].x is set. Without a far height it fills the
// ground wedge to the next view instead, clipped at the screen edge it crosses.
// FUNCTION: ROADRASH 0x0040c930
void __fastcall EmitBuildingRoof(struct TileView *pView, int nSide)
{
    struct RoadTile *pTile = pView->pTile;
    struct TileView *pNext = pView->apNext[nSide];
    int nEdge = 0;
    int nFar = pView->aptProfile[2 + nSide].y;
    int nNear, nY;
    POINT aQuad[4];

    if (!nFar) {
        aQuad[2].y = pView->aptRoadEdge[nSide].y;
        aQuad[0].y = pNext->aptRoadEdge[nSide].y;
        if (aQuad[2].y <= aQuad[0].y) return;
        aQuad[3].x = aQuad[2].x = pView->aptOuterEdge[nSide].x;
        aQuad[0].x = pNext->aptOuterEdge[nSide].x;
        if (!nSide) {
            if (aQuad[2].x >= aQuad[0].x) return;
            if (aQuad[0].x <= nEdge) return;
            if (aQuad[2].x < nEdge) {
                nY = ((aQuad[2].y >> 12) * (aQuad[0].x >> 12) - (aQuad[0].y >> 12) * (aQuad[2].x >> 12)) /
                     ((aQuad[0].x - aQuad[2].x) >> 12) << 12;
                aQuad[2].x = nEdge;
                aQuad[3].x = nEdge;
                aQuad[2].y = nY;
            }
        } else {
            if (aQuad[2].x <= aQuad[0].x) return;
            nEdge = VIEW_RIGHT_X;
            if (nEdge <= aQuad[0].x) return;
            if (nEdge < aQuad[2].x) {
                nY = ((aQuad[2].y >> 12) * (aQuad[0].x >> 12) +
                      (((aQuad[0].y - aQuad[2].y) >> 12) * (nEdge >> 12) - (aQuad[0].y >> 12) * (aQuad[2].x >> 12))) /
                     ((aQuad[0].x - aQuad[2].x) >> 12) << 12;
                aQuad[2].x = nEdge;
                aQuad[3].x = nEdge;
                aQuad[2].y = nY;
            }
        }
        aQuad[3].y = aQuad[0].y;
        aQuad[1] = aQuad[0];
        EmitFlatColorQuad(aQuad, EDGE_ROOF_COLOR);
        return;
    }

    nNear = pView->aptProfile[nSide].y;
    if (pView->aptProfile[4 + nSide].x) {
        nNear -= (nNear >> 3) + (nNear >> 4);
        nFar -= (nFar >> 3) + (nFar >> 4);
    }
    if (pTile->bEventFlags & EDGE_ANGLED_CORNERS) {
        if (pTile->bEventFlags & TILE_EVENT_START) {
            aQuad[1].x = pView->aptOuterEdge[nSide].x;
            aQuad[1].y = pView->aptRoadEdge[nSide].y - nNear;
            aQuad[0].x = pView->aptCrossCorner[nSide].x;
            aQuad[0].y = pView->aptCrossCorner[nSide].y - nFar;
        } else {
            aQuad[1].x = pView->aptCrossCorner[nSide].x;
            aQuad[1].y = pView->aptCrossCorner[nSide].y - nNear;
            aQuad[0].x = pNext->aptOuterEdge[nSide].x;
            aQuad[0].y = pNext->aptRoadEdge[nSide].y - nFar;
        }
    } else {
        aQuad[1].x = pView->aptOuterEdge[nSide].x;
        aQuad[1].y = pView->aptRoadEdge[nSide].y - nNear;
        aQuad[0].x = pNext->aptOuterEdge[nSide].x;
        aQuad[0].y = pNext->aptRoadEdge[nSide].y - nFar;
    }
    if (aQuad[0].y >= aQuad[1].y) return;
    aQuad[3].x = pView->aptProfile[2 + nSide].x + aQuad[0].x;
    aQuad[3].y = aQuad[0].y;
    aQuad[2].x = pView->aptProfile[nSide].x + aQuad[1].x;
    aQuad[2].y = aQuad[1].y;
    if (!nSide) {
        if (aQuad[1].x >= aQuad[0].x) return;
    } else if (aQuad[1].x <= aQuad[0].x) return;
    if (aQuad[1].x > VIEW_RIGHT_X && aQuad[0].x > VIEW_RIGHT_X) return;
    if (aQuad[1].x < 0 && aQuad[0].x < 0) return;
    EmitFlatColorQuad(aQuad, EDGE_ROOF_COLOR);
}

// EmitBuildingEndFace @ 0x0040cbb0 -- __fastcall(ECX = view, EDX = side).
// Draws the end face where the next view's sprite stands taller than this one,
// as a camera-facing rectangle of that sprite's height and as wide as its
// aptProfile[nSide].x and aptProfile[2 + nSide].x widths added together.
// FUNCTION: ROADRASH 0x0040cbb0
void __fastcall EmitBuildingEndFace(struct TileView *pView, int nSide)
{
    struct TileView *pNext;
    DWORD dwHeight;
    int nWidth;
    int aSpan[4];
    struct RenderNode *pNode;

    if (pView->pTile->bEventFlags & TILE_EVENT_START) return;
    pNext = pView->apNext[nSide];
    if (!pNext || pNext->pTile->bShape != TILE_SHAPE_RBLD) return;
    dwHeight = pNext->aptProfile[nSide].y;
    if ((int)dwHeight - pView->aptProfile[2 + nSide].y <= 0) return;
    aSpan[1] = pNext->aptOuterEdge[nSide].x;
    aSpan[0] = pNext->aptRoadEdge[nSide].y - dwHeight;
    nWidth = pNext->aptProfile[2 + nSide].x + pNext->aptProfile[nSide].x;
    if (!nSide) {
        if (nWidth >= 0 || aSpan[1] < 0) return;
        pNode = PrepareResourceNode(pNext->pBucket->apRowShape[0], -nWidth, dwHeight);
    } else {
        if (nWidth <= 0 || VIEW_RIGHT_X <= aSpan[1]) return;
        pNode = PrepareResourceNode(pNext->pBucket->apRowShape[1], nWidth, dwHeight);
    }
    if (!pNode) pNode = g_pDefaultRenderTemplate;
    aSpan[3] = nWidth;
    aSpan[2] = dwHeight;
    pNode->dwPixc = EDGE_SHADE_END_FACE;
    RebindFirstSpriteCell(pNode, EDGE_SHADE_END_FACE);
#if defined(_WIN64)
    if (pNode->pSource && ((struct DynamicFrame *)pNode->pSource)->dwMagic == EDGE_DYNAMIC_FRAME) ((struct DynamicFrame *)pNode->pSource)->dwFlags |= EDGE_FRAME_REDECODE;
#else
    if (((struct DynamicFrame *)pNode->pSource)->dwMagic == EDGE_DYNAMIC_FRAME) ((struct DynamicFrame *)pNode->pSource)->dwFlags |= EDGE_FRAME_REDECODE;
#endif
    rr95_building_end_face(pNode, aSpan, pNext->pTile->aptProfile[nSide].y);
}

// BindRoadsideWallShapes @ 0x0040ccb0 -- __fastcall(ECX = tile view).
// Leaves 0 and 1 of BANK_TABLE_SIDE_SPRITES for each of the tile's two side sprites (abSideSprite) fill
// pBucket->apRowShape[0..3]. Declaring the row before the side index preserves VC4's ESI/EBP allocation.
// FUNCTION: ROADRASH 0x0040ccb0
void __fastcall BindRoadsideWallShapes(struct TileView *pView)
{
    int nGroup;
    void **ppRow;
    int nSide;

    for (nGroup = 0; nGroup <= 1; ++nGroup) {
        ppRow = &pView->pBucket->apRowShape[nGroup * 2];
        for (nSide = 0; nSide <= 1; ++nSide)
            ppRow[nSide] = rr95_draw_art(pView->pTile, pView->pTile->abSideSprite[nSide], BANK_TABLE_SIDE_SPRITES, -1, nGroup);
    }
}

// BindTunnelArchShapes @ 0x0040ccf0 -- __fastcall(ECX = tile view).
// Second-row missing/non-PGLC leaves reuse the first row. The fallback base is
// captured once, while each row's destination reloads pView->pBucket after callbacks.
// The selector temporary is a dword; a byte changes its spill and loop registers.
// FUNCTION: ROADRASH 0x0040ccf0
void __fastcall BindTunnelArchShapes(struct TileView *pView)
{
    DWORD dwEntry = pView->pTile->bEventParam;
    void **ppFallback = pView->pBucket->apArchShape;
    void **ppTarget;
    BYTE *pLeaf;
    int nGroup, nColumn;

    for (nGroup = 0; nGroup < ARCH_SHAPE_GROUPS; ++nGroup) {
        ppTarget = &pView->pBucket->apArchShape[nGroup * ARCH_SHAPE_COLUMNS];
        for (nColumn = 0; nColumn < ARCH_SHAPE_COLUMNS; ++nColumn) {
            pLeaf = rr95_draw_art(pView->pTile, dwEntry, BANK_TABLE_EVENT_ART, nGroup, nColumn);
            ppTarget[nColumn] = pLeaf;
#if defined(_WIN64)
            if (nGroup == 1 && !rr95_pglc_has_arch_prefix(pLeaf))
#else
            if (nGroup == 1 && (!pLeaf || *(DWORD *)(pLeaf - 8) != RESOURCE_MAGIC))
#endif
                ppTarget[nColumn] = ppFallback[nColumn];
        }
    }
}

extern POINT g_aptTunnelArchProfile[6];
DWORD *__fastcall GetRenderNodeSource(struct RenderNode *pNode, int nUnused);
int __fastcall ComputeVectorAngle(int nX, int nY);
int __fastcall MulFixedSigned(int nA, int nB);
int __fastcall LookupTangent(int nAngle);

extern int g_nTunnelPortalSegmentZ;
extern int g_nTunnelInsetSlopeX;
extern int g_nTunnelInsetSlopeY;
// Tunnel mouth cross-sections: the arch snapped to the sprite grid, and the wall profile.
extern POINT g_aPortalArchOutline[PORTAL_POINT_COUNT];
extern struct RenderNode *g_pRoadsideFillCel;
extern struct RenderNode *g_pTerrainStripCel;
extern POINT g_aPortalWallPoint[PORTAL_POINT_COUNT];

enum {
    TILE_SHAPE_TUNNEL = 3,
    TILE_SHAPE_RHIL = 4,
    TUNNEL_BORE_COLOR = 0xfd,
    FAR_RENDER_SLOT = RENDER_SLOT_COUNT - 3,
    ONE_PIXEL = 0x10000,
    TERRAIN_HORIZON_Y = 0x5e0000,
    TERRAIN_TILE_WIDTH = 0x1000000,
    ROADSIDE_GRID = ~0x3fff
};

// PrepareRoadsideWallShape @ 0x0040cd90 -- __fastcall(ECX = view, EDX = side), stack = quad, kind, RET 8.
// Sizes the side's resource for the quad: kind 0 by the approximate lengths of its top and
// right edges, any other kind by the absolute top width and the full left height.
// FUNCTION: ROADRASH 0x0040cd90
struct RenderNode *__fastcall PrepareRoadsideWallShape(struct TileView *pView, int nSide, POINT *pQuad, int nKind)
{
    struct PglcResource *pResource = pView->pBucket->apRowShape[nSide + nKind * 2];
    int nWidth, nHeight, nDX, nDY, nMin;

    if (!pResource) return 0;
    if (!nKind) {
        nDX = pQuad[1].x - pQuad[0].x;
        if (nDX < 0) nDX = -nDX;
        nDY = pQuad[1].y - pQuad[0].y;
        if (nDY < 0) nDY = -nDY;
        nMin = nDY < nDX ? nDY : nDX;
        nWidth = nDY - (nMin >> 1) + nDX;
        nDX = pQuad[1].x - pQuad[2].x;
        if (nDX < 0) nDX = -nDX;
        nDY = pQuad[1].y - pQuad[2].y;
        if (nDY < 0) nDY = -nDY;
        nMin = nDY < nDX ? nDY : nDX;
        nHeight = nDY - (nMin >> 1) + nDX;
    } else {
        nWidth = pQuad[1].x - pQuad[0].x;
        if (nWidth < 0) nWidth = -nWidth;
        nHeight = pQuad[3].y - pQuad[0].y;
        if (nHeight < 0) nHeight = -nHeight;
    }
    return PrepareResourceNode(pResource, nWidth, nHeight);
}

extern DWORD g_adwReciprocalTable[1024];
extern int g_nMinRenderSlotClipY;
void __fastcall SetQuadCornerRect(struct RenderNode *pSprite, int *pSpan);

// EmitTerrainBandTile @ 0x0040ce30 -- __fastcall(ECX = top/left/bottom/right span, EDX = split step).
// Emits one 256-pixel terrain tile with g_adwReciprocalTable entry 32 - 32 * step. A
// nonzero step moves the top down by step heights and fills the strip above with
// entry 32 * step; the only caller passes zero.
// FUNCTION: ROADRASH 0x0040ce30
void __fastcall EmitTerrainBandTile(int *pSpan, int nStep)
{
    struct RenderNode *pNode;
    int nTop, nBottom;

    if (pSpan[0] >= g_nMinRenderSlotClipY) return;
    nStep <<= 5;
    pNode = ReserveRenderPoolSlot(g_pTerrainStripCel);
    pNode->nHeight = g_adwReciprocalTable[32 - nStep];
    pSpan[3] = pSpan[1] + TERRAIN_TILE_WIDTH;
    nTop = pSpan[0];
    pSpan[0] = ((pSpan[2] - nTop) * nStep >> 5) + nTop;
    SetQuadCornerRect(pNode, pSpan);
    if (nStep && pSpan[0] < g_nMinRenderSlotClipY) {
        pNode->nHeight = g_adwReciprocalTable[nStep];
        nBottom = pSpan[2];
        pSpan[2] = pSpan[0];
        pSpan[0] = nTop;
        SetQuadCornerRect(pNode, pSpan);
        pSpan[2] = nBottom;
    }
}

// Each terrain band's shade is the flat fill's, ROADSIDE_FILL_SHADE below, plus the band.
#define TERRAIN_BAND_SHADE(n) (0x8000 + (n))

// FillTerrainBands @ 0x0040cec0 -- __fastcall(ECX = render slot, EDX = side), 0x5e in EAX.
// When the slot's outer roadside edge is below the horizon or the visibility bound,
// fills up to the horizon with three terrain bands tiled across the screen.
// FUNCTION: ROADRASH 0x0040cec0
int __fastcall FillTerrainBands(struct RenderSlot *pSlot, int nSide)
{
    struct TileView *pView = pSlot->apViews[0];
    int aSpan[4];
    int nLeft, nTop;

    aSpan[2] = pView->aptProfile[nSide + 2].y;
#if defined(_WIN64)
    if (g_pTerrainStripCel && (aSpan[2] > g_nMinRenderSlotClipY || aSpan[2] > TERRAIN_HORIZON_Y)) {
#else
    if (aSpan[2] > g_nMinRenderSlotClipY || aSpan[2] > TERRAIN_HORIZON_Y) {
#endif
        nLeft = -(g_nRenderSkyPan & (TERRAIN_TILE_WIDTH - 1));
        if (nLeft > 0) nLeft -= TERRAIN_TILE_WIDTH;
        g_pTerrainStripCel->dwPixc = TERRAIN_BAND_SHADE(1);
        aSpan[1] = pView->aptProfile[nSide + 2].x;
        while (aSpan[1] > 0) aSpan[1] -= TERRAIN_TILE_WIDTH;
        nTop = (aSpan[2] + TERRAIN_HORIZON_Y) / 2;
        aSpan[0] = nTop;
        while (aSpan[1] < VIEW_RIGHT_X) {
            EmitTerrainBandTile(aSpan, 0);
            aSpan[1] += TERRAIN_TILE_WIDTH;
        }
        g_pTerrainStripCel->dwPixc = TERRAIN_BAND_SHADE(2);
        aSpan[1] = nLeft;
        aSpan[2] = nTop;
        nTop = (nTop + TERRAIN_HORIZON_Y * 5) / 6;
        aSpan[0] = nTop;
        while (aSpan[1] < VIEW_RIGHT_X) {
            EmitTerrainBandTile(aSpan, 0);
            aSpan[1] += TERRAIN_TILE_WIDTH;
        }
        g_pTerrainStripCel->dwPixc = TERRAIN_BAND_SHADE(3);
        aSpan[1] = nLeft;
        aSpan[2] = nTop;
        aSpan[0] = TERRAIN_HORIZON_Y;
        while (aSpan[1] < VIEW_RIGHT_X) {
            EmitTerrainBandTile(aSpan, 0);
            aSpan[1] += TERRAIN_TILE_WIDTH;
        }
    }
    return TERRAIN_HORIZON_Y >> 16;
}

extern BYTE g_bCamInTunnel;

enum { ROADSIDE_CURB_LIFT = 0x6000, ROADSIDE_FILL_SHADE = 0x8000 };

// EmitRoadsideFlatQuad @ 0x0040d030 -- __fastcall(ECX = view, EDX = side).
// The flat roadside: one quad from the raised curb out to the outer edge when it
// faces the camera, a flat fill to the screen side when the outer edge leaves it
// there, and on tunnel tiles the quad up to the wall points in ptWallTop. Tunnel
// interiors are skipped while g_bCamInTunnel is set.
// FUNCTION: ROADRASH 0x0040d030
void __fastcall EmitRoadsideFlatQuad(struct TileView *pView, int nSide)
{
    struct TileView *pNext;
    POINT *pNextEdge;
    POINT aQuad[4];
    char bEmit;
    struct RenderNode *pNode;
    struct RenderNode *pShape;

    if (g_bCamInTunnel && pView->pTile->bShape == TILE_SHAPE_TUNNEL &&
        pView->apNext[0]->pTile->bShape == TILE_SHAPE_TUNNEL) return;
    pNext = pView->apNext[nSide];
    pNextEdge = &pNext->aptProfile[nSide];
    aQuad[0] = pNext->aptProfile[nSide];
    aQuad[1] = pView->aptProfile[nSide];
    aQuad[2] = pView->aptProfile[nSide + 2];
    aQuad[3] = pNext->aptProfile[nSide + 2];
    aQuad[0].y -= ROADSIDE_CURB_LIFT;
    aQuad[1].y -= ROADSIDE_CURB_LIFT;
    bEmit = 0;
    if (nSide == 1) {
        if (aQuad[1].x >= aQuad[0].x) {
            if (((aQuad[1].y - aQuad[2].y) >> 12) * ((aQuad[3].x - aQuad[2].x) >> 12) <
                ((aQuad[3].y - aQuad[2].y) >> 12) * ((aQuad[1].x - aQuad[2].x) >> 12) ||
                ((aQuad[3].y - aQuad[0].y) >> 12) * ((aQuad[1].x - aQuad[0].x) >> 12) <
                ((aQuad[1].y - aQuad[0].y) >> 12) * ((aQuad[3].x - aQuad[0].x) >> 12)) bEmit = 1;
        } else if (aQuad[1].x < VIEW_RIGHT_X) bEmit = 1;
    } else if (aQuad[1].x <= aQuad[0].x) {
        if (((aQuad[1].y - aQuad[2].y) >> 12) * ((aQuad[3].x - aQuad[2].x) >> 12) >
            ((aQuad[3].y - aQuad[2].y) >> 12) * ((aQuad[1].x - aQuad[2].x) >> 12) ||
            ((aQuad[3].y - aQuad[0].y) >> 12) * ((aQuad[1].x - aQuad[0].x) >> 12) >
            ((aQuad[1].y - aQuad[0].y) >> 12) * ((aQuad[3].x - aQuad[0].x) >> 12)) bEmit = 1;
    } else if (aQuad[1].x > 0) bEmit = 1;
    if (bEmit) {
        pShape = PrepareRoadsideWallShape(pView, nSide, aQuad, 0);
        pNode = AppendMappedQuadNode(pShape, aQuad);
        if (nSide == 1) pNode->dwFlags = (pNode->dwFlags & 0xfffaffff) | 0x20000;
        else pNode->dwFlags = (pNode->dwFlags & 0xfffcffff) | 0x40000;
    }

    if (VIEW_BOTTOM_Y > aQuad[3].y) {
        aQuad[0].x = aQuad[2].x;
        if (nSide == 1) {
            if (aQuad[3].x < VIEW_RIGHT_X || aQuad[2].x < VIEW_RIGHT_X) {
                bEmit = 1;
                if (aQuad[2].x < (g_nViewWidth - 0x100) << 16) aQuad[1].x = VIEW_RIGHT_X;
                else aQuad[1].x = aQuad[2].x + TERRAIN_TILE_WIDTH;
                if (aQuad[3].x < (g_nViewWidth - 0x100) << 16) aQuad[2].x = VIEW_RIGHT_X;
                else aQuad[2].x = aQuad[3].x + TERRAIN_TILE_WIDTH;
            } else bEmit = 0;
        } else if (aQuad[0].x < 0 && aQuad[3].x < 0) {
            bEmit = 1;
            if (aQuad[0].x > TERRAIN_TILE_WIDTH) {
                aQuad[2].x = 0;
                aQuad[1].x = 0;
            } else {
                aQuad[1].x = aQuad[0].x - TERRAIN_TILE_WIDTH;
                aQuad[2].x = aQuad[3].x - TERRAIN_TILE_WIDTH;
            }
        } else bEmit = 0;
    } else bEmit = 0;
#if defined(_WIN64)
    if (bEmit && g_pRoadsideFillCel) {
#else
    if (bEmit) {
#endif
        aQuad[0].y = aQuad[2].y;
        g_pRoadsideFillCel->dwPixc = ROADSIDE_FILL_SHADE;
        pNode = ReserveRenderPoolSlot(g_pRoadsideFillCel);
        pNode->nHeight = g_adwReciprocalTable[32];
        pNode->pSource = GetRenderNodeSource(pNode, 0);
        MapNodeToHorizontalQuad(pNode, aQuad);
    }

    if (pView->pTile->bShape != TILE_SHAPE_TUNNEL) return;
    aQuad[0] = pNext->ptWallTop;
    aQuad[1] = pView->ptWallTop;
    aQuad[2] = pView->aptProfile[nSide];
    aQuad[3] = *pNextEdge;
    bEmit = aQuad[1].x < aQuad[0].x;
    if (!nSide) bEmit = !bEmit;
    if (bEmit) {
        pShape = PrepareRoadsideWallShape(pView, nSide, aQuad, 0);
        AppendMappedQuadNode(pShape, aQuad);
    }
}

enum { PORTAL_WALL_OVERLAP = 0x20000, PORTAL_RING_OVERLAP = 0x14000 };

// EmitTunnelPortalQuads @ 0x0040d420 -- __fastcall(ECX = view).
// The tunnel mouth at the first tunnel tile: bridges the wall profile to the arch snapped to
// the sprite grid, rings the arch, and caps both road edges. The arch insets follow the road
// width and are recomputed only when the portal's track segment changes.
// FUNCTION: ROADRASH 0x0040d420
void __fastcall EmitTunnelPortalQuads(struct TileView *pView)
{
    int nSide;
    int nQuarter;
    int nAngle;
    int nWidth;
    int nInsetX, nInsetY;
    int i;
    int j;
    POINT *pArch;
    POINT aQuad[4];
    struct RenderNode *pRing;
    struct RenderNode *pCap;

    pView->aptArch[5].y = pView->nScreenY;
    pView->aptArch[0].y = pView->nScreenY;
    nSide = 0;
    if (pView->pTile->anBank[1][2] > 0) nSide = 1;
    switch (nSide) {
    case 0:
        g_aPortalWallPoint[0].x = pView->aptProfile[0].x;
        g_aPortalWallPoint[0].y = pView->aptProfile[0].y;
        g_aPortalWallPoint[1].x = pView->aptProfile[2].x;
        g_aPortalWallPoint[1].y = pView->aptProfile[2].y;
        g_aPortalWallPoint[5] = pView->aptProfile[1];
        g_aPortalWallPoint[4].x = pView->ptWallTop.x;
        g_aPortalWallPoint[4].y = (pView->ptWallTop.y - g_aPortalWallPoint[5].y) / 4 + pView->ptWallTop.y;
        g_aPortalWallPoint[2].x = g_aPortalWallPoint[1].x + MulFixedSigned(pView->ptWallTop.x - g_aPortalWallPoint[1].x,
            g_aptTunnelArchProfile[2].x << 8);
        g_aPortalWallPoint[2].y = g_aPortalWallPoint[1].y + MulFixedSigned(pView->ptWallTop.y - g_aPortalWallPoint[1].y,
            g_aptTunnelArchProfile[2].x << 8);
        g_aPortalWallPoint[3].x = g_aPortalWallPoint[1].x + MulFixedSigned(pView->ptWallTop.x - g_aPortalWallPoint[1].x,
            g_aptTunnelArchProfile[3].x << 8);
        g_aPortalWallPoint[3].y = g_aPortalWallPoint[1].y + MulFixedSigned(g_aPortalWallPoint[4].y - g_aPortalWallPoint[1].y,
            g_aptTunnelArchProfile[3].x << 8);
        break;
    case 1:
        g_aPortalWallPoint[5].x = pView->aptProfile[1].x;
        g_aPortalWallPoint[5].y = pView->aptProfile[1].y;
        g_aPortalWallPoint[4].x = pView->aptProfile[3].x;
        g_aPortalWallPoint[4].y = pView->aptProfile[3].y;
        g_aPortalWallPoint[0] = pView->aptProfile[0];
        g_aPortalWallPoint[1].x = pView->ptWallTop.x;
        g_aPortalWallPoint[1].y = (pView->ptWallTop.y - g_aPortalWallPoint[0].y) / 4 + pView->ptWallTop.y;
        g_aPortalWallPoint[3].x = MulFixedSigned(g_aPortalWallPoint[4].x - pView->ptWallTop.x,
            g_aptTunnelArchProfile[3].x << 8) + pView->ptWallTop.x;
        g_aPortalWallPoint[3].y = MulFixedSigned(g_aPortalWallPoint[4].y - pView->ptWallTop.y,
            g_aptTunnelArchProfile[3].x << 8) + pView->ptWallTop.y;
        g_aPortalWallPoint[2].x = MulFixedSigned(g_aPortalWallPoint[4].x - pView->ptWallTop.x,
            g_aptTunnelArchProfile[2].x << 8) + pView->ptWallTop.x;
        g_aPortalWallPoint[2].y = g_aPortalWallPoint[1].y + MulFixedSigned(g_aPortalWallPoint[4].y - g_aPortalWallPoint[1].y,
            g_aptTunnelArchProfile[2].x << 8);
        break;
    }

    nQuarter = (pView->nScreenY - pView->aptArch[1].y) / 4;
    pArch = pView->aptArch;
    g_aPortalArchOutline[0].x = (pArch->x - nQuarter) & ROADSIDE_GRID;
    g_aPortalArchOutline[0].y = pView->nScreenY & ROADSIDE_GRID;
    g_aPortalArchOutline[1].x = g_aPortalArchOutline[0].x;
    g_aPortalArchOutline[1].y = pView->aptArch[1].y & ROADSIDE_GRID;
    g_aPortalArchOutline[2].x = pView->aptArch[2].x & ROADSIDE_GRID;
    g_aPortalArchOutline[2].y = (pView->aptArch[2].y - nQuarter) & ROADSIDE_GRID;
    g_aPortalArchOutline[3].x = pView->aptArch[3].x & ROADSIDE_GRID;
    g_aPortalArchOutline[3].y = (pView->aptArch[3].y - nQuarter) & ROADSIDE_GRID;
    g_aPortalArchOutline[5].x = (pView->aptArch[5].x + nQuarter) & ROADSIDE_GRID;
    g_aPortalArchOutline[5].y = pView->nScreenY & ROADSIDE_GRID;
    g_aPortalArchOutline[4].x = g_aPortalArchOutline[5].x;
    g_aPortalArchOutline[4].y = pView->aptArch[4].y & ROADSIDE_GRID;
    if (pView->pOwner->nTile != g_nTunnelPortalSegmentZ) {
        nWidth = g_aptTunnelArchProfile[2].y - g_aptTunnelArchProfile[1].y;
        g_nTunnelPortalSegmentZ = pView->pOwner->nTile;
        nAngle = ComputeVectorAngle(
            (pView->pTile->anOuterEdge[1] - pView->pTile->anOuterEdge[0]) *
            g_aptTunnelArchProfile[2].x / 256,
            nWidth) << 16;
        nAngle = (0xc00000 - nAngle) / 2 - 0x400000;
        g_nTunnelInsetSlopeY = LookupTangent(nAngle >> 14) << 8;
        g_nTunnelInsetSlopeX = LookupTangent((0x200000 - nAngle) >> 14) << 8;
    }
    nQuarter >>= 8;
    nInsetY = (g_nTunnelInsetSlopeY >> 8) * nQuarter;
    nInsetX = (g_nTunnelInsetSlopeX >> 8) * nQuarter;
    g_aPortalArchOutline[1].y -= nInsetY;
    g_aPortalArchOutline[4].y -= nInsetY;
    g_aPortalArchOutline[2].x -= nInsetX;
    g_aPortalArchOutline[3].x += nInsetX;

    aQuad[0] = g_aPortalWallPoint[0];
    aQuad[3] = g_aPortalArchOutline[0];
    aQuad[0].x = g_aPortalWallPoint[0].x - PORTAL_WALL_OVERLAP;
    for (j = 0; j < PORTAL_POINT_COUNT - 1; j++) {
        aQuad[1] = g_aPortalWallPoint[j + 1];
        aQuad[2] = g_aPortalArchOutline[j + 1];
        pRing = PrepareRoadsideWallShape(pView, nSide, aQuad, 0);
        AppendMappedQuadNode(pRing, aQuad);
        aQuad[0] = aQuad[1];
        aQuad[3] = aQuad[2];
    }

    pRing = 0;
    aQuad[0] = g_aPortalArchOutline[0];
    aQuad[3] = pView->aptArch[0];
    aQuad[3].x += PORTAL_RING_OVERLAP;
    aQuad[0].x = g_aPortalArchOutline[0].x - PORTAL_RING_OVERLAP;
    for (i = 0; i < PORTAL_POINT_COUNT - 1; i++) {
        aQuad[1] = g_aPortalArchOutline[i + 1];
        aQuad[2] = pView->aptArch[i + 1];
        switch (i) {
        case 0:
            aQuad[1].x -= PORTAL_RING_OVERLAP;
            aQuad[2].x += PORTAL_RING_OVERLAP;
            break;
        case 1:
            aQuad[1].x -= PORTAL_RING_OVERLAP;
            aQuad[1].y -= PORTAL_RING_OVERLAP;
            aQuad[2].y += PORTAL_RING_OVERLAP;
            break;
        case 2:
            aQuad[1].x += PORTAL_RING_OVERLAP;
            aQuad[1].y -= PORTAL_RING_OVERLAP;
            aQuad[2].y += PORTAL_RING_OVERLAP;
            break;
        case 3:
        case 4:
            aQuad[1].x += PORTAL_RING_OVERLAP;
            aQuad[2].x -= PORTAL_RING_OVERLAP;
            break;
        }
        if (!pRing) pRing =
            ResolveEventShapeForQuad(pView->pBucket->apLeafShape[2], pView, 5, aQuad);
        AppendMappedQuadNode(pRing, aQuad);
        aQuad[0] = aQuad[1];
        aQuad[3] = aQuad[2];
    }

    pCap = 0;
    for (i = 0; i < ROAD_SIDE_COUNT; i++) {
        aQuad[0] = pView->aptRoadEdge[i];
        if (aQuad[0].x > 0 && aQuad[0].x < VIEW_RIGHT_X) {
            aQuad[1].x = pView->aptOuterEdge[i].x;
            aQuad[1].y = aQuad[0].y;
            aQuad[2].x = aQuad[1].x;
            aQuad[2].y = pView->nScreenY;
            aQuad[3].x = aQuad[0].x;
            aQuad[3].y = aQuad[2].y;
            if (!pCap) pCap =
                ResolveEventShapeForQuad(pView->pBucket->apLeafShape[3], pView, 4, aQuad);
            AppendMappedQuadNode(pCap, aQuad);
        }
    }
}

extern struct RenderSlot g_aRenderSlots[]; // common/LEVELRENDERCOMMON2.C

// EmitTunnelArchQuads @ 0x0040dac0 -- __fastcall(ECX = view).
// Both tunnel walls, the dark bore when the view belongs to the farthest render
// slot, then the six arch faces toward the next view; a missing sprite ends them.
// FUNCTION: ROADRASH 0x0040dac0
void __fastcall EmitTunnelArchQuads(struct TileView *pView)
{
    struct TileView *pNext;
    POINT aQuad[4];
    int aRect[4];
    int nFace;
    int nVariant;
    int nLod;
    int nWidth;
    int nHeight;
    int nDY, nMin;
    int bEmit;
    void *pShape;
    struct RenderNode *pNode;

    EmitEdgeFacePair(pView, 0, EDGE_FACE_EVENT_ART);
    EmitEdgeFacePair(pView, 1, EDGE_FACE_EVENT_ART);
    if (pView->nDepth < 0x40) return;
    pNext = pView->apNext[0];
    if (pView->pOwner->nTile ==
        rr95_draw_slots[rr95_draw_tiles - 1].nTile &&
        pNext->pTile->bShape == TILE_SHAPE_TUNNEL) {
        aRect[0] = pNext->aptArch[0].x >> 16;
        aRect[2] = pNext->aptArch[5].x >> 16;
        aRect[3] = pView->nScreenY >> 16;
        aRect[1] = pNext->aptArch[3].y >> 16;
        EmitFlatColorRect(aRect, TUNNEL_BORE_COLOR);
    }
    nLod = ((pView->pOwner->nTile & 3) + 1) >> 2;
    for (nFace = 0; nFace < 6; nFace++) {
        bEmit = 0;
        switch (nFace) {
        case 0:
            aQuad[0] = pNext->aptArch[0];
            aQuad[1] = pNext->aptArch[1];
            aQuad[2] = pView->aptArch[1];
            aQuad[3] = pView->aptArch[0];
            aQuad[0].y += ONE_PIXEL;
            aQuad[3].y += ONE_PIXEL;
            aQuad[1].x += ONE_PIXEL;
            aQuad[0].x += ONE_PIXEL;
            nHeight = aQuad[0].x - aQuad[3].x;
            if (nHeight > 0 && aQuad[1].x >= 0) {
                bEmit = 1;
                nWidth = aQuad[3].y - aQuad[2].y;
                nVariant = 2;
                aQuad[0].x &= ROADSIDE_GRID;
                aQuad[0].y &= ROADSIDE_GRID;
                aQuad[3].x &= ROADSIDE_GRID;
                aQuad[3].y &= ROADSIDE_GRID;
            }
            break;
        case 1:
            aQuad[0] = aQuad[1];
            aQuad[3] = aQuad[2];
            aQuad[1] = pNext->aptArch[2];
            aQuad[2] = pView->aptArch[2];
            aQuad[0].y += ONE_PIXEL;
            aQuad[1].y += ONE_PIXEL;
            aQuad[3].y += ONE_PIXEL;
            if (aQuad[1].x > 0 && aQuad[0].y > 0) {
                nVariant = 1;
                nWidth = aQuad[3].x - aQuad[2].x;
                if (nWidth < 0) nWidth = -nWidth;
                nDY = aQuad[3].y - aQuad[2].y;
                nMin = nDY < nWidth ? nDY : nWidth;
                nWidth = nWidth - (nMin >> 1) + nDY;
                nHeight = aQuad[3].x - aQuad[0].x;
                if (nHeight < 0) nHeight = -nHeight;
                nDY = aQuad[3].y - aQuad[0].y;
                if (nDY < 0) nDY = -nDY;
                nMin = nDY < nHeight ? nDY : nHeight;
                nHeight = nHeight - (nMin >> 1) + nDY;
                bEmit = 1;
            }
            break;
        case 2:
            nVariant = 0;
            aQuad[0] = aQuad[1];
            aQuad[0].x -= ONE_PIXEL;
            aQuad[3] = aQuad[2];
            aQuad[1].x = (pNext->aptArch[3].x + aQuad[0].x) >> 1;
            aQuad[2].x = (pView->aptArch[3].x + aQuad[3].x) >> 1;
            nHeight = aQuad[1].y - aQuad[3].y;
            nWidth = aQuad[2].x - aQuad[3].x;
            if (nHeight > 0 && aQuad[1].y > 0) bEmit = 1;
            break;
        case 3:
            aQuad[0].x = pNext->aptArch[3].x;
            aQuad[3].x = pView->aptArch[3].x;
            aQuad[0].y += ONE_PIXEL;
            if (nHeight > 0 && aQuad[1].y > 0) bEmit = 1;
            break;
        case 4:
            aQuad[1] = aQuad[0];
            aQuad[2] = aQuad[3];
            aQuad[0] = pNext->aptArch[4];
            aQuad[3] = pView->aptArch[4];
            aQuad[1].x -= ONE_PIXEL;
            aQuad[0].x -= ONE_PIXEL;
            if (aQuad[1].x < VIEW_RIGHT_X && aQuad[0].y > 0) {
                nVariant = 1;
                nWidth = aQuad[3].x - aQuad[2].x;
                if (nWidth < 0) nWidth = -nWidth;
                nDY = aQuad[3].y - aQuad[2].y;
                nMin = nDY < nWidth ? nDY : nWidth;
                nWidth = nWidth - (nMin >> 1) + nDY;
                nHeight = aQuad[3].x - aQuad[0].x;
                if (nHeight < 0) nHeight = -nHeight;
                nDY = aQuad[3].y - aQuad[0].y;
                if (nDY < 0) nDY = -nDY;
                nMin = nDY < nHeight ? nDY : nHeight;
                nHeight = nHeight - (nMin >> 1) + nDY;
                bEmit = 1;
            }
            break;
        case 5:
            aQuad[1] = aQuad[0];
            aQuad[2] = aQuad[3];
            aQuad[1].y -= ONE_PIXEL;
            aQuad[2].y -= ONE_PIXEL;
            aQuad[0].y = pNext->aptArch[5].y + ONE_PIXEL;
            aQuad[3].y = pView->aptArch[5].y + ONE_PIXEL;
            nHeight = aQuad[3].x - aQuad[0].x;
            if (nHeight > 0 && aQuad[1].x < VIEW_RIGHT_X) {
                bEmit = 1;
                nVariant = 2;
                nWidth = aQuad[3].y - aQuad[2].y;
            }
            break;
        }
        if (bEmit) {
            pShape = pView->pBucket->apArchShape[nLod * ARCH_SHAPE_COLUMNS + nVariant];
            if (!pShape) return;
            pShape = PrepareResourceNode(pShape, nWidth, nHeight);
            pNode = AppendMappedQuadNode(pShape, aQuad);
            pNode->bFlipX = nFace > 2;
            pNode->bFlipY = 1;
        }
    }
}

// ROADSURFACE.C repeats it, and one shared definition moves EmitTunnelArchQuads.
enum { WALL_NEAR_DEPTH = 0x3c };

// EmitRoadsideWallRun @ 0x0040dfd0 -- __fastcall(ECX = view, EDX = side).
// The raised roadside: the wall face between the road edge and the wall top when it
// faces the camera, then the wall top tiled sideways until both ends are off screen.
// FUNCTION: ROADRASH 0x0040dfd0
void __fastcall EmitRoadsideWallRun(struct TileView *pView, int nSide)
{
    struct TileView *pNext;
    POINT aQuad[4];
    char bEmit;
    int nStep, nNextStep;
    struct RenderNode *pShape;
    struct RenderNode *pNode;

    if (pView->nDepth <= WALL_NEAR_DEPTH) return;
    if (g_bCamInTunnel && pView->pTile->bShape == TILE_SHAPE_TUNNEL &&
        pView->apNext[0]->pTile->bShape == TILE_SHAPE_TUNNEL) return;
    pNext = pView->apNext[nSide];
    if (pView->pTile->bShape == TILE_SHAPE_TUNNEL &&
        pView->apNext[0]->pTile->bShape == TILE_SHAPE_TUNNEL) {
        aQuad[1] = pView->aptProfile[nSide + 2];
        aQuad[0] = pNext->aptProfile[nSide + 2];
        aQuad[3] = pNext->ptWallTop;
        aQuad[2] = pView->ptWallTop;
    } else {
        if (pNext->pTile->bShape == TILE_SHAPE_RHIL) {
            aQuad[0] = pNext->aptProfile[nSide];
            aQuad[3] = pNext->aptOuterEdge[nSide];
        } else {
            aQuad[0] = pNext->aptProfile[nSide + 2];
            aQuad[3] = pNext->aptProfile[nSide];
        }
        aQuad[1] = pView->aptProfile[nSide + 2];
        aQuad[2] = pView->aptProfile[nSide];
    }
    aQuad[2].y += ONE_PIXEL;
    aQuad[3].y += ONE_PIXEL;
    bEmit = 0;
    if (nSide == 1) {
        if (aQuad[3].x >= aQuad[2].x) {
            if (((aQuad[2].x - aQuad[1].x) >> 12) * ((aQuad[0].y - aQuad[1].y) >> 12) >
                ((aQuad[2].y - aQuad[1].y) >> 12) * ((aQuad[0].x - aQuad[1].x) >> 12) ||
                ((aQuad[2].x - aQuad[3].x) >> 12) * ((aQuad[0].y - aQuad[3].y) >> 12) <
                ((aQuad[2].y - aQuad[3].y) >> 12) * ((aQuad[0].x - aQuad[3].x) >> 12)) bEmit = 1;
        } else if (aQuad[3].x < VIEW_RIGHT_X) bEmit = 1;
        if (bEmit) {
            aQuad[2].x += ONE_PIXEL;
            aQuad[1].x += ONE_PIXEL;
        }
    } else {
        if (aQuad[3].x <= aQuad[2].x) {
            if (((aQuad[2].x - aQuad[1].x) >> 12) * ((aQuad[0].y - aQuad[1].y) >> 12) <
                ((aQuad[2].y - aQuad[1].y) >> 12) * ((aQuad[0].x - aQuad[1].x) >> 12) ||
                ((aQuad[2].x - aQuad[3].x) >> 12) * ((aQuad[0].y - aQuad[3].y) >> 12) >
                ((aQuad[2].y - aQuad[3].y) >> 12) * ((aQuad[0].x - aQuad[3].x) >> 12)) bEmit = 1;
        } else if (aQuad[3].x > 0) bEmit = 1;
        if (bEmit) {
            aQuad[2].x -= ONE_PIXEL;
            aQuad[1].x -= ONE_PIXEL;
        }
    }
    if (bEmit) {
        pShape = PrepareRoadsideWallShape(pView, nSide, aQuad, 0);
        pNode = AppendMappedQuadNode(pShape, aQuad);
        if (nSide == 1) pNode->dwFlags = (pNode->dwFlags & 0xfffcffff) | 0x40000;
        else pNode->dwFlags = (pNode->dwFlags & 0xfffaffff) | 0x20000;
    }

    if (aQuad[0].y >= aQuad[1].y || aQuad[1].y <= 0) return;
    nStep = pView->nLaneScale << 2;
    nNextStep = pNext->nLaneScale << 2;
    if (!nSide) {
        nStep = -nStep;
        nNextStep = -nNextStep;
    }
    aQuad[3] = aQuad[1];
    aQuad[1].x = aQuad[0].x + nNextStep;
    aQuad[1].y = aQuad[0].y;
    aQuad[2].x = aQuad[3].x + nStep;
    aQuad[2].y = aQuad[3].y;
    pShape = PrepareRoadsideWallShape(pView, nSide, aQuad, 1);
    if (!nSide) {
        while (aQuad[0].x > 0 || aQuad[3].x > 0) {
            PushHorizontalQuadNode(pShape, aQuad);
            aQuad[0].x += nNextStep;
            aQuad[1].x += nNextStep;
            aQuad[2].x += nStep;
            aQuad[3].x += nStep;
        }
    } else {
        while (aQuad[0].x < VIEW_RIGHT_X || aQuad[3].x < VIEW_RIGHT_X) {
            PushHorizontalQuadNode(pShape, aQuad);
            aQuad[0].x += nNextStep;
            aQuad[1].x += nNextStep;
            aQuad[2].x += nStep;
            aQuad[3].x += nStep;
        }
    }
}

// A 1996 procedure retail's linker read and discarded. EA's anniversary image keeps it among the roadside
// procedures above, at the address below, which belongs to that image; its incremental link prunes nothing
// and nothing in either image calls it. See tools/filecheck/renderpool/README.md for verification
// and limits.

// StepRenderNodeCel @ 0x0041e150 (anniversary) -- __fastcall(ECX = node).
// Lowers the node's height field by one, halving an exponent-coded cel, and rebinds its source at the row the
// new height names.
void __fastcall StepRenderNodeCel(struct RenderNode *pNode)
{
    int nSize = --pNode->nHeight;

    pNode->pSource = GetRenderNodeSource(pNode, CEL_SIZE(nSize));
}
