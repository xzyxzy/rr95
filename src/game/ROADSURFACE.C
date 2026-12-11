#include "../compat/draw_distance_bridge.h"
#include "../compat/render_coordinates.h"
#include "../compat/upstream_declarations.h"
#include "RENDERVIEW.H"
#include "RENDERNODE.H"

extern BYTE g_abLocalPlayer[32];
extern int g_nViewWidth, g_nFullDetailCutoffSegment, g_nViewHeight, g_anPerspectiveScale[0x1100];
extern void *g_pCrossStreetLeadStripShape;
char __fastcall IsQuadOnScreenX(struct TileView *pView, POINT *pQuad, char bReversed);
void __fastcall EmitSplitRoadGeometry(struct RenderSlot *pSlot, int nMode, int nLean);
void __fastcall EmitHillSplitViews(struct RenderSlot *pSlot, int nMode, int nLean);
int __fastcall ClipSplitQuadToNearDepth(struct TileView *pView, POINT *pQuad, int nX, int nXFar, int *pGap, int nUnits);
// RECORDS.H's value; including that header moves DispatchRoadsideByTileType.
#define PLAYER_COURSE 5

// TILEGEOM.H's mountain and woods shape and the shape nothing sets, which the renderer draws the same
// way, and TILEFORK.H's FORK_EVENT_* values; including either header moves DispatchRoadsideByTileType.
#define TILE_SHAPE_RMTN_RDWD 1
#define TILE_SHAPE_UNUSED 2
#define FORK_EVENT_BEFORE_MERGE 4
#define FORK_EVENT_MERGE_SPAN 6
// The low bits of a TILE_EVENT_INTERIOR tile's bEventFlags: 1 inside most events; inside a TILE_EVENT_TYPE_LIGHTS
// event 0 in the first half, 1 in the second and 2 on its middle tile (GetEventFlags).
#define TILE_EVENT_HALF_MASK 0x07
#define SIDE_STRIP_COUNT 16
// The width of each strip along a split's inner edges, in road units.
#define SPLIT_STRIP_UNITS 12
// ROADEDGE.C's near cutoff for the raised roadside, which also gates the tunnel arch here. One shared
// definition moves EmitTunnelArchQuads there.
#define WALL_NEAR_DEPTH 0x3c

// More of TILEGEOM.H's values, and the depth SCENEPROJ.C repeats; either in a header moves ClipSplitQuadToNearDepth.
enum {
    TILE_SHAPE_RBLD = 0, TILE_SHAPE_TUNNEL = 3, TILE_SHAPE_RHIL = 4,
    TILE_EVENT_START = 0x08, TILE_EVENT_BEFORE_END = 0x10, TILE_EVENT_INTERIOR = 0x20,
    NEAR_CLIP_DEPTH = 0xd2, GAP_COLOR = 0xe5, SPLIT_COLOR = 0xf7
};

// GetSideStripCount @ 0x0043b940 -- __fastcall(ECX = view); returns the sideways strip count for a cross-street
// row or a hill edge run.
// Building tiles past the cutoff segment get half as many.
// FUNCTION: ROADRASH 0x0043b940
int __fastcall GetSideStripCount(struct TileView *pView)
{
    int nCount = SIDE_STRIP_COUNT;

    switch (pView->pTile->bShape) {
    case TILE_SHAPE_RBLD:
        if (pView->pOwner->nTile > g_nFullDetailCutoffSegment) nCount = SIDE_STRIP_COUNT / 2;
        break;
    }
    return nCount;
}

// EmitCrossStreetSurfaceRow @ 0x0043b970 -- __fastcall(ECX = view, EDX = side); draws the cross street's surface.
// Each strip spans the far view's road row to the near view's and steps one strip width outward until it
// leaves the screen.
// One segment of the fourth course also gets an end wall from CEL 0.
// FUNCTION: ROADRASH 0x0043b970
void __fastcall EmitCrossStreetSurfaceRow(struct TileView *pView, int nSide)
{
    int nValue;
    int nTop = pView->nFarY;
    POINT aQuad[4];
    int nCount;
    int nBottom = pView->nNearY;
    int nNearStep = pView->nScale << 9;
    struct TileView *pOther = pView->apNext[nSide];
    int nFarStep = pOther->nScale << 9;
    char bReversed;
    int nEdge;

    if (!nSide) {
        nNearStep = -nNearStep;
        nFarStep = -nFarStep;
    }
    nEdge = pView->aptRoadEdge[nSide].x;
    nValue = pOther->aptRoadEdge[nSide].x;
    aQuad[0].x = nValue;
    aQuad[0].y = nTop;
    nValue += nFarStep;
    aQuad[1].x = nValue;
    aQuad[2].x = nEdge + nNearStep;
    aQuad[3].x = nEdge;
    aQuad[3].y = nBottom;
    if (g_abLocalPlayer[PLAYER_COURSE] == 4 && pView->pTile->pSegment->nPosition == 0x2d700) {
        POINT aWall[4];

        aWall[0] = aWall[1] = aQuad[0];
        aWall[2].x = pView->aptRoadEdge[1].x;
        aWall[3].x = pView->aptRoadEdge[0].x;
        aWall[2].y = aWall[3].y = nBottom;
        if (IsQuadOnScreenX(pView, aWall, (char)(nSide == 0)))
            PushHorizontalQuadNode(g_apRoadShapes[0], aWall);
    }
    nValue = pView->pTile->bEventFlags & TILE_EVENT_HALF_MASK;
    if (nValue) --nValue;
    bReversed = nSide == 0;
    if (IsQuadOnScreenX(pView, aQuad, bReversed)) PushHorizontalQuadNode(g_pCrossStreetLeadStripShape, aQuad);
    nCount = GetSideStripCount(pView) - 1;
    while (nCount-- > 0) {
        if (!(!nSide ? aQuad[1].x > 0 : VIEW_RIGHT_X > aQuad[0].x)) break;
        aQuad[0].x += nFarStep;
        aQuad[1].x += nFarStep;
        aQuad[2].x += nNearStep;
        aQuad[3].x += nNearStep;
        if (IsQuadOnScreenX(pView, aQuad, bReversed))
            PushHorizontalQuadNode(g_CrossStreetSurfaceShapes.apStripShapeTable[nValue], aQuad);
    }
}

// EmitSplitGapFill @ 0x0043bb30 -- __fastcall(ECX = render slot); fills the ground between the halves of a fork.
// A wide gap gets a strip along each inner edge and the span between; otherwise one quad covers it.
// FUNCTION: ROADRASH 0x0043bb30
void __fastcall EmitSplitGapFill(struct RenderSlot *pSlot)
{
    struct TileView *pSecond = pSlot->apViews[1];
    struct TileView *pNextFirst = pSlot[1].apViews[0];
    struct TileView *pNextSecond = pSlot[1].apViews[1];
    struct TileView *pFirst = pSlot->apViews[0];
    int nSide, nFirstWidth, nNextWidth, nNextHalf, nFirstHalf, nGap;
    POINT aSpan[4], aNear[4], aFar[4];

    if (pNextFirst->nScreenY >= VIEW_BOTTOM_Y) return;
    if (pFirst->nScreenY == pNextFirst->nScreenY) return;
    nFirstWidth = pFirst->nScale * SPLIT_STRIP_UNITS;
    nNextWidth = pNextFirst->nScale * SPLIT_STRIP_UNITS;
    if (pSlot[1].pSegment->bBranchCount == 2 && pSlot[1].pSegment->nBranchGap > 2 * SPLIT_STRIP_UNITS) {
        nNextHalf = nNextWidth / 2;
        aNear[0].x = pNextFirst->aptRoadEdge[1].x - nNextHalf;
        aNear[1].y = aNear[0].y = pNextFirst->nScreenY;
        aNear[1].x = aNear[0].x + nNextWidth;
        nFirstHalf = nFirstWidth / 2;
        aNear[3].x = pFirst->aptRoadEdge[1].x - nFirstHalf;
        aNear[2].y = aNear[3].y = pFirst->nScreenY;
        aNear[2].x = aNear[3].x + nFirstWidth;
        if (pFirst->nDepth <= NEAR_CLIP_DEPTH)
            ClipSplitQuadToNearDepth(pFirst, aNear, pFirst->pTile->anRoadEdge[1],
                pNextFirst->pTile->anRoadEdge[1], &nGap, SPLIT_STRIP_UNITS);
        aFar[1].x = pNextSecond->aptRoadEdge[0].x + nNextHalf;
        aFar[0].y = aFar[1].y = pNextSecond->nScreenY;
        aFar[0].x = aFar[1].x - nNextWidth;
        aFar[2].x = pSecond->aptRoadEdge[0].x + nFirstHalf;
        aFar[3].y = aFar[2].y = pSecond->nScreenY;
        aFar[3].x = aFar[2].x - nFirstWidth;
        if (pSecond->nDepth <= NEAR_CLIP_DEPTH)
            ClipSplitQuadToNearDepth(pSecond, aFar, pSecond->pTile->anRoadEdge[0] - SPLIT_STRIP_UNITS,
                pNextSecond->pTile->anRoadEdge[0] - SPLIT_STRIP_UNITS, &nGap, SPLIT_STRIP_UNITS);
        // Filled edge by edge through nSide: with constant corners the scheduler reorders the stores.
        nSide = 0;
        aSpan[nSide] = aNear[1];
        aSpan[3 - nSide] = aNear[2];
        nSide++;
        aSpan[nSide] = aFar[0];
        aSpan[3 - nSide] = aFar[3];
        EmitFlatColorQuad(aSpan, SPLIT_COLOR);
        EmitFlatColorQuad(aNear, GAP_COLOR);
        EmitFlatColorQuad(aFar, GAP_COLOR);
        return;
    }
    if (pSlot->pSegment->nForkEvent == FORK_EVENT_BEFORE_MERGE) {
        aSpan[0].x = pFirst->nFarRightX;
        aSpan[0].y = pFirst->nFarY;
        aSpan[1].x = pSecond->nFarLeftX;
        aSpan[1].y = pSecond->nFarY;
    } else {
        aSpan[0].x = pNextFirst->aptRoadEdge[1].x - nNextWidth / 2;
        aSpan[0].y = pNextFirst->nScreenY;
        aSpan[1].x = pNextSecond->aptRoadEdge[0].x + nNextWidth / 2;
        aSpan[1].y = pNextSecond->nScreenY;
    }
    aSpan[2].x = pSecond->aptRoadEdge[0].x + nFirstWidth / 2;
    aSpan[2].y = pSecond->nScreenY;
    aSpan[3].x = pFirst->aptRoadEdge[1].x - nFirstWidth / 2;
    aSpan[3].y = pFirst->nScreenY;
    if (pFirst->nDepth <= NEAR_CLIP_DEPTH)
        ClipSplitQuadToNearDepth(pFirst, aSpan, pFirst->pTile->anRoadEdge[1],
            pNextFirst->pTile->anRoadEdge[1], &nGap, pSlot->pSegment->nBranchGap);
    EmitFlatColorQuad(aSpan, GAP_COLOR);
}

// ClipSplitQuadToNearDepth @ 0x0043bdf0 -- __fastcall(ECX = view, EDX = quad), X pair, gap out and
// units on stack, RET 0x10. Projects the view's edge leaned toward the next view into corners 3
// and 2, the latter offset by the gap, at the near clip depth. Views beyond it are left alone and
// return 0.
// FUNCTION: ROADRASH 0x0043bdf0
int __fastcall ClipSplitQuadToNearDepth(struct TileView *pView, POINT *pQuad, int nX, int nXFar, int *pGap, int nUnits)
{
    int nWeight, nY, nStart;
    int nClipWeight = 0;
    struct TileView *pNext;

    if (pView->nDepth <= NEAR_CLIP_DEPTH) {
        nClipWeight = pView->nDepth + (0x100 - NEAR_CLIP_DEPTH);
        pNext = pView->apNext[0];
        nStart = nX + pView->nWorldX;
        nWeight = 0x100 - nClipWeight;
        nX = nStart + ((pNext->nWorldX - nStart + nXFar) * nWeight >> 8);
        nY = ((pNext->nWorldY - pView->nWorldY) * nWeight >> 8) + pView->nWorldY;
        *pGap = nUnits * g_anPerspectiveScale[NEAR_CLIP_DEPTH >> 1];
        rr95_world_to_screen_point(nX, nY, NEAR_CLIP_DEPTH, &pQuad[3]);
        pQuad[2].x = pQuad[3].x + *pGap;
        pQuad[2].y = pQuad[3].y;
    }
    return nClipWeight;
}

// EmitForkInnerSides @ 0x0043be80 -- __fastcall(ECX = render slot); draws the inner sides of a fork's two views.
// The segment's signed lean picks the split mode: 0 positive, 1 zero, 2 negative.
// FUNCTION: ROADRASH 0x0043be80
void __fastcall EmitForkInnerSides(struct RenderSlot *pSlot)
{
    struct RingSegment *pSegment = pSlot->pSegment;
    int nLean = pSegment->bForkDepth;
    int nMode = 2;

    if (pSegment->nForkEvent == FORK_EVENT_MERGE_SPAN) ++nLean;
    if (!nLean) nMode = 1;
    else if (nLean > 0) nMode = 0;
    switch (pSegment->apTiles[0]->bShape) {
    case TILE_SHAPE_RBLD:
        EmitSplitRoadGeometry(pSlot, nMode, nLean);
        break;
    case TILE_SHAPE_RHIL:
        EmitHillSplitViews(pSlot, nMode, nLean);
        break;
    default:
        DispatchRoadsideByTileType(pSlot->apViews[0], 1);
        DispatchRoadsideByTileType(pSlot->apViews[1], 0);
        break;
    }
}

// DispatchRoadsideByTileType @ 0x0043bef0 -- __fastcall(ECX = view, EDX = side); draws one side's roadside.
// Buildings, open country and tunnels, and hills each have their own emitters.
// FUNCTION: ROADRASH 0x0043bef0
void __fastcall DispatchRoadsideByTileType(struct TileView *pView, int nSide)
{
    struct RoadTile *pTile;
    int nFlags;

    if (!pView->bVisible) return;
    pTile = pView->pTile;
    switch (pTile->bShape) {
    case TILE_SHAPE_RBLD:
        nFlags = pTile->bEventFlags;
        if (!nFlags) {
            EmitEdgeFacePair(pView, nSide, EDGE_FACE_EDGE_SPRITES);
            EmitBuildingFront(pView, nSide);
        } else if (nFlags & TILE_EVENT_INTERIOR) {
            EmitCrossStreetSurfaceRow(pView, nSide);
        } else if (nFlags & TILE_EVENT_START) {
            EmitEdgeFacePair(pView, nSide, EDGE_FACE_EDGE_SPRITES);
            EmitRoadEdgeTileRun(pView, nSide);
            EmitBuildingFront(pView, nSide);
        } else if (nFlags & TILE_EVENT_BEFORE_END) {
            EmitEdgeFacePair(pView, nSide, EDGE_FACE_EDGE_SPRITES);
            EmitRoadEdgeTileRun(pView, nSide);
            EmitBuildingFront(pView, nSide);
            EmitCrossStreetSpriteRun(pView, nSide);
        }
        break;
    case TILE_SHAPE_RMTN_RDWD:
    case TILE_SHAPE_UNUSED:
    case TILE_SHAPE_TUNNEL:
        if (pView->pOwner->bVisible
            && (pTile->bShape != TILE_SHAPE_TUNNEL || pView->apNext[0]->pTile->bShape != TILE_SHAPE_TUNNEL))
            EmitRoadShoulderStrip(pView, nSide);
        if (pView->pTile->anBank[nSide][2] > 0) {
            EmitRoadsideWallRun(pView, nSide);
            if (pView->nDepth > WALL_NEAR_DEPTH && pView->pTile->bShape == TILE_SHAPE_TUNNEL
                && pView->apNext[0]->pTile->bShape == TILE_SHAPE_TUNNEL) {
                EmitTunnelArchQuads(pView);
                if (pView->pTile->apPrev[0]->bShape != TILE_SHAPE_TUNNEL) EmitTunnelPortalQuads(pView);
            }
        } else EmitRoadsideFlatQuad(pView, nSide);
        break;
    case TILE_SHAPE_RHIL:
        if (pView->pOwner->bVisible) {
            nFlags = pTile->bEventFlags;
            if (!nFlags) {
                EmitRoadShoulderStrip(pView, nSide);
                EmitHillBands(pView, -1, nSide);
            } else if (nFlags & TILE_EVENT_INTERIOR) {
                EmitCrossStreetSurfaceRow(pView, nSide);
            } else if (nFlags & (TILE_EVENT_START | TILE_EVENT_BEFORE_END)) {
                EmitRoadShoulderStrip(pView, nSide);
                EmitHillEdgeSpriteRun(pView, nSide);
            }
        } else EmitHillBands(pView, -1, nSide);
        break;
    }
}

extern struct RenderNode *g_pDefaultRenderTemplate;

#define TILE_LEVEL_FINISH 0x20
// TILEGEOM.H's bits and tunnel shape; including that header moves EmitRoadSurface.
#define TILE_EVENT_TUNNEL 0x40
#define TILE_EVENT_START 0x08
#define TILE_EVENT_BEFORE_END 0x10
#define TILE_EVENT_INTERIOR 0x20
#define TILE_SHAPE_TUNNEL 3
#define ROAD_EDGE_OVERDRAW 0x40000
#define ROAD_SURFACE_PIXC 0x1f001f00
#define TUNNEL_SURFACE_PIXC 0x18

// SelectRoadLaneShape @ 0x0043c0b0 -- __fastcall(ECX = view, EDX = unused zero), widths and column on stack, RET 12.
// Both call sites clear EDX before passing three stack words: a __fastcall function whose second
// argument is unused, not a C++ method.
// FUNCTION: ROADRASH 0x0043c0b0
struct RenderNode *__fastcall SelectRoadLaneShape(struct TileView *pView, int nUnused, int nFirstWidth, int nSecondWidth, int nColumn)
{
    struct RoadTile *pTile = pView->pTile;
    int nFlags;
    struct RenderNode *pNode;
    int nEnd;

    if (pTile->bLaneFlags & TILE_LEVEL_FINISH) {
        pNode = g_pCrossStreetStripShape2;
    } else {
        if (nColumn > 0) {
            nEnd = (nFirstWidth + 255) / 256;
            if (nEnd == nColumn) nColumn = 2;
            else if (!(BYTE)nFirstWidth || nColumn > 1) {
                if ((BYTE)nSecondWidth) nColumn = nColumn < nSecondWidth / 256 + nEnd;
                else nColumn = 1;
            } else nColumn = 0;
        }
        nFlags = pTile->bEventFlags;
        if (nFlags && !(nFlags & TILE_EVENT_TUNNEL)) {
            if (nFlags & TILE_EVENT_START) pNode = g_apCrossStreetRoadShapes[nColumn];
            else if (nFlags & TILE_EVENT_BEFORE_END) pNode = g_apCrossStreetRoadShapes[nColumn];
            else if (nFlags & TILE_EVENT_INTERIOR) pNode = g_CrossStreetSurfaceShapes.pIntersectionRoadShape;
            else pNode = g_apRoadShapes[nColumn];
        } else pNode = g_apRoadShapes[nColumn];
    }
    if (!pNode) pNode = g_pDefaultRenderTemplate;
    return pNode;
}

// Included here, after SelectRoadLaneShape, to match retail's register choices.

// EmitRoadSurface @ 0x0043c170 -- __fastcall(ECX = view).
// Two unused corner Y words are left unspecified, as in the image: the horizontal-quad
// emitter reads only Y0/Y3. Cross-street tiles reverse both ends and their widths.
// FUNCTION: ROADRASH 0x0043c170
void __fastcall EmitRoadSurface(struct TileView *pView)
{
    int nBottomStep, nSecondWidth;
    int nColumn;
    int nTemp;
    DWORD dwPixc;
    POINT aCorners[4], temp;
    struct RenderNode *pNode;
    int nColumns, nFirstWidth, nTopStep;
    struct RoadTile *pTile;

    if (!pView->bVisible) return;
    pTile = pView->pTile;
    nBottomStep = pView->nLaneScale;
    nTopStep = pView->apNext[0]->nLaneScale;
    nSecondWidth = pTile->nRightWidth;
    nFirstWidth = pTile->nLeftWidth;
    // Retail's register order needs one count byte read through pView->pTile.
    nColumns = pView->pTile->bLeftLanes + pTile->bRightLanes - 1;
    aCorners[0].x = pView->nFarLeftX;
    aCorners[0].y = pView->nFarY & VIEW_GRID_MASK;
    aCorners[1].x = aCorners[0].x + nTopStep;
    aCorners[3].x = pView->nNearLeftX;
    aCorners[3].y = pView->nNearY & VIEW_GRID_MASK;
    aCorners[2].x = aCorners[3].x + nBottomStep;
    if (pTile->bEventFlags & TILE_EVENT_BEFORE_END) {
        temp = aCorners[0]; aCorners[0] = aCorners[3]; aCorners[3] = temp;
        temp = aCorners[1]; aCorners[1] = aCorners[2]; aCorners[2] = temp;
        nTemp = nTopStep; nTopStep = nBottomStep; nBottomStep = nTemp;
    }
    aCorners[0].x -= ROAD_EDGE_OVERDRAW;
    aCorners[3].x -= ROAD_EDGE_OVERDRAW;
    if (pTile->bShape == TILE_SHAPE_TUNNEL && pView->apNext[0]->pTile->bShape == TILE_SHAPE_TUNNEL)
        dwPixc = TUNNEL_SURFACE_PIXC;
    else dwPixc = ROAD_SURFACE_PIXC;
    for (nColumn = 0; nColumn < nColumns; ++nColumn) {
        if ((aCorners[0].x < VIEW_RIGHT_X && aCorners[1].x > 0) ||
            (aCorners[3].x < VIEW_RIGHT_X && aCorners[2].x > 0)) {
            pNode = SelectRoadLaneShape(pView, 0, nFirstWidth, nSecondWidth, nColumn);
            pNode->dwPixc = dwPixc;
            PushHorizontalQuadNode(pNode, aCorners);
        }
        aCorners[0].x = aCorners[1].x;
        aCorners[1].x += nTopStep;
        aCorners[3].x = aCorners[2].x;
        aCorners[2].x += nBottomStep;
    }
    if (nColumns >= 0) {
        aCorners[1].x += ROAD_EDGE_OVERDRAW;
        aCorners[2].x += ROAD_EDGE_OVERDRAW;
        if ((aCorners[0].x < VIEW_RIGHT_X && aCorners[1].x > 0) ||
            (aCorners[3].x < VIEW_RIGHT_X && aCorners[2].x > 0)) {
            pNode = SelectRoadLaneShape(pView, 0, nFirstWidth, nSecondWidth, nColumn);
            pNode->dwPixc = dwPixc;
            PushHorizontalQuadNode(pNode, aCorners);
        }
    }
}

// A 1996 procedure retail's linker read and discarded. EA's anniversary image keeps it beside the two above,
// at the address below, which belongs to that image; its incremental link prunes nothing and nothing in
// either image calls it. See tools/filecheck/renderpool/README.md for verification and limits.

#include "DYNFRAME.H"
#include "CAMERAFRAME.H"

struct RenderNode *__fastcall ReserveRenderPoolSlot(struct RenderNode *pTemplate);
DWORD *__fastcall GetRenderNodeSource(struct RenderNode *pNode, int nRow);

// LEVELRENDER.C's lane width in road units.
#define LANE_UNITS 250

// EmitRoadSurfaceBands @ 0x0044e870 (anniversary) -- __fastcall(ECX = view).
// EmitRoadSurface cut along its depth into the 1 << shift bands SCENEPROJ.C's edge blocks use: each band's
// near edge is projected between the view and the next one, and every lane quad takes its band's rows of the
// lane cel. A band's row count comes from the cel emitted before it, and from the depth step for the first.
// The projection is written out, as in those edge blocks; the anniversary copy holds it in place.
// The statement order follows the anniversary copy where a modern compiler shows it: the near edge's
// right-hand X is formed between the two projected words, each arm sets the row and copies an edge's left
// corner whole from temp, and the column step adds the top step first. See the README.
void __fastcall EmitRoadSurfaceBands(struct TileView *pView)
{
    struct RoadTile *pTile = pView->pTile;
    int nSecondWidth = pTile->nRightWidth;
    int nFirstWidth = pTile->nLeftWidth;
    int nColumns = pTile->bLeftLanes + pTile->bRightLanes - 1;
    int nTopY = pView->nFarY & VIEW_GRID_MASK;
    int nTopStep = pView->apNext[0]->nLaneScale;
    int nTopX = pView->nFarLeftX;
    int nDepth = pView->apNext[0]->nDepth;
    int nShift = nDepth < STRIP_LOD_FAR_DEPTH ? (nDepth < STRIP_LOD_MID_DEPTH) + 2 : 1;
    int nBands = 1 << nShift;
    int nFlip = 0;
    int nDepthStep, nSize, nBand, nRow, nRows, nColumn, nWeight, nBottomStep;
    int nWorldX, nWorldY, nBottomX, nBottomY, nBottomRightX;
    DWORD dwPixc;
    POINT aCorners[4], temp;
    struct RenderNode *pNode;
    struct DynamicFrame *pFrame;

    if (pTile->bEventFlags & TILE_EVENT_BEFORE_END) nFlip = nBands - 1;
    if (pTile->bShape == TILE_SHAPE_TUNNEL && pView->apNext[0]->pTile->bShape == TILE_SHAPE_TUNNEL)
        dwPixc = TUNNEL_SURFACE_PIXC;
    else dwPixc = ROAD_SURFACE_PIXC;
    nDepthStep = 0x100 >> nShift;
    nSize = nDepthStep;
    nDepth -= nDepthStep;
    for (nBand = 0; nBand < nBands; ++nBand) {
        if (nDepth < NEAR_CLIP_DEPTH) break;
        if (nTopY >= VIEW_BOTTOM_Y) break;
        nBottomStep = rr95_draw_scale(nDepth) * LANE_UNITS;
        nWeight = nDepth - pView->nDepth;
        nWorldX = (pView->apNext[0]->nWorldX - pView->nWorldX) * nWeight / 256 + pTile->nSeamLaneLeft + pView->nWorldX;
        nWorldY = (pView->apNext[0]->nWorldY - pView->nWorldY) * nWeight / 256 + pView->nWorldY;
        nBottomX = (nWorldX - g_nRenderCameraX) * rr95_draw_scale(nDepth) + VIEW_CENTER_X;
        nBottomRightX = nBottomX + nBottomStep;
        nBottomY = ((g_nRenderCameraY - nWorldY) * rr95_draw_scale(nDepth) + VIEW_HORIZON_Y) & VIEW_GRID_MASK;
        if (nFlip) {
            nRow = nBand ^ nFlip;
            temp.x = nBottomX;
            temp.y = nBottomY;
            aCorners[0] = temp;
            aCorners[1].x = nBottomRightX;
            aCorners[1].y = nBottomY;
            temp.x = nTopX;
            temp.y = nTopY;
            aCorners[3] = temp;
            aCorners[2].x = nTopX + nTopStep;
            aCorners[2].y = nTopY;
        } else {
            nRow = nBand;
            temp.x = nTopX;
            temp.y = nTopY;
            aCorners[0] = temp;
            aCorners[1].x = nTopX + nTopStep;
            aCorners[1].y = nTopY;
            temp.x = nBottomX;
            temp.y = nBottomY;
            aCorners[3] = temp;
            aCorners[2].x = nBottomRightX;
            aCorners[2].y = nBottomY;
        }
        aCorners[0].x -= ROAD_EDGE_OVERDRAW;
        aCorners[3].x -= ROAD_EDGE_OVERDRAW;
        for (nColumn = 0; nColumn < nColumns; ++nColumn) {
            if ((aCorners[0].x < VIEW_RIGHT_X && aCorners[1].x > 0) ||
                (aCorners[3].x < VIEW_RIGHT_X && aCorners[2].x > 0)) {
                nRows = nSize >> nShift;
                pNode = SelectRoadLaneShape(pView, 0, nFirstWidth, nSecondWidth, nColumn);
                pNode->dwPixc = dwPixc;
                pNode = ReserveRenderPoolSlot(pNode);
                nSize = CEL_SIZE(pNode->nHeight);
                pNode->nHeight -= nShift;
                pFrame = (struct DynamicFrame *)GetRenderNodeSource(pNode, nSize * nRow >> nShift);
                pNode->pSource = (DWORD *)pFrame;
#if defined(_WIN64)
                if (pFrame && pFrame->dwMagic == DYNAMIC_FRAME_MAGIC) { pFrame->nBottom = pFrame->nTop + nRows - 1;
                if (pFrame->nBottom >= pFrame->nHeight) pFrame->nBottom = pFrame->nHeight - 1; }
#else
                pFrame->nBottom = pFrame->nTop + nRows - 1;
                if (pFrame->nBottom >= pFrame->nHeight) pFrame->nBottom = pFrame->nHeight - 1;
#endif
                MapNodeToHorizontalQuad(pNode, aCorners);
            }
            aCorners[0].x = aCorners[1].x;
            aCorners[3].x = aCorners[2].x;
            if (nFlip) {
                aCorners[2].x += nTopStep;
                aCorners[1].x += nBottomStep;
            } else {
                aCorners[1].x += nTopStep;
                aCorners[2].x += nBottomStep;
            }
        }
        if (nColumns >= 0) {
            aCorners[1].x += ROAD_EDGE_OVERDRAW;
            aCorners[2].x += ROAD_EDGE_OVERDRAW;
            if ((aCorners[0].x < VIEW_RIGHT_X && aCorners[1].x > 0) ||
                (aCorners[3].x < VIEW_RIGHT_X && aCorners[2].x > 0)) {
                nRows = nSize >> nShift;
                pNode = SelectRoadLaneShape(pView, 0, nFirstWidth, nSecondWidth, nColumn);
                pNode->dwPixc = dwPixc;
                pNode = ReserveRenderPoolSlot(pNode);
                nSize = CEL_SIZE(pNode->nHeight);
                pNode->nHeight -= nShift;
                pFrame = (struct DynamicFrame *)GetRenderNodeSource(pNode, nSize * nRow >> nShift);
                pNode->pSource = (DWORD *)pFrame;
#if defined(_WIN64)
                if (pFrame && pFrame->dwMagic == DYNAMIC_FRAME_MAGIC) { pFrame->nBottom = pFrame->nTop + nRows - 1;
                if (pFrame->nBottom >= pFrame->nHeight) pFrame->nBottom = pFrame->nHeight - 1; }
#else
                pFrame->nBottom = pFrame->nTop + nRows - 1;
                if (pFrame->nBottom >= pFrame->nHeight) pFrame->nBottom = pFrame->nHeight - 1;
#endif
                MapNodeToHorizontalQuad(pNode, aCorners);
            }
        }
        nTopStep = nBottomStep;
        nTopY = nBottomY;
        nTopX = nBottomX;
        nDepth -= nDepthStep;
    }
}
