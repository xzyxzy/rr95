#if defined(_WIN64)
#include "../compat/maf_runtime_native.h"
#include "../compat/render_bucket_native.h"
#endif
#include "../compat/draw_distance_bridge.h"
#include "../compat/render_coordinates.h"
#include "../compat/distance_haze_bridge.h"
#include "../compat/clouds_bridge.h"
#include "../compat/native_120hz_bridge.h"
#include "../compat/upstream_declarations.h"
// Rail paint orders are declared here and defined with the perspective/depth
// tables after the functions. Their native image follows those tables.
extern char g_abRailedPaintOrderRight[8];
extern char g_abRailedPaintOrderCentered[8];
extern char g_abRailedPaintOrderLeft[8];

#include "RENDERVIEW.H"
#include "CAMERAFRAME.H"
#include "CRT.H"

// Unnamed parameters on purpose: named, they move BuildWorldRenderList and SetupTileView.
typedef void (__fastcall *EntityDrawFn)(BYTE *, struct TileView *);

// The moving entity header (struct Entity in RECORDS.H, 0x1c0 bytes) with the draw fields this
// unit reads. RECORDS.H brings more declarations than this unit can balance.
struct EntityDraw {
#if defined(_WIN64)
    BYTE abUnk00[0x58];          // 0x00
#else
    BYTE abUnk00[0x44];          // 0x00
#endif
    int nDrawZ;                  // 0x44
    int nDrawRise;               // 0x48
    int nDrawHeight;             // 0x4c
    int nDrawLane;               // 0x50
    struct RoadTile *pDrawTile;  // 0x54
#if defined(_WIN64)
    BYTE abUnk70[0xb8];          // 0x58
#else
    BYTE abUnk58[0x84];          // 0x58
#endif
    EntityDrawFn pfnDraw;        // 0xdc
#if defined(_WIN64)
    BYTE abUnk130[0x108];          // 0xe0
#else
    BYTE abUnkE0[0xe0];          // 0xe0
#endif
};
#if defined(_WIN64)
STATIC_ASSERT(sizeof(struct EntityDraw) == 0x238 && offsetof(struct EntityDraw, pDrawTile) == 0x68 && offsetof(struct EntityDraw, pfnDraw) == 0x128, EntityDrawSize);
#else
STATIC_ASSERT(sizeof(struct EntityDraw) == 0x1c0, EntityDrawSize);
#endif
typedef struct RenderSlot RenderSlot;

// TILEGEOM.H's bShape values and bEventFlags bits; including that header moves SetupTileView. Nothing
// sets bShape 2; SetupTileView projects it as it does a mountain tile.
enum {
    TILE_SHAPE_RBLD = 0, TILE_SHAPE_RMTN_RDWD = 1, TILE_SHAPE_UNUSED = 2, TILE_SHAPE_TUNNEL = 3, TILE_SHAPE_RHIL = 4,
    TILE_EVENT_BEFORE_END = 0x10, TILE_EVENT_START = 0x08, LANE_UNITS = 250
};
// TILESTATE.C repeats TILE_EVENT_TYPE_RAILED and ROADEDGE.C FAR_RENDER_SLOT: a shared definition of either
// moves DrawRailedSection.
enum {
    TILE_EVENT_TYPE_RAILED = 5, SINGLE_ROAD = 1,
    LEVEL_POS_MIN = -10000, LEVEL_POS_MAX = 10000, HORIZON_SLOT = RENDER_SLOT_COUNT - 2, FAR_RENDER_SLOT = RENDER_SLOT_COUNT - 3
};
enum { WORLD_BANK_BUCKETS = RENDER_SLOT_COUNT };
enum { RENDER_BUCKET_BANKS = 2, RENDER_BUCKET_COUNT = RENDER_SLOT_COUNT * RENDER_BUCKET_BANKS,
       RENDER_BUCKET_PAIRS = RENDER_BUCKET_COUNT / 2, DEPTH_RAMP_COUNT = 32 };

// A railed section's rail sides in bRailFlags.
#define TILE_RAIL_LEFT 0x1
#define TILE_RAIL_RIGHT 0x2
// A railed section paints its three bands and two rails, one entry of the order table each.
#define RAILED_PAINT_STEPS 5
// TILEBUILD.H's value; that header clashes with the TILE_SHAPE_* above, and this macro alone in a header
// moves BuildWorldRenderList.
#define TILE_RING_COUNT 128
// TILEFORK.H's FORK_EVENT_* values; including that header moves BuildWorldRenderList.
#define FORK_EVENT_AFTER_MERGE 1
#define FORK_EVENT_AFTER_SPLIT 2
#define FORK_EVENT_BEFORE_MERGE 4
#define FORK_EVENT_MERGE_SPAN 6

extern char g_bNearForkBranch;
extern int g_nMinRenderSlotClipY;
extern BYTE g_bCamInTunnel;
extern int g_nFullDetailCutoffSegment;
#define TUNNEL_ARCH_POINTS 6
extern POINT g_aptTunnelArchProfile[TUNNEL_ARCH_POINTS];

extern int g_anPerspectiveScale[0x1100], g_nViewWidth;
extern struct EntityDraw *g_pPlayerRacer;
extern struct RenderSlot g_aRenderSlots[RENDER_SLOT_COUNT];
extern struct RenderBucket g_RenderBucketTemplate;
extern BYTE g_bDepthRampReady;
extern int g_anDepthRampBase[DEPTH_RAMP_COUNT + 2];
extern int g_nDepthRampLast;
extern int g_nMatteLoadCount;
extern BYTE g_bHiRes;

void UpdateLevelRender(void);
int PresentFrameWithHUD(void);                    // 0x0044c780
void FlushRenderPool(void);                       // 0x00450420
void TouchPoolPages(void);
void UpdateRaceHUD(void);
void __fastcall DrawHorizonBitmap(int nX, int nY);
int __fastcall FillTerrainBands(struct RenderSlot *pSlot, int nSide);
void __fastcall EmitRoadsideRailPanel(struct TileView *pView, int nSide);
// Unnamed parameters on purpose: named, they move BuildWorldRenderList and SetupTileView.
int __fastcall ComputeVectorAngle(int, int);
void __fastcall DrawViewEntitiesInRange(struct TileView *pView, int nMinPos, int nMaxPos);
void DrawHorizon(void);
void RenderAllSlots(void);
void __fastcall DrawSlotEntities(struct RenderSlot *pSlot);
void __fastcall DrawRailedSection(struct TileView *pView);
void __fastcall DrawSlotRoad(struct RenderSlot *pSlot);
void InitializeRenderSlots(void);

// WorldToScreenCoord @ 0x00443940 -- __fastcall(ECX = X, EDX = Y), depth and output point on stack, RET 8.
// The even-depth reciprocal is re-read for Y after X is stored. Projection uses
// g_nViewWidth and a fixed 90-pixel horizon, not g_nViewportBaseWidth.
// FUNCTION: ROADRASH 0x00443940
void __fastcall WorldToScreenCoord(int nX, int nY, DWORD dwDepth, int *pPoint)
{
    int factor = rr95_draw_scale((int)dwDepth);

    pPoint[0] = (nX - g_nRenderCameraX) * factor + VIEW_CENTER_X;
    pPoint[1] = (g_nRenderCameraY - nY) * factor + VIEW_HORIZON_Y;
}

// IsQuadOnScreenX @ 0x00443990 -- __fastcall(ECX = unused, EDX = quad), reversed flag on stack, RET 4.
// Returns nonzero when the quad's X span overlaps the screen; the view is unused. The reversed flag, set for
// the left side, where corner 1 lies left of corner 0, swaps which corner pair is tested against each edge.
// FUNCTION: ROADRASH 0x00443990
char __fastcall IsQuadOnScreenX(struct TileView *pView, POINT *pQuad, char bReversed)
{
    int nRight = VIEW_RIGHT_X;

    if (bReversed) {
        if (pQuad[1].x >= nRight && pQuad[2].x >= nRight) return 0;
        if (pQuad[0].x <= 0 && pQuad[3].x <= 0) return 0;
    } else {
        if (pQuad[0].x >= nRight && pQuad[3].x >= nRight) return 0;
        if (pQuad[1].x <= 0 && pQuad[2].x <= 0) return 0;
    }
    return 1;
}

// RenderGameScreen @ 0x004439f0 -- __cdecl; world, render pool, then the HUD present as a tail call.
// FUNCTION: ROADRASH 0x004439f0
void RenderGameScreen(void)
{
    rr95_native120_draw_begin();
#if defined(_WIN64)
    rr95_maf_render_begin(); UpdateLevelRender();
    FlushRenderPool(); rr95_maf_render_end();
#else
    UpdateLevelRender();
    FlushRenderPool();
#endif
    PresentFrameWithHUD(); rr95_native120_draw_end();
}

// UpdateLevelRender @ 0x00443a00 -- __cdecl; builds and paints the world, then updates the HUD state.
// At a fork the player's tile picks which branch is drawn as the near one.
// FUNCTION: ROADRASH 0x00443a00
void UpdateLevelRender(void)
{
    struct RoadTile *pTile = 0;

    TouchPoolPages();
    g_nFullDetailCutoffSegment = -1;
    if (g_pPlayerRacer) pTile = g_pPlayerRacer->pDrawTile;
    if (pTile && pTile->pSegment->bBranchCount == 2) {
        if (pTile->bLaneFlags & 1) g_bNearForkBranch = 0;
        else g_bNearForkBranch = 1;
    }
    BuildWorldRenderList(g_nRenderCameraZ, rr95_draw_slots, rr95_draw_tiles + 1, &g_nRenderCameraX, g_bNearForkBranch);
    DrawHorizon();
    RenderAllSlots();
    UpdateRaceHUD();
}

// DrawHorizon @ 0x00443a80 -- __cdecl; scrolls the sky, then fills the bare side of the horizon tile.
// FUNCTION: ROADRASH 0x00443a80
void DrawHorizon(void)
{
    struct RoadTile *pTile = rr95_draw_slots[rr95_draw_tiles].apViews[0]->pTile;
    int nSide = -1;

    if (pTile->bShape == TILE_SHAPE_RMTN_RDWD || pTile->bShape == TILE_SHAPE_TUNNEL) {
        if (pTile->anBank[0][2] <= 0) nSide = 0;
        else if (pTile->anBank[1][2] <= 0) nSide = 1;
    }
    DrawHorizonBitmap(-(g_bHiRes ? g_nRenderSkyPan >> 15 : g_nRenderSkyPan >> 16), 0); rr95_clouds_after_sky(-(g_bHiRes ? g_nRenderSkyPan >> 15 : g_nRenderSkyPan >> 16));
    if (nSide >= 0) { rr95_distance_haze_depth(g_pRenderPoolFirstEmptySlot, 0); FillTerrainBands(&rr95_draw_slots[rr95_draw_tiles], nSide); rr95_distance_haze_depth(g_pRenderPoolFirstEmptySlot, -1); }
}

// RenderAllSlots @ 0x00443af0 -- __cdecl; paints the render slots from the far end toward the camera.
// A slot's entities are drawn after the next nearer slot's road, so they overlap that road.
// FUNCTION: ROADRASH 0x00443af0
void RenderAllSlots(void)
{
    struct RenderSlot *pSlot = &rr95_draw_slots[rr95_draw_tiles - 1];
    int nCount;

    ResetEntityScan(); rr95_distance_haze_depth(g_pRenderPoolFirstEmptySlot, 0);
    DrawSlotRoad(pSlot);
    for (nCount = rr95_draw_tiles - 1; nCount; --nCount) {
        --pSlot; rr95_distance_haze_depth(g_pRenderPoolFirstEmptySlot, rr95_draw_tiles - nCount);
        DrawSlotRoad(pSlot);
        DrawSlotEntities(pSlot + 1);
        ResumeEntityScan();
    }
    DrawSlotEntities(pSlot); rr95_distance_haze_depth(g_pRenderPoolFirstEmptySlot, -1);
}

// DrawSlotEntities @ 0x00443b40 -- __fastcall(ECX = render slot); draws the entities of a slot's one or two views.
// At a fork the branch away from the camera goes first: the right one when the gap is right of center.
// FUNCTION: ROADRASH 0x00443b40
void __fastcall DrawSlotEntities(struct RenderSlot *pSlot)
{
    struct TileView *pViewA = pSlot->apViews[0];
    struct TileView *pViewB;
    struct TileView *pFirst, *pSecond;

    if (pSlot->nBranchCount == SINGLE_ROAD) {
        if (pViewA->pTile->bEventType == TILE_EVENT_TYPE_RAILED) DrawRailedSection(pViewA);
        else DrawViewEntitiesInRange(pViewA, LEVEL_POS_MIN, LEVEL_POS_MAX);
        return;
    }
    pViewB = pSlot->apViews[1];
    if ((pViewA->aptOuterEdge[1].x + pViewB->aptOuterEdge[0].x) / 2 > g_nViewWidth >> 1 << 16) {
        pFirst = pViewB;
        pSecond = pViewA;
    } else {
        pFirst = pViewA;
        pSecond = pViewB;
    }
    if (pFirst->bVisible) {
        if (pFirst->pTile->bEventType == TILE_EVENT_TYPE_RAILED) DrawRailedSection(pFirst);
        else DrawViewEntitiesInRange(pFirst, LEVEL_POS_MIN, LEVEL_POS_MAX);
    }
    if (pSecond->bVisible) {
        if (pSecond->pTile->bEventType == TILE_EVENT_TYPE_RAILED) DrawRailedSection(pSecond);
        else DrawViewEntitiesInRange(pSecond, LEVEL_POS_MIN, LEVEL_POS_MAX);
    }
}

// DrawRailedSection @ 0x00443c00 -- __fastcall(ECX = view); interleaves a railed section's bands and rails.
// The order runs inward from the side away from the camera; a centered section draws its middle band last.
// FUNCTION: ROADRASH 0x00443c00
void __fastcall DrawRailedSection(struct TileView *pView)
{
    char *pOrder = g_abRailedPaintOrderCentered;
    struct RoadTile *pTile = pView->pTile;
    int nCenter = g_nViewWidth >> 1 << 16;
    int nStep;

    if (pView->aptOuterEdge[0].x >= nCenter) pOrder = g_abRailedPaintOrderRight;
    else if (pView->aptOuterEdge[1].x <= nCenter) pOrder = g_abRailedPaintOrderLeft;
    for (nStep = RAILED_PAINT_STEPS; nStep; --nStep) {
        switch (*pOrder++) {
        case 0:
            DrawViewEntitiesInRange(pView, LEVEL_POS_MIN, pTile->anOuterEdge[0]);
            break;
        case 1:
            if (pView->pTile->bRailFlags & TILE_RAIL_LEFT) EmitRoadsideRailPanel(pView, 0);
            break;
        case 2:
            DrawViewEntitiesInRange(pView, pTile->anOuterEdge[0], pTile->anOuterEdge[1]);
            break;
        case 3:
            if (pView->pTile->bRailFlags & TILE_RAIL_RIGHT) EmitRoadsideRailPanel(pView, 1);
            break;
        case 4:
            DrawViewEntitiesInRange(pView, pTile->anOuterEdge[1], LEVEL_POS_MAX);
            break;
        }
    }
}

// DrawSlotRoad @ 0x00443cd0 -- __fastcall(ECX = render slot); submits the road and roadside of a slot's views.
// At a fork the branch flag set by UpdateLevelRender picks which view goes first.
// FUNCTION: ROADRASH 0x00443cd0
void __fastcall DrawSlotRoad(struct RenderSlot *pSlot)
{
    struct TileView *pView;

    if (pSlot->nBranchCount == SINGLE_ROAD) {
        pView = pSlot->apViews[0];
        if (pSlot->bVisible) EmitRoadSurface(pView);
        DispatchRoadsideByTileType(pView, 0);
        DispatchRoadsideByTileType(pView, 1);
        return;
    }
    if (pSlot->bVisible) {
        EmitRoadSurface(pSlot->apViews[1 - g_bNearForkBranch]);
        EmitRoadSurface(pSlot->apViews[g_bNearForkBranch]);
    }
    DispatchRoadsideByTileType(pSlot->apViews[1 - g_bNearForkBranch], 1 - g_bNearForkBranch);
    DispatchRoadsideByTileType(pSlot->apViews[g_bNearForkBranch], g_bNearForkBranch);
    EmitForkInnerSides(pSlot);
}

// Declared here rather than at the top on purpose: there, they move DrawRailedSection.
extern int g_nViewHeight;
extern struct RenderBucket g_aRenderBuckets[];
extern int g_anDepthRamp[];
extern int g_nLatchedForkBranch;
extern struct RingSegment *g_pSegmentTable[TILE_RING_COUNT];

// BuildWorldRenderList @ 0x00443d70 -- __fastcall(ECX = packed position, EDX = slots),
// count, camera XY, and current branch on stack, RET 12. The caller supplies one
// extra initialized slot for lookahead. Two contiguous ten-dword contexts preserve
// separate branch integration and previous-edge links across splits and merges.
// FUNCTION: ROADRASH 0x00443d70
void __fastcall BuildWorldRenderList(DWORD dwPosition, struct RenderSlot *pSlots, int nCount, int *pCamera, int nBranch)
{
    BYTE bBehind;
    BYTE bMask;
    BYTE bAbove;
    BYTE bBuildings;
    int nFraction;
    struct RoadTile *pTile;
    int nMin;
    struct TileView *pSecond;
    int nIndex;
    int nRemaining;
    struct RenderContext aContext[2];
    struct RingSegment *pSegment;
    int nOther;
    struct RenderSlot *pSlot;
    int nValue;
    struct TileView *pPrevious;
    struct TileView **ppForkView;
    int nBranches;
    // Declared after nOther: ahead of it, the split's aContext[nOther] link clears leave retail's code.
    struct RoadTile *pOther;

    nOther = 1 - nBranch;
    pSlot = pSlots;
    pSegment = g_pSegmentTable[TILE_RING_INDEX(dwPosition)];
    nBranches = (char)pSegment->bBranchCount;
    nFraction = dwPosition & 255;
    g_bCamInTunnel = 0;
    if (nBranches == 1) {
        pTile = pSegment->apTiles[0];
        g_bCamInTunnel = pTile->bShape == TILE_SHAPE_TUNNEL;
        aContext[0].nStepX = pTile->nCurve * (256 - nFraction) / 256;
        aContext[0].nWorldY = 0; // Retail stores zero, then subtracts below.
        aContext[0].nWorldX = 0;
        aContext[0].nDepth = 256 - nFraction;
        aContext[0].nStepY = pTile->nGrade;
        *(POINT *)&aContext[0].nCameraX = *(POINT *)pCamera;
        aContext[0].pPrevLeft = 0;
        aContext[0].pPrevRight = 0;
        aContext[0].nWorldY -= (nFraction * aContext[0].nStepY) >> 8;
        nRemaining = nCount - 1;
        while (nRemaining >= 0 && pSegment->bBranchCount == 1) {
            pSlot->pSegment = pSegment;
            pSlot->nBranchCount = 1;
            pSlot->nTile = pSegment->nPosition >> 8;
            pSlot->apViews[0]->apNext[1] = pSlot[1].apViews[0];
            pSlot->apViews[0]->apNext[0] = pSlot->apViews[0]->apNext[1];
            pSlot->apViews[0]->pBucket = rr95_draw_bucket(pSlot->nTile, nCount, 0);
            SetupTileView(pTile, pSlot->apViews[0], &aContext[0]);
            pSlot->nClipY = aContext[0].nMaxY;
            pSegment = pSegment->pNext;
            pTile = pSegment->apTiles[0];
            if (pSegment->bBranchCount == 1) {
                aContext[0].nStepX += pTile->nCurve;
                aContext[0].nStepY = pTile->nGrade;
            }
            --nRemaining;
            ++pSlot;
        }
        if (nRemaining >= 0) {
            rr95_split: if (pSegment->nForkEvent == FORK_EVENT_AFTER_SPLIT) {
                memcpy(&aContext[1], &aContext[0], sizeof(aContext[0]));
                aContext[0].pPrevRight = 0;
                aContext[1].pPrevLeft = 0;
                pSlot[-1].apViews[0]->apNext[1] = pSlot->apViews[1];
            } else {
                g_bNearForkBranch = (BYTE)g_nLatchedForkBranch;
                memcpy(&aContext[1], &aContext[0], sizeof(aContext[0]));
                if (!g_nLatchedForkBranch) {
                    aContext[1].nStepX = pSegment->nBranchSpread + aContext[0].nStepX;
                    aContext[1].nWorldX = pSegment->nBranchGap + aContext[0].nWorldX;
                } else {
                    aContext[0].nStepX -= pSegment->nBranchSpread;
                    aContext[0].nWorldX = aContext[1].nWorldX - pSegment->nBranchGap;
                }
                aContext[nOther].pPrevLeft = 0;
                aContext[nOther].pPrevRight = 0;
                ppForkView = &pSlot->apViews[g_nLatchedForkBranch];
                pSlot[-1].apViews[0]->apNext[0] = *ppForkView;
                pSlot[-1].apViews[0]->apNext[1] = *ppForkView;
            }
            while (nRemaining >= 0) { if (nCount > RR95_DRAW_NORMAL_TILES + 1 && pSegment->bBranchCount == 1) { pTile = pSegment->apTiles[0]; nBranch = pSegment->pPrev->bChannel; rr95_draw_step_to_merge(aContext, pSegment); goto rr95_merge; }
                pTile = pSegment->apTiles[0];
                pOther = pSegment->apTiles[1];
                aContext[0].nStepX += pTile->nCurve;
                aContext[0].nStepY = pTile->nGrade;
                aContext[1].nStepX += pOther->nCurve;
                aContext[1].nStepY = pOther->nGrade;
                pSlot->pSegment = pSegment;
                pSlot->nBranchCount = (char)pSegment->bBranchCount;
                pSlot->nTile = pSegment->nPosition >> 8;
                pSlot->apViews[0]->apNext[1] = pSlot[1].apViews[0];
                pSlot->apViews[0]->apNext[0] = pSlot->apViews[0]->apNext[1];
                pSlot->apViews[1]->apNext[1] = pSlot[1].apViews[1];
                pSlot->apViews[1]->apNext[0] = pSlot->apViews[1]->apNext[1];
                pSlot->apViews[0]->pBucket = rr95_draw_bucket(pSlot->nTile, nCount, 0);
                pSlot->apViews[1]->pBucket = rr95_draw_bucket(pSlot->nTile, nCount, 1);
                SetupTileView(pSegment->apTiles[0], pSlot->apViews[0], &aContext[0]);
                SetupTileView(pSegment->apTiles[1], pSlot->apViews[1], &aContext[1]);
                // Assigned in the condition: a plain ?: or a separate nValue = drops retail's reload.
                pSlot->nClipY = (nValue = aContext[0].nMaxY) > aContext[1].nMaxY ? nValue : aContext[1].nMaxY;
                pSegment = pSegment->pNext;
                --nRemaining;
                ++pSlot;
            }
            pSlot[-1].apViews[0]->apNext[0] = 0;
            pSlot[-1].apViews[0]->apNext[1] = 0;
            pSlot[-1].apViews[1]->apNext[0] = 0;
            pSlot[-1].apViews[1]->apNext[1] = 0;
        } else {
            pSlot[-1].apViews[0]->apNext[0] = 0;
            pSlot[-1].apViews[0]->apNext[1] = 0;
        }
    } else {
        pTile = pSegment->apTiles[0];
        pOther = pSegment->apTiles[1];
        aContext[nBranch].nStepX = pSegment->apTiles[nBranch]->nCurve * (256 - nFraction) / 256;
        aContext[nBranch].nWorldX = 0;
        if (!nBranch) {
            aContext[1].nStepX = pSegment->nBranchSpread + aContext[0].nStepX;
            aContext[1].nWorldX = pSegment->nBranchGap;
        } else {
            aContext[0].nStepX = aContext[1].nStepX - pSegment->nBranchSpread;
            aContext[0].nWorldX = -pSegment->nBranchGap;
        }
        aContext[0].nDepth = aContext[1].nDepth = 256 - nFraction;
        *(POINT *)&aContext[0].nCameraX = *(POINT *)&aContext[1].nCameraX = *(POINT *)pCamera;
        aContext[0].pPrevLeft = aContext[1].pPrevLeft = aContext[0].pPrevRight = aContext[1].pPrevRight = 0;
        aContext[0].nStepY = pTile->nGrade;
        aContext[1].nStepY = pOther->nGrade;
        aContext[0].nWorldY = -((nFraction * aContext[0].nStepY) >> 8);
        aContext[1].nWorldY = -((nFraction * aContext[1].nStepY) >> 8);
        nRemaining = nCount - 1;
        while (nRemaining >= 0 && pSegment->bBranchCount == 2) {
            pSlot->pSegment = pSegment;
            pSlot->nBranchCount = 2;
            pSlot->nTile = pSegment->nPosition >> 8;
            pSlot->apViews[0]->apNext[1] = pSlot[1].apViews[0];
            pSlot->apViews[0]->apNext[0] = pSlot->apViews[0]->apNext[1];
            pSlot->apViews[1]->apNext[1] = pSlot[1].apViews[1];
            pSlot->apViews[1]->apNext[0] = pSlot->apViews[1]->apNext[1];
            pSlot->apViews[0]->pBucket = rr95_draw_bucket(pSlot->nTile, nCount, 0);
            pSlot->apViews[1]->pBucket = rr95_draw_bucket(pSlot->nTile, nCount, 1);
            SetupTileView(pSegment->apTiles[0], pSlot->apViews[0], &aContext[0]);
            SetupTileView(pSegment->apTiles[1], pSlot->apViews[1], &aContext[1]);
            if (aContext[0].nMaxY > aContext[1].nMaxY) pSlot->nClipY = aContext[0].nMaxY;
            else pSlot->nClipY = aContext[1].nMaxY;
            pSegment = pSegment->pNext;
            pTile = pSegment->apTiles[0];
            pOther = pSegment->apTiles[1];
            aContext[0].nStepX += pTile->nCurve;
            aContext[0].nStepY = pTile->nGrade;
            aContext[1].nStepX += pOther->nCurve;
            aContext[1].nStepY = pOther->nGrade;
            --nRemaining;
            ++pSlot;
        }
        if (nRemaining >= 0) {
            rr95_merge: if (pSegment->nForkEvent == FORK_EVENT_AFTER_MERGE) {
                aContext[0].pPrevLeft = pSlot[-1].apViews[0];
                aContext[0].pPrevRight = pSlot[-1].apViews[1];
                pSlot[-1].apViews[0]->apNext[1] = pSlot->apViews[0];
                pSlot[-1].apViews[0]->apNext[0] = pSlot[-1].apViews[0]->apNext[1];
                pSlot[-1].apViews[1]->apNext[1] = pSlot->apViews[0];
                pSlot[-1].apViews[1]->apNext[0] = pSlot[-1].apViews[1]->apNext[1];
                pPrevious = pSlot[-1].apViews[0];
                pSecond = pSlot[-1].apViews[1];
                pPrevious->nFarRightX = (pPrevious->pTile->nSeamLaneRight - pCamera[0] + aContext[0].nWorldX) *
                    rr95_draw_scale(aContext[0].nDepth) + VIEW_CENTER_X;
                pSecond->nFarLeftX = (pSecond->pTile->nSeamLaneLeft - pCamera[0] + aContext[0].nWorldX) *
                    rr95_draw_scale(aContext[0].nDepth) + VIEW_CENTER_X;
            } else {
                if (nBranch == 1) memcpy(&aContext[0], &aContext[1], sizeof(aContext[0]));
                aContext[0].pPrevLeft = aContext[0].pPrevRight = pSlot[-1].apViews[nBranch];
                pSlot[-1].apViews[nBranch]->apNext[1] = pSlot->apViews[0];
                pSlot[-1].apViews[nBranch]->apNext[0] = pSlot[-1].apViews[nBranch]->apNext[1];
                pPrevious = pSlot[-1].apViews[1 - nBranch];
                pPrevious->apNext[1] = pPrevious;
                pPrevious->apNext[0] = pPrevious;
                pPrevious->nFarY = pPrevious->nNearY;
                pPrevious->nFarLeftX = pPrevious->nNearLeftX;
                pPrevious->nFarRightX = pPrevious->nNearRightX;
                pPrevious->nFarUnused = pPrevious->nNearUnused;
            }
            while (nRemaining >= 0) { if (pSegment->bBranchCount != 1) { if (nCount <= RR95_DRAW_NORMAL_TILES + 1) break; nOther = 1 - nBranch; goto rr95_split; }
                pSlot->pSegment = pSegment;
                pSlot->nBranchCount = 1;
                pSlot->nTile = pSegment->nPosition >> 8;
                pSlot->apViews[0]->apNext[1] = pSlot[1].apViews[0];
                pSlot->apViews[0]->apNext[0] = pSlot->apViews[0]->apNext[1];
                pSlot->apViews[0]->pBucket = rr95_draw_bucket(pSlot->nTile, nCount, 0);
                pSlot->apViews[1]->pBucket = rr95_draw_bucket(pSlot->nTile, nCount, 1);
                SetupTileView(pTile, pSlot->apViews[0], &aContext[0]);
                pSlot->nClipY = aContext[0].nMaxY;
                pSegment = pSegment->pNext;
                pTile = pSegment->apTiles[0];
                if (pSegment->bBranchCount == 1) {
                    aContext[0].nStepX += pTile->nCurve;
                    aContext[0].nStepY = pTile->nGrade;
                }
                --nRemaining;
                ++pSlot;
            }
            pSlot[-1].apViews[0]->apNext[0] = 0;
            pSlot[-1].apViews[0]->apNext[1] = 0;
        } else {
            pSlot[-1].apViews[0]->apNext[0] = 0;
            pSlot[-1].apViews[0]->apNext[1] = 0;
            pSlot[-1].apViews[1]->apNext[0] = 0;
            pSlot[-1].apViews[1]->apNext[1] = 0;
        }
    }

    nMin = VIEW_BOTTOM_Y;
    pSlot = pSlots;
    pSlot->nClipY = nMin;
    for (nIndex = 0; nIndex < nCount; ++nIndex, ++pSlot) {
        if (pSlot->nBranchCount == 2) {
            bMask = 1;
            bBuildings = pSlots->pSegment->apTiles[0]->bShape == TILE_SHAPE_RBLD;
            bBehind = rr95_draw_ramp[nIndex] < pSlot->pSegment->nBranchGap;
            bMask <<= pSlot->pSegment->nForkEvent;
            if (bMask & (1 << FORK_EVENT_BEFORE_MERGE | 1 << FORK_EVENT_MERGE_SPAN)) {
                bAbove = pSlot->pSegment->bForkDepth >= 0;
                if (bBehind || (bBuildings && !bAbove))
                    pSlot->apViews[1 - g_bNearForkBranch]->bVisible = 0;
            } else if (pSlots->nBranchCount == 2) {
                bAbove = pSlots->pSegment->bForkDepth > 0;
                if (bBehind || (bBuildings && !bAbove))
                    pSlot->apViews[1 - g_bNearForkBranch]->bVisible = 0;
            }
        }
        if (nMin > pSlot->nClipY) nMin = pSlot->nClipY;
        else pSlot->nClipY = nMin;
        nValue = pSlot[1].apViews[0]->nScreenY;
        pSlot->bVisible = !(nMin < nValue || pSlot->apViews[0]->nScreenY < nValue);
    }
    g_nMinRenderSlotClipY = nMin;
}

// SetupTileView @ 0x00444630 -- __fastcall(ECX = tile, EDX = view), context on stack, RET 4.
// The context advances by one 256-unit segment and retains independent previous
// left/right views. Tunnel interpolation divides toward zero; edge interpolation
// instead uses arithmetic shifts. A negative bucket identity prevents rebinding.
// Nonzero event flags lacking both TILE_EVENT_START and TILE_EVENT_BEFORE_END consume an uninitialized retail
// stack word for the second far width; that invalid-input result is unspecified.
// FUNCTION: ROADRASH 0x00444630
void __fastcall SetupTileView(struct RoadTile *pTile, struct TileView *pView, struct RenderContext *pContext)
{
    int nScale;
    int nValue;
    int nSide;
    int nXOffset;
    int nSecondY;
    LONG *pTarget;
    int nSecondWidth;
    int nX;
    int *pEdge;
    int nFirstWidth;
    LONG *pSource;
    int nFirstY;
    int nY;

    pView->bVisible = 1;
    pView->pTile = pTile;
#if defined(_WIN64)
    if (rr95_rebind_art_bucket(pView->pBucket, &g_RenderBucketTemplate,
                               pView->pOwner->nTile, rr95_maf_render_epoch())) {
#else
    if (pView->pOwner->nTile != pView->pBucket->nKey && pView->pBucket->nKey >= 0) {
        memcpy(pView->pBucket, &g_RenderBucketTemplate, sizeof(struct RenderBucket));
        pView->pBucket->nKey = pView->pOwner->nTile;
#endif
        switch (pTile->bShape) {
        case TILE_SHAPE_RBLD:
            BindRoadsideSprites(pTile, pView);
            break;
        case TILE_SHAPE_TUNNEL:
            BindTunnelArchShapes(pView);
        case TILE_SHAPE_RMTN_RDWD:
            BindRoadsideWallShapes(pView);
            break;
        }
    }

    nX = pContext->nWorldX;
    pView->nWorldX = nX;
    nY = pContext->nWorldY;
    pView->nWorldY = nY;
    pView->nDepth = pContext->nDepth;
    nScale = rr95_draw_scale(pContext->nDepth);
    pView->nScale = nScale;
    nY = (pContext->nCameraY - nY) * nScale + VIEW_HORIZON_Y;
    pView->nScreenY = nY;
    nXOffset = nX - pContext->nCameraX;
    pView->nScreenX = nXOffset * nScale + VIEW_CENTER_X;
    pView->nLaneScale = nScale * LANE_UNITS;
    pView->aptRoadEdge[0].x = (pTile->anRoadEdge[0] + nXOffset) * nScale + VIEW_CENTER_X;
    pView->aptRoadEdge[1].x = (pTile->anRoadEdge[1] + nXOffset) * nScale + VIEW_CENTER_X;
    pView->aptOuterEdge[0].x = (pTile->anOuterEdge[0] + nXOffset) * nScale + VIEW_CENTER_X;
    pView->aptOuterEdge[1].x = (pTile->anOuterEdge[1] + nXOffset) * nScale + VIEW_CENTER_X;
    pView->aptOuterEdge[1].y = nY;
    pView->aptOuterEdge[0].y = nY;
    // Retail keeps one pointer to the far edge's nFarY and stores and reloads the near edge through it:
    // pEdge[4], [6] and [7] are nNearY, nNearLeftX and nNearRightX. Named stores move SetupTileView.
    pEdge = &pView->nFarY;
    pEdge[4] = nY;
    pEdge[6] = (pTile->nSeamLaneLeft + nXOffset) * nScale + VIEW_CENTER_X;
    pEdge[7] = (pTile->nSeamLaneRight + nXOffset) * nScale + VIEW_CENTER_X;
    pView->nHeading = ComputeVectorAngle(0x1000000, pContext->nStepX << 16) << 16;

    switch (pTile->bShape) {
    case TILE_SHAPE_RBLD:
        pView->aptRoadEdge[0].y = pView->nScreenY - pTile->anShoulderHeight[0] * nScale;
        pView->aptRoadEdge[1].y = pView->nScreenY - pTile->anShoulderHeight[1] * nScale;
        nFirstWidth = pTile->aptProfile[0].y;
        nSecondWidth = pTile->aptProfile[1].y;
        if (!pTile->bEventFlags) {
            if (!g_nFullDetailCutoffSegment) g_nFullDetailCutoffSegment = 1;
            nXOffset = nFirstWidth * nScale;
            nValue = nSecondWidth * nScale;
            pView->aptProfile[0].y = nXOffset;
            pView->aptProfile[1].y = nValue;
            pView->aptProfile[0].x = -(nXOffset / 2);
            pView->aptProfile[1].x = nValue / 2;
            nValue = nSecondWidth * rr95_draw_scale(pView->nDepth + 256);
            nXOffset = nFirstWidth * rr95_draw_scale(pView->nDepth + 256);
        } else if (pTile->bEventFlags & TILE_EVENT_BEFORE_END) {
            if (!g_nFullDetailCutoffSegment) g_nFullDetailCutoffSegment = pView->pOwner->nTile;
            nXOffset = rr95_draw_scale(pTile->anShoulderWidth[0] + pView->nDepth) * nFirstWidth;
            nValue = rr95_draw_scale(pTile->anShoulderWidth[1] + pView->nDepth) * nSecondWidth;
            pView->aptProfile[0].y = nXOffset;
            pView->aptProfile[1].y = nValue;
            pView->aptProfile[0].x = -(nXOffset / 2);
            pView->aptProfile[1].x = nValue / 2;
            nValue = nSecondWidth * rr95_draw_scale(pView->nDepth + 256);
            nXOffset = nFirstWidth * rr95_draw_scale(pView->nDepth + 256);
        } else if (pTile->bEventFlags & TILE_EVENT_START) {
            nXOffset = nFirstWidth * nScale;
            nValue = nSecondWidth * nScale;
            pView->aptProfile[0].y = nXOffset;
            pView->aptProfile[1].y = nValue;
            pView->aptProfile[0].x = -(nXOffset / 2);
            pView->aptProfile[1].x = nValue / 2;
            nXOffset = rr95_draw_scale(pView->nDepth - pTile->anShoulderWidth[0] + 256) * nFirstWidth;
            nValue = rr95_draw_scale(pView->nDepth - pTile->anShoulderWidth[1] + 256) * nSecondWidth;
        }
        pView->aptProfile[3].y = nValue;
        pView->aptProfile[2].y = nXOffset;
        pView->aptProfile[2].x = -(nXOffset / 2);
        pView->aptProfile[3].x = nValue / 2;
        pView->aptProfile[4].x = pTile->aptProfile[2].y;
        pView->aptProfile[5].x = pTile->aptProfile[3].y;
        pContext->nMaxY = pView->nScreenY;
        break;
    case TILE_SHAPE_RMTN_RDWD:
    case TILE_SHAPE_UNUSED:
    case TILE_SHAPE_TUNNEL:
        pView->aptProfile[0].x = pTile->anBank[0][0] * nScale + pView->nScreenX;
        nValue = pView->nScreenY;
        pView->aptProfile[0].y = nValue;
        pView->aptProfile[2].x = pTile->anBank[0][1] * nScale + pView->nScreenX;
        nFirstY = nValue - pTile->anBank[0][2] * nScale;
        pView->aptProfile[2].y = nFirstY;
        pView->aptProfile[1].x = pTile->anBank[1][0] * nScale + pView->nScreenX;
        pView->aptProfile[1].y = nValue;
        pView->aptProfile[3].x = pTile->anBank[1][1] * nScale + pView->nScreenX;
        nSecondY = nValue - pTile->anBank[1][2] * nScale;
        pView->aptProfile[3].y = nSecondY;
        if (pTile->anBank[1][2] < 0) {
            if (nSecondY > nFirstY) pContext->nMaxY = nSecondY;
            else pContext->nMaxY = nFirstY;
        } else if (pTile->anBank[0][2] < 0) pContext->nMaxY = nFirstY;
        else pContext->nMaxY = nValue;
        if (pView->pTile->bShape == TILE_SHAPE_TUNNEL) {
            nSide = 0;
            if (pView->pTile->anBank[1][2] > 0) nSide = 1;
            // All for cl 10's register ties: each arch point's x before its y, the loop setup after
            // the stores in this order (nValue first), and the screen Y read again into nY, which still holds it.
            // Other forms move this block off retail's registers.
            nY = pView->nScreenY;
            pView->aptRoadEdge[0].y = nY - pTile->anShoulderHeight[0] * nScale;
            pView->aptRoadEdge[1].y = nY - pTile->anShoulderHeight[1] * nScale;
            pView->aptArch[0].x = pView->aptOuterEdge[0].x;
            pView->aptArch[0].y = pView->aptRoadEdge[0].y;
            pView->aptArch[5].x = pView->aptOuterEdge[1].x;
            pView->aptArch[5].y = pView->aptRoadEdge[1].y;
            pView->aptArch[1].x = pView->aptOuterEdge[0].x;
            pView->aptArch[4].x = pView->aptOuterEdge[1].x;
            nValue = pView->aptRoadEdge[0].x;
            nXOffset = pTile->anRoadEdge[1] - pTile->anRoadEdge[0];
            pTarget = &pView->aptArch[2].x;
            pSource = &g_aptTunnelArchProfile[2].x;
            do {
                *pTarget = (*pSource * nXOffset / 256) * nScale + nValue;
                pTarget += 2;
                pSource += 2;
            } while (pSource < &g_aptTunnelArchProfile[4].x);
            nXOffset = pView->nScreenY;
            pTarget = &pView->aptArch[1].y;
            pSource = &g_aptTunnelArchProfile[1].y;
            do {
                nValue = nXOffset;
                nValue -= *pSource * nScale;
                *pTarget = nValue;
                pSource += 2;
                pTarget += 2;
            } while (pSource < &g_aptTunnelArchProfile[5].y);
            pView->ptWallTop.x = pView->aptOuterEdge[1 - nSide].x;
            if (!nSide) pView->ptWallTop.x += pView->nLaneScale / 2;
            else pView->ptWallTop.x -= pView->nLaneScale / 2;
            pView->ptWallTop.y = pView->aptArch[3 - nSide].y;
        } else {
            pView->aptRoadEdge[1].y = pView->nScreenY;
            pView->aptRoadEdge[0].y = pView->nScreenY;
        }
        pView->nScreenElevation = pTile->nElevation * nScale;
        break;
    case TILE_SHAPE_RHIL:
        pView->aptRoadEdge[1].y = pView->nScreenY;
        pView->aptRoadEdge[0].y = pView->nScreenY;
        pContext->nMaxY = ProjectHillProfile(pView);
        if (g_nFullDetailCutoffSegment < 0) g_nFullDetailCutoffSegment = 0;
        break;
    }

    pContext->nDepth += 256;
    pContext->nWorldX += pContext->nStepX;
    pContext->nWorldY += pContext->nStepY;
    if (pContext->pPrevLeft) {
        pContext->pPrevLeft->nFarY = pEdge[4];
        pContext->pPrevLeft->nFarLeftX = pEdge[6];
        nX = pContext->pPrevLeft->pTile->nSeamLaneLeft;
        if (pTile->nSeamLaneLeft != nX)
            pContext->pPrevLeft->nFarLeftX = (pView->nWorldX - pContext->nCameraX + nX) * nScale + VIEW_CENTER_X;
        if (pContext->pPrevLeft->pTile->bShape == TILE_SHAPE_RBLD && (pContext->pPrevLeft->pTile->bEventFlags & (TILE_EVENT_BEFORE_END | TILE_EVENT_START))) {
            nFirstWidth = pContext->pPrevLeft->pTile->anShoulderWidth[0];
            if (pContext->pPrevLeft->pTile->bEventFlags & TILE_EVENT_START) nFirstWidth = 256 - nFirstWidth;
            nXOffset = pContext->pPrevLeft->pTile->anOuterEdge[0] + pContext->pPrevLeft->nWorldX;
            nY = pContext->pPrevLeft->nWorldY + pContext->pPrevLeft->pTile->anShoulderHeight[0];
            rr95_world_to_screen_point(((pTile->anOuterEdge[0] - nXOffset + pView->nWorldX) * nFirstWidth >> 8) + nXOffset,
                               nY + ((pTile->anShoulderHeight[0] - nY + pView->nWorldY) * nFirstWidth >> 8),
                               pContext->pPrevLeft->nDepth + nFirstWidth, &pContext->pPrevLeft->aptCrossCorner[0]);
        }
    }
    if (pContext->pPrevRight) {
        pContext->pPrevRight->nFarY = pEdge[4];
        pContext->pPrevRight->nFarRightX = pEdge[7];
        nX = pContext->pPrevRight->pTile->nSeamLaneRight;
        if (pTile->nSeamLaneRight != nX)
            pContext->pPrevRight->nFarRightX = (pView->nWorldX - pContext->nCameraX + nX) * nScale + VIEW_CENTER_X;
        if (pContext->pPrevRight->pTile->bShape == TILE_SHAPE_RBLD && (pContext->pPrevRight->pTile->bEventFlags & (TILE_EVENT_BEFORE_END | TILE_EVENT_START))) {
            nFirstWidth = pContext->pPrevRight->pTile->anShoulderWidth[1];
            if (pContext->pPrevRight->pTile->bEventFlags & TILE_EVENT_START) nFirstWidth = 256 - nFirstWidth;
            nX = pContext->pPrevRight->pTile->anOuterEdge[1] + pContext->pPrevRight->nWorldX;
            nY = pContext->pPrevRight->nWorldY + pContext->pPrevRight->pTile->anShoulderHeight[1];
            // The separate edge load keeps retail's world-X-first interpolation order.
            nXOffset = pTile->anOuterEdge[1];
            rr95_world_to_screen_point(((pView->nWorldX - nX + nXOffset) * nFirstWidth >> 8) + nX,
                               ((pTile->anShoulderHeight[1] - nY + pView->nWorldY) * nFirstWidth >> 8) + nY,
                               pContext->pPrevRight->nDepth + nFirstWidth, &pContext->pPrevRight->aptCrossCorner[1]);
        }
    }
    pContext->pPrevLeft = pView;
    pContext->pPrevRight = pView;
}

// ResetRenderBuckets @ 0x00444e30 -- no arguments, declared __cdecl.
// Copies CEL 3's pointer into g_apCrossStreetRoadShapes[1], clears the key dword of all RENDER_BUCKET_COUNT
// render buckets, two a pass, and tail-jumps into InitializeRenderSlots.
// FUNCTION: ROADRASH 0x00444e30
void ResetRenderBuckets(void)
{
    struct RenderBucket *pBucket = rr95_draw_buckets;
    int i;

    g_apCrossStreetRoadShapes[1] = g_apCrossStreetRoadShapes[0];
    rr95_draw_distance_begin(); for (i = rr95_draw_tiles + 2; i; i--) {
        *pBucket = (struct RenderBucket){0};
        pBucket++;
        *pBucket = (struct RenderBucket){0};
        pBucket++;
    }
    InitializeRenderSlots();
}

// InitializeRenderSlots @ 0x00444e70 -- no arguments, declared __cdecl.
// Builds the 16.16 depth ramp from g_anPerspectiveScale and repeats its last
// entry one slot past the end, points each render slot at its two embedded
// views and back, and clears the bucket template.
// FUNCTION: ROADRASH 0x00444e70
void InitializeRenderSlots(void)
{
    int i;
    RenderSlot *pSlot;

    for (i = 0; i < rr95_draw_tiles; i++) {
        rr95_draw_ramp[i] = (g_anDepthRampBase[i < DEPTH_RAMP_COUNT ? i : DEPTH_RAMP_COUNT - 1] << 16) / rr95_draw_scale((i + 2) * 256);
    }
    rr95_draw_ramp[i] = rr95_draw_ramp[i - 1];
    g_bDepthRampReady = 1;
    g_nDepthRampLast = rr95_draw_ramp[i - 1];
    for (i = rr95_draw_tiles + 2, pSlot = rr95_draw_slots; i; i--) {
        pSlot->apViews[0] = &pSlot->aViews[0];
        pSlot->apViews[1] = &pSlot->aViews[1];
        pSlot->aViews[1].pOwner = pSlot;
        pSlot->aViews[0].pOwner = pSlot;
        pSlot++;
    }
    g_RenderBucketTemplate.apRowShape[0] = 0;
    g_RenderBucketTemplate.apRowShape[1] = 0;
    g_RenderBucketTemplate.apRowShape[2] = 0;
    g_RenderBucketTemplate.apRowShape[3] = 0;
    g_RenderBucketTemplate.apRowShape[4] = 0;
    g_RenderBucketTemplate.apRowShape[5] = 0;
    g_RenderBucketTemplate.apLeafShape[0][0] = 0;
    g_RenderBucketTemplate.apLeafShape[0][1] = 0;
    g_RenderBucketTemplate.apLeafShape[1][0] = 0;
    g_RenderBucketTemplate.apLeafShape[1][1] = 0;
    g_RenderBucketTemplate.apLeafShape[2][0] = 0;
    g_RenderBucketTemplate.apLeafShape[2][1] = 0;
    g_RenderBucketTemplate.apLeafShape[3][0] = 0;
    g_RenderBucketTemplate.apLeafShape[3][1] = 0;
    g_RenderBucketTemplate.apArchShape[0] = 0;
    g_RenderBucketTemplate.apArchShape[1] = 0;
    g_RenderBucketTemplate.apArchShape[2] = 0;
    g_RenderBucketTemplate.apArchShape[3] = 0;
    g_RenderBucketTemplate.apArchShape[4] = 0;
    g_RenderBucketTemplate.apArchShape[5] = 0;
    g_RenderBucketTemplate.dwUnused54 = 0;
    g_RenderBucketTemplate.pSceneryShape = 0;
    g_RenderBucketTemplate.adwUnused5C[0] = 0;
    g_RenderBucketTemplate.adwUnused5C[1] = 0;
    g_RenderBucketTemplate.apHazardShape[0] = 0;
    g_RenderBucketTemplate.apHazardShape[1] = 0;
    g_RenderBucketTemplate.adwUnused70[0] = 0;
    g_RenderBucketTemplate.adwUnused70[1] = 0;
    g_RenderBucketTemplate.apHazardCache[0] = 0;
    g_RenderBucketTemplate.apHazardCache[1] = 0;
    g_RenderBucketTemplate.apHazardCache[2] = 0;
    g_RenderBucketTemplate.apHazardCache[3] = 0;
    g_RenderBucketTemplate.apHazardCache[4] = 0;
    g_RenderBucketTemplate.apHazardCache[5] = 0;
    g_nMatteLoadCount = 0;
}

// RaceShutdownStub @ 0x00444fa0 -- no arguments; empty in retail. ShutdownRace, its only caller,
// runs it after settling the standings and before ReleaseRaceSimulation.
// FUNCTION: ROADRASH 0x00444fa0
void RaceShutdownStub(void)
{
}

extern int g_nFullDetailCutoffSegment;

// Native perspective/depth allocation, followed by the rail paint orders.
// InitializeRenderSlots @ 0x00444e70 reads the scale/base tables and writes the
// ready byte; projection and skin/menu code retain their shared public readers.
// Definitions follow the functions so their earlier declaration context stays
// unchanged. The .DAT extension keeps its leading native slot, not a new role
// in world rendering.
// GLOBAL: ROADRASH 0x0046f090
char g_szBikerFileExt[] = ".DAT";
#include "DEPTHTAB.H"
// GLOBAL: ROADRASH 0x00473498
char g_bNearForkBranch = 0;
// GLOBAL: ROADRASH 0x0047349c
BYTE g_bDepthRampReady = 0;

// The image holds 34 base distances; InitializeRenderSlots @ 0x00444e70 reads only 32.
// GLOBAL: ROADRASH 0x004734a0
int g_anDepthRampBase[DEPTH_RAMP_COUNT + 2] = {
    3000, 2500, 2200, 2000, 1800, 1600, 1400, 1200, 1000, 800, 700, 700, 700, 700, 700, 700,
    700, 700, 700, 700, 700, 700, 700, 700, 700, 700, 700, 700, 700, 700, 700, 700, 700, 700
};

// DrawRailedSection's paint orders, bands 0, 2, 4 and rails 1, 3.
// GLOBAL: ROADRASH 0x00473528
char g_abRailedPaintOrderRight[8] = {4, 3, 2, 1, 0, 0, 0, 0};
// GLOBAL: ROADRASH 0x00473530
char g_abRailedPaintOrderCentered[8] = {0, 1, 4, 3, 2, 0, 0, 0};
// GLOBAL: ROADRASH 0x00473538
char g_abRailedPaintOrderLeft[8] = {0, 1, 2, 3, 4, 0, 0, 0};
