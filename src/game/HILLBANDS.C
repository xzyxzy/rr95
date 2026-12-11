#if defined(_WIN64)
#include "../compat/pglc_native.h"
#endif
#include "../compat/draw_distance_bridge.h"
#include "../compat/upstream_declarations.h"
#include "RENDERVIEW.H"
#include "CAMERAFRAME.H"

extern int g_nViewWidth;
extern struct RenderNode *g_pDefaultRenderTemplate;

// TILEGEOM.H's bShape values and TILEFORK.H's FORK_EVENT_BEFORE_MERGE, and ROADEDGE.C's depth below which
// a view's bands and shoulder go through the edge blocks. Either header moves EmitHillBands; one shared
// depth moves EmitBuildingFront there.
#define TILE_SHAPE_RBLD 0
#define TILE_SHAPE_RMTN_RDWD 1
#define TILE_SHAPE_RHIL 4
#define FORK_EVENT_BEFORE_MERGE 4
#define EDGE_PROP_NEAR 0x4d2
// The band pairs of a hill profile, one per two of its six aptProfile points.
#define HILL_BAND_PAIRS 3

// Only RENDERNODE.H's two PGLC records: its prototypes bring more declarations than this unit can pay for.
#include "RENDERNODE.H"

void __fastcall EmitSplitGapFill(struct RenderSlot *pSlot);

// EmitHillBands @ 0x0041c390 needs the literal 3/2 alternatives here:
// Boolean + 2 emits the same octant code but swaps its later Boolean frame slots.
#define HILL_OCTANT(n, dx, dy) \
    if ((dx) > 0) { \
        if ((dy) > 0) n = (dy) > (dx) ? 3 : 2; \
        else n = (-(dy) <= (dx)); \
    } else if ((dy) > 0) n = -(dx) >= (dy) ? 5 : 4; \
    else n = (dy) < (dx) ? 7 : 6

// EmitRoadsideRailPanel @ 0x0041c200 -- __fastcall(ECX = tile view, EDX = side).
// One mapped guard-rail panel from this view's inset road edge to the next view's,
// as tall as the rail sprite the tile's bEventParam names in BANK_TABLE_RAILS (MAF bank in bits 6-7,
// entry in bits 0-5), whose height is also kept in bits 2..7 of its bRailFlags. A tile whose
// pSegment->nForkEvent is FORK_EVENT_BEFORE_MERGE, the last branch tile before a merge, projects the far end from
// the tile's own edge offset. Panels wholly off one side of the screen are skipped;
// the shade is 0x10 when the far end sits at or outside the near end, else 0x1f.
// FUNCTION: ROADRASH 0x0041c200
void __fastcall EmitRoadsideRailPanel(struct TileView *pView, int nSide)
{
    int nWidth;
    int nHeight;
    POINT aCorners[4];
    struct TileView *pNext;
    BYTE *pRail;
    int nInset = pView->pTile->bRailInset;
    struct PglcResource *pResource;
    DWORD dwEntry = pView->pTile->bEventParam;
    struct RenderNode *pNode;

    if (!nSide) nInset = -nInset;
    pNext = pView->apNext[0];
    pResource = rr95_draw_art(pView->pTile, dwEntry, BANK_TABLE_RAILS, -1, -1);
#if defined(_WIN64)
    if (!rr95_pglc_is_resource(pResource)) return;
    if (pResource->layout.bLogHeight + pResource->layout.bLastRow >= 10) return; nHeight = (1 << (pResource->layout.bLogHeight + pResource->layout.bLastRow)) * 4;
#else
    if (!pResource) return;
    nHeight = ((1 << pResource->layout.bLogHeight) << pResource->layout.bLastRow) * 4;
#endif
    pRail = &pView->pTile->bRailFlags;
    *pRail = (BYTE)(nHeight / 4 << 2) | *pRail & 3;
    if (pView->pTile->pSegment->nForkEvent == FORK_EVENT_BEFORE_MERGE)
        aCorners[2].x = (pView->pTile->anRoadEdge[nSide] + pNext->nWorldX - g_nRenderCameraX) *
            pNext->nScale + VIEW_CENTER_X;
    else aCorners[2].x = pNext->aptOuterEdge[nSide].x + pNext->nScale * nInset;
    aCorners[2].y = pNext->aptOuterEdge[nSide].y;
    aCorners[1].x = aCorners[2].x;
    aCorners[1].y = aCorners[2].y - pNext->nScale * nHeight;
    nInset = nInset * pView->nScale + pView->aptOuterEdge[nSide].x;
    aCorners[3].x = nInset;
    aCorners[0].x = nInset;
    aCorners[3].y = pView->aptOuterEdge[nSide].y;
    nHeight *= pView->nScale;
    aCorners[0].y = aCorners[3].y - nHeight;
    nWidth = nInset - aCorners[2].x;
    if (nWidth < 0) nWidth = -nWidth;
    pNode = PrepareResourceNode(pResource, nWidth, nHeight);
    if (!pNode) pNode = g_pDefaultRenderTemplate;
    if (aCorners[0].x > VIEW_RIGHT_X && aCorners[1].x > VIEW_RIGHT_X) return;
    if (aCorners[0].x < 0 && aCorners[1].x < 0) return;
    if ((nSide == 0 && aCorners[1].x <= aCorners[0].x) || (nSide == 1 && aCorners[1].x >= aCorners[0].x))
        pNode->dwPixc = 0x10;
    else pNode->dwPixc = 0x1f;
    AppendMappedQuadNode(pNode, aCorners);
}

// Corner nudge for each of the 16 edge-direction pairs.
// GLOBAL: ROADRASH 0x004688e0
int g_anHillCornerNudge[16][2] = {
    {0x3000, -0x6000}, {0x6000, -0x6000}, {0x6000, -0x3000}, {0x6000, 0},
    {0x6000, 0x3000}, {0x6000, 0x6000}, {0x3000, 0x6000}, {0, 0x6000},
    {-0x3000, 0x6000}, {-0x6000, 0x6000}, {-0x6000, 0x3000}, {-0x6000, 0},
    {-0x6000, -0x3000}, {-0x6000, -0x6000}, {-0x3000, -0x6000}, {0, -0x6000}
};
// GLOBAL: ROADRASH 0x00468960
BYTE g_bHillCornerNudge = 1;
// World-space band corners: the neighbor view's in 0..3, this view's in 4..7.
extern POINT g_aHillBandsCorners[8];

struct RenderNode *__fastcall ResolveHillBandShape(struct TileView *pView, int nSide, POINT *pCorners, int nSlot);

// EmitHillBands @ 0x0041c390 -- __fastcall(ECX = tile view, EDX = pair count),
// stack = side, RET 4. Outermost pair first; a negative count draws three pairs
// and a fourth stretching the outer slope to the screen edge while an outer corner
// is on screen. Camera-facing pairs with a corner above pOwner->nClipY are
// drawn, a close view's inner three through EmitEdgeBlockQuads and the rest as mapped
// quads nudged from g_anHillCornerNudge while g_bHillCornerNudge is set. A close pair with no shape
// draws the shared node, shaded by a leftover value, not the pair, as retail does.
// FUNCTION: ROADRASH 0x0041c390
void __fastcall EmitHillBands(struct TileView *pView, int nPairs, int nSide)
{
    // Declared in this order for cl 10's symbol numbers. nOct3 and nOct4 tie on the commutative
    // operand sort key below nOct2, and the candidate numbers pass a multiple of 32 between nOct4
    // and nOct1, which keeps the octants' coloring order. At this number bExtra is what loses a
    // register in the second coloring pass, so no spilled temporary shares aNext's frame slot;
    // a shared slot makes all of aNext's locations alias and blocks two of retail's load moves.

    // Scratch storage has disjoint uses: a saved profile POINT before the loop,
    // then a vertical edge delta in its first LONG (not an X coordinate).
    // Keeping those uses together gives cl 10 retail's shared 8-byte frame slot;
    // a separate scalar or a union changes its allocation and instruction order.
    POINT ptWork;
    struct RoadTile *pTile;
    BYTE bFirst, bNear, bExtra;
    int nOct3, nOct4, nClipY, nOct1, nOct2, nPair, nLod, nTemp, nDX;
    POINT aCorners[4];
    struct TileView *pOther;
    int nTurn;
    struct RenderNode *pNode;
    POINT aNext[5];
    POINT aSelf[5];
    struct EdgeBlock block;

    bExtra = 0;
    bFirst = 1;

    if (nPairs > HILL_BAND_PAIRS) nPairs = HILL_BAND_PAIRS;
    else if (nPairs < 0) {
        bExtra = 1;
        nPairs = HILL_BAND_PAIRS;
    }
    pOther = pView->apNext[nSide];
    aSelf[0] = pView->aptOuterEdge[nSide];
    aSelf[1] = pView->aptProfile[nSide];
    aSelf[2] = pView->aptProfile[nSide + 2];
    aSelf[3] = pView->aptProfile[nSide + 4];
    nClipY = pView->pOwner->nClipY;
    bNear = pView->nDepth < EDGE_PROP_NEAR;
    aNext[0] = pOther->aptOuterEdge[nSide];
    nTemp = pOther->pTile->bShape;
    if (nTemp == TILE_SHAPE_RBLD) {
        aNext[1].x = pView->aptProfile[nSide].x;
        aNext[2].x = pView->aptProfile[nSide + 2].x;
        aNext[3].x = pView->aptProfile[nSide + 4].x;
        aNext[1].y = pOther->aptOuterEdge[nSide].y;
        aNext[2].y = pOther->aptOuterEdge[nSide].y;
        aNext[3].y = pOther->aptOuterEdge[nSide].y;
    } else {
        // Keep both leading copies in the shape arms: cl 10 counts them before
        // merging the common code. The saved middle POINT keeps the aNext group
        // below the shade-offset density, so the profile frame slots match retail.
        if (nTemp == TILE_SHAPE_RMTN_RDWD) {
            aNext[1] = pOther->aptProfile[nSide];
            ptWork = pOther->aptProfile[nSide + 2];
            aNext[2] = ptWork;
            aNext[3] = ptWork;
        } else {
            aNext[1] = pOther->aptProfile[nSide];
            aNext[2] = pOther->aptProfile[nSide + 2];
            aNext[3] = pOther->aptProfile[nSide + 4];
            if (bExtra) {
                if (nSide == 0) {
                    if (aSelf[3].x > 0 || aNext[3].x > 0) {
                        aSelf[4].x = 0;
                        aSelf[4].y = aSelf[2].y;
                        if (aSelf[3].x * 2 - aSelf[2].x <= 0) aSelf[4].x = aSelf[3].x * 2 - aSelf[2].x;
                        aNext[4].y = aNext[2].y;
                        nTemp = aNext[3].x * 2 - aNext[2].x;
                        if (nTemp > 0) aNext[4].x = 0;
                        else aNext[4].x = nTemp;
                        ++nPairs;
                    }
                } else if (aSelf[3].x < VIEW_RIGHT_X || aNext[3].x < VIEW_RIGHT_X) {
                    aSelf[4].y = aSelf[2].y;
                    aSelf[4].x = VIEW_RIGHT_X;
                    // Cache the self slope for retail's compare order. The next
                    // slope below overwrites nTemp before any band uses its shade.
                    if (aSelf[4].x <= (nTemp = aSelf[3].x * 2 - aSelf[2].x)) aSelf[4].x = nTemp;
                    aNext[4].y = aNext[2].y;
                    nTemp = aNext[3].x * 2 - aNext[2].x;
                    if (VIEW_RIGHT_X > nTemp) aNext[4].x = VIEW_RIGHT_X;
                    else aNext[4].x = nTemp;
                    ++nPairs;
                }
            }
        }
    }
    for (nPair = nPairs - 1; nPair >= 0; --nPair) {
        aCorners[0] = aNext[nPair];
        aCorners[1] = aNext[nPair + 1];
        aCorners[2] = aSelf[nPair + 1];
        aCorners[3] = aSelf[nPair];
        if (nSide == 0) {
            if (aCorners[0].x < 0 && aCorners[3].x < 0) continue;
            if (VIEW_RIGHT_X < aCorners[1].x && VIEW_RIGHT_X < aCorners[2].x) continue;
        } else {
            if (VIEW_RIGHT_X < aCorners[0].x && VIEW_RIGHT_X < aCorners[3].x) continue;
            if (aCorners[1].x < 0 && aCorners[2].x < 0) continue;
        }
        if (nSide == 1) {
            if (((aCorners[0].y - aCorners[3].y) >> 12) * ((aCorners[2].x - aCorners[3].x) >> 12) >=
                ((aCorners[2].y - aCorners[3].y) >> 12) * ((aCorners[0].x - aCorners[3].x) >> 12) &&
                ((aCorners[0].y - aCorners[1].y) >> 12) * ((aCorners[2].x - aCorners[1].x) >> 12) <=
                ((aCorners[2].y - aCorners[1].y) >> 12) * ((aCorners[0].x - aCorners[1].x) >> 12))
                continue;
        } else {
            if (((aCorners[0].y - aCorners[3].y) >> 12) * ((aCorners[2].x - aCorners[3].x) >> 12) <=
                ((aCorners[2].y - aCorners[3].y) >> 12) * ((aCorners[0].x - aCorners[3].x) >> 12) &&
                ((aCorners[0].y - aCorners[1].y) >> 12) * ((aCorners[2].x - aCorners[1].x) >> 12) >=
                ((aCorners[2].y - aCorners[1].y) >> 12) * ((aCorners[0].x - aCorners[1].x) >> 12))
                continue;
        }
        if (nClipY <= aCorners[0].y && nClipY <= aCorners[1].y && nClipY <= aCorners[2].y && nClipY <= aCorners[3].y)
            continue;
        if (bNear && nPair < HILL_BAND_PAIRS) {
            nLod = pOther->nDepth >= STRIP_LOD_FAR_DEPTH ? 1 : pOther->nDepth >= STRIP_LOD_MID_DEPTH ? 2 : 3;
            pNode = FindHillBandLodClamped(pView, nSide, aCorners, nPair, 1 << (nLod + 16));
            if (!pNode) {
                pNode = g_pDefaultRenderTemplate;
                pNode->dwPixc = pView->pTile->anBandShade[nSide + nTemp * 2];
                AppendMappedQuadNode(pNode, aCorners);
                continue;
            }
            if (bFirst) {
                bFirst = 0;
                pTile = pView->pTile;
                nTemp = pView->nWorldX;
                g_aHillBandsCorners[4].x = pTile->anOuterEdge[nSide] + nTemp;
                g_aHillBandsCorners[5].x = pTile->aptProfile[nSide].x + nTemp;
                g_aHillBandsCorners[6].x = pTile->aptProfile[nSide + 2].x + nTemp;
                g_aHillBandsCorners[7].x = pTile->aptProfile[nSide + 4].x + nTemp;
                nTemp = pView->nWorldY;
                // Read again, not from nTemp. With HILL_OCTANT's ?: arms, this expression temporary
                // puts each later band test's two setcc temporaries across a multiple of 32.
                g_aHillBandsCorners[4].y = pView->nWorldY;
                g_aHillBandsCorners[5].y = pTile->aptProfile[nSide].y + nTemp;
                g_aHillBandsCorners[6].y = pTile->aptProfile[nSide + 2].y + nTemp;
                g_aHillBandsCorners[7].y = pTile->aptProfile[nSide + 4].y + nTemp;
                pTile = pOther->pTile;
                nTemp = pOther->nWorldX;
                g_aHillBandsCorners[0].x = pTile->anOuterEdge[nSide] + nTemp;
                g_aHillBandsCorners[1].x = pTile->aptProfile[nSide].x + nTemp;
                g_aHillBandsCorners[2].x = pTile->aptProfile[nSide + 2].x + nTemp;
                g_aHillBandsCorners[3].x = pTile->aptProfile[nSide + 4].x + nTemp;
                nTemp = pOther->nWorldY;
                g_aHillBandsCorners[0].y = nTemp;
                g_aHillBandsCorners[1].y = pTile->aptProfile[nSide].y + nTemp;
                g_aHillBandsCorners[2].y = pTile->aptProfile[nSide + 2].y + nTemp;
                g_aHillBandsCorners[3].y = pTile->aptProfile[nSide + 4].y + nTemp;
                block.nLimitY = nClipY;
                block.nDepth = pOther->nDepth;
                block.pCorners = aCorners;
            }
            block.pTemplate = pNode;
            block.ptEdge0Top = g_aHillBandsCorners[nPair];
            block.bInset = 0;
            block.ptEdge1Top = g_aHillBandsCorners[nPair + 1];
            block.ptEdge1Bottom = g_aHillBandsCorners[nPair + 5];
            block.ptEdge0Bottom = g_aHillBandsCorners[nPair + 4];
            if ((nPair > 2) != (nSide == 1)) pNode->dwFlags = pNode->dwFlags & 0xfffcffff | 0x40000;
            else pNode->dwFlags = pNode->dwFlags & 0xfffaffff | 0x20000;
            pNode->dwPixc = pView->pTile->anBandShade[nSide + nPair * 2];
            EmitEdgeBlockQuads(&block);
            continue;
        }
        if (nPair > 2) {
            aCorners[0] = aCorners[1];
            aCorners[1] = aNext[nPair];
            aCorners[3] = aCorners[2];
            aCorners[2] = aSelf[nPair];
            nTemp = 2;
        } else nTemp = nPair;
        if (g_bHillCornerNudge) {
            nDX = aCorners[1].x - aCorners[0].x;
            ptWork.x = aCorners[1].y - aCorners[0].y;
            HILL_OCTANT(nOct1, nDX, ptWork.x);
            nDX = aCorners[2].x - aCorners[1].x;
            ptWork.x = aCorners[2].y - aCorners[1].y;
            HILL_OCTANT(nOct2, nDX, ptWork.x);
            nDX = aCorners[3].x - aCorners[2].x;
            ptWork.x = aCorners[3].y - aCorners[2].y;
            HILL_OCTANT(nOct3, nDX, ptWork.x);
            nDX = aCorners[0].x - aCorners[3].x;
            ptWork.x = aCorners[0].y - aCorners[3].y;
            HILL_OCTANT(nOct4, nDX, ptWork.x);
            if ((nPair > 2) != (nSide == 1)) {
                nTurn = (nOct4 + 4) & 7;
                if (nOct1 != nTurn) {
                    if (nOct1 <= nTurn) nTurn = (nTurn + nOct1 + 8) & 15;
                    else nTurn += nOct1;
                    aCorners[0].x += g_anHillCornerNudge[nTurn][0];
                    aCorners[0].y += g_anHillCornerNudge[nTurn][1];
                }
                nOct1 = (nOct1 + 4) & 7;
                if (nOct2 != nOct1) {
                    if (nOct2 <= nOct1) nOct1 = (nOct1 + nOct2 + 8) & 15;
                    else nOct1 += nOct2;
                    aCorners[1].x += g_anHillCornerNudge[nOct1][0];
                    aCorners[1].y += g_anHillCornerNudge[nOct1][1];
                }
                nOct2 = (nOct2 + 4) & 7;
                if (nOct2 != nOct3) {
                    nTurn = nOct2 < nOct3 ? nOct3 + nOct2 : (nOct3 + nOct2 + 8) & 15;
                    aCorners[2].x += g_anHillCornerNudge[nTurn][0];
                    aCorners[2].y += g_anHillCornerNudge[nTurn][1];
                }
                nOct3 = (nOct3 + 4) & 7;
                if (nOct3 != nOct4) {
                    // nOct3 and nOct4 tie on the sort key, so this sum keeps its source order.
                    nTurn = nOct3 < nOct4 ? nOct3 + nOct4 : (nOct3 + nOct4 + 8) & 15;
                    aCorners[3].x += g_anHillCornerNudge[nTurn][0];
                    aCorners[3].y += g_anHillCornerNudge[nTurn][1];
                }
            } else {
                nTurn = (nOct4 + 4) & 7;
                if (nOct1 != nTurn) {
                    if (nOct1 >= nTurn) nTurn = (nTurn + nOct1 + 8) & 15;
                    else nTurn += nOct1;
                    aCorners[0].x += g_anHillCornerNudge[nTurn][0];
                    aCorners[0].y += g_anHillCornerNudge[nTurn][1];
                }
                nOct1 = (nOct1 + 4) & 7;
                if (nOct2 != nOct1) {
                    if (nOct2 >= nOct1) nOct1 = (nOct1 + nOct2 + 8) & 15;
                    else nOct1 += nOct2;
                    aCorners[1].x += g_anHillCornerNudge[nOct1][0];
                    aCorners[1].y += g_anHillCornerNudge[nOct1][1];
                }
                nOct2 = (nOct2 + 4) & 7;
                if (nOct2 != nOct3) {
                    if (nOct2 <= nOct3) nOct2 = (nOct2 + nOct3 + 8) & 15;
                    else nOct2 += nOct3;
                    aCorners[2].x += g_anHillCornerNudge[nOct2][0];
                    aCorners[2].y += g_anHillCornerNudge[nOct2][1];
                }
                nOct3 = (nOct3 + 4) & 7;
                if (nOct3 != nOct4) {
                    if (nOct3 <= nOct4) nOct3 = (nOct3 + nOct4 + 8) & 15;
                    else nOct3 += nOct4;
                    aCorners[3].x += g_anHillCornerNudge[nOct3][0];
                    aCorners[3].y += g_anHillCornerNudge[nOct3][1];
                }
            }
        }
        pNode = ResolveHillBandShape(pView, nSide, aCorners, nTemp);
        pNode->dwPixc = pView->pTile->anBandShade[nSide + nTemp * 2];
        pNode = AppendMappedQuadNode(pNode, aCorners);
        if ((nPair > 2) != (nSide == 1)) pNode->dwFlags = pNode->dwFlags & 0xfffcffff | 0x40000;
        else pNode->dwFlags = pNode->dwFlags & 0xfffaffff | 0x20000;
    }
}

// ResolveHillBandShape @ 0x0041cf60 -- __fastcall(ECX = tile view, EDX = side),
// stack = corners, slot, RET 8. On first use resolves the slot's band shape from
// the tile's abSideSprite[side], cached in pBucket->apRowShape, then prepares it with
// the longer side edge as height and the first edge as width, each dx + dy - min(dx, dy) / 2.
// Returns the shared node when either step fails.
// FUNCTION: ROADRASH 0x0041cf60
struct RenderNode *__fastcall ResolveHillBandShape(struct TileView *pView, int nSide, POINT *pCorners, int nSlot)
{
    void **pRow = &pView->pBucket->apRowShape[nSlot * 2];
    struct RenderNode *pNode;
    int nWidth, nHeight, nDY, nMin;

    if (!pRow[nSide]) {
        if (!(pRow[nSide] = rr95_draw_art(pView->pTile, pView->pTile->abSideSprite[nSide], BANK_TABLE_SIDE_SPRITES, -1, nSlot)))
            return g_pDefaultRenderTemplate;
    }
    nHeight = pCorners[2].x - pCorners[1].x;
    if (nHeight < 0) nHeight = -nHeight;
    nDY = pCorners[2].y - pCorners[1].y;
    if (nDY < 0) nDY = -nDY;
    nMin = nDY < nHeight ? nDY : nHeight;
    nHeight = nHeight - nMin / 2 + nDY;
    nWidth = pCorners[3].x - pCorners[0].x;
    if (nWidth < 0) nWidth = -nWidth;
    nDY = pCorners[3].y - pCorners[0].y;
    if (nDY < 0) nDY = -nDY;
    nMin = nDY < nWidth ? nDY : nWidth;
    nWidth = nWidth - nMin / 2 + nDY;
    nHeight = nHeight > nWidth ? nHeight : nWidth;
    nWidth = pCorners[1].x - pCorners[0].x;
    if (nWidth < 0) nWidth = -nWidth;
    nDY = pCorners[1].y - pCorners[0].y;
    if (nDY < 0) nDY = -nDY;
    nMin = nDY < nWidth ? nDY : nWidth;
    nWidth = nWidth - nMin / 2 + nDY;
    pNode = PrepareResourceNode(pRow[nSide], nWidth, nHeight);
    if (!pNode) return g_pDefaultRenderTemplate;
    return pNode;
}

char __fastcall IsQuadOnScreenX(struct TileView *pView, POINT *pQuad, char bReversed);
void __fastcall EmitEdgeBlockSprites(struct EdgeBlock *pBlock);

// FindHillBandLodClamped @ 0x0041d060 -- __fastcall(ECX = tile view, EDX = side),
// stack = corners, slot, minimum height, RET 0xc. The same cached shape, prepared
// with the first edge as width and the second as height, raised to the minimum;
// EAX = null when the shape cannot be resolved.
// FUNCTION: ROADRASH 0x0041d060
struct RenderNode *__fastcall FindHillBandLodClamped(struct TileView *pView, int nSide, POINT *pCorners, int nSlot, int nMinSize)
{
    void **pRow = &pView->pBucket->apRowShape[nSlot * 2];
    int nWidth, nHeight, nY, nMin;

    if (!pRow[nSide]) {
        if (!(pRow[nSide] = rr95_draw_art(pView->pTile, pView->pTile->abSideSprite[nSide], BANK_TABLE_SIDE_SPRITES, -1, nSlot)))
            return 0;
    }
    nWidth = pCorners[1].x - pCorners[0].x;
    if (nWidth < 0) nWidth = -nWidth;
    nY = pCorners[1].y - pCorners[0].y;
    if (nY < 0) nY = -nY;
    nMin = nWidth < nY ? nWidth : nY;
    nWidth = nWidth - (nMin >> 1) + nY;
    nHeight = pCorners[2].x - pCorners[1].x;
    if (nHeight < 0) nHeight = -nHeight;
    nY = pCorners[2].y - pCorners[1].y;
    if (nY < 0) nY = -nY;
    nMin = nY < nHeight ? nY : nHeight;
    nHeight = nHeight - (nMin >> 1) + nY;
    if (nMinSize > nHeight) nHeight = nMinSize;
    return PrepareResourceNode(pRow[nSide], nWidth, nHeight);
}

// EmitHillEdgeSpriteRun @ 0x0041d110 -- __fastcall(ECX = tile view, EDX = side).
// Tiles the side's edge sprite (BANK_TABLE_EDGE_SPRITES, leaf 2 of the tile's abEdgeSprite[side], cached in
// pBucket->apLeafShape) from the next view's edge to this view's, up to the view's side strip count,
// stepping outward until a tile's leading corner leaves the screen. Tiles whose X
// span misses the screen are skipped. The cached PGLC resource and the prepared
// RenderNode are separate objects; PrepareResourceNode returns the resource's node.
// FUNCTION: ROADRASH 0x0041d110
void __fastcall EmitHillEdgeSpriteRun(struct TileView *pView, int nSide)
{
    int nValue;
    int nTop;
    int nStep;
    int nBottom;
    int nOtherStep;
    int nSlot = 2;
    int nCount;
    int nEdge;
    struct PglcResource *pResource;
    struct RenderNode *pNode;
    POINT aCorners[4];

    // nStep precedes nBottom in the declarations for the corner sum's LEA order.
    nTop = pView->nFarY;
    nBottom = pView->nNearY;
    nStep = pView->nScale << 8;
    nOtherStep = pView->apNext[nSide]->nScale;

    pResource = pView->pBucket->apLeafShape[nSlot][nSide];
    // Unproven, not recovered source: a range check on a slot that is always 2. It emits no code,
    // but the test keeps the leaf load and scale shift in retail's order.
    if (nSlot < 0 || nSlot >= 4) return;
    nOtherStep <<= 8;
    if (!pResource) {
        pResource = rr95_draw_art(pView->pTile, pView->pTile->abEdgeSprite[nSide], BANK_TABLE_EDGE_SPRITES, -1, nSlot);
        pView->pBucket->apLeafShape[nSlot][nSide] = pResource;
    }
    pNode = PrepareResourceNode(pView->pBucket->apLeafShape[nSlot][nSide], nOtherStep, nBottom - nTop);
    if (!nSide) {
        nStep = -nStep;
        nOtherStep = -nOtherStep;
    }
    nEdge = pView->aptOuterEdge[nSide].x;
    nValue = pView->apNext[nSide]->aptOuterEdge[nSide].x;
    aCorners[0].x = nValue;
    aCorners[0].y = nTop;
    nValue += nOtherStep;
    aCorners[1].x = nValue;
    aCorners[2].x = nEdge + nStep;
    aCorners[3].x = nEdge;
    aCorners[3].y = nBottom;
    nCount = GetSideStripCount(pView);
    while (nCount-- > 0) {
        if (!(nSide == 0 ? aCorners[0].x > 0 : VIEW_RIGHT_X > aCorners[0].x)) break;
        if (IsQuadOnScreenX(pView, aCorners, (char)(nSide == 0)))
            PushHorizontalQuadNode(pNode, aCorners);
        aCorners[0].x += nOtherStep;
        aCorners[1].x += nOtherStep;
        aCorners[2].x += nStep;
        aCorners[3].x += nStep;
    }
}

// EmitRoadShoulderStrip @ 0x0041d260 -- __fastcall(ECX = tile view, EDX = side).
// The shoulder strip between the road edge and the roadside. The next view's end
// takes the flat edge on building and hill tiles and the raised one otherwise; this
// view's end takes the flat edge only on a hill tile. Tile bRightLanes or bLeftLanes moves the
// roadside corners one unit outward. Off-screen strips are skipped; close views
// go through EmitEdgeBlockSprites, far ones push a horizontal quad.
// Keep pTile explicit: with the typed edge locals above, this restores the leaf
// load's [EDI + EDX + 0x14a] operand order at 0x0041d487. Direct constant nudges
// replace nNudge so the extra pointer does not move EmitHillSplitViews' registers.
// FUNCTION: ROADRASH 0x0041d260
void __fastcall EmitRoadShoulderStrip(struct TileView *pView, int nSide)
{
    struct TileView *pOther = pView->apNext[nSide];
    struct RoadTile *pTile;
    void **pSlot;
    struct RenderNode *pNode;
    int nWidth, nHeight;
    POINT aCorners[4];
    struct EdgeBlock block;

    if (pOther->pTile->bShape != TILE_SHAPE_RHIL && pOther->pTile->bShape != TILE_SHAPE_RBLD) {
        if (pView->nDepth < EDGE_PROP_NEAR) {
            block.ptEdge0Top.x = pOther->pTile->anRoadEdge[nSide] + pOther->nWorldX;
            block.ptEdge0Top.y = pOther->nWorldY;
            block.ptEdge1Top.x = pOther->pTile->anBank[nSide][0] + pOther->nWorldX;
        }
        aCorners[0].x = pOther->aptRoadEdge[nSide].x;
        aCorners[0].y = pOther->aptOuterEdge[nSide].y & VIEW_GRID_MASK;
        aCorners[1].x = pOther->aptProfile[nSide].x;
    } else {
        if (pView->nDepth < EDGE_PROP_NEAR) {
            block.ptEdge0Top.x = pOther->pTile->anRoadEdge[nSide] + pOther->nWorldX;
            block.ptEdge0Top.y = pOther->nWorldY;
            block.ptEdge1Top.x = pOther->pTile->anOuterEdge[nSide] + pOther->nWorldX;
        }
        aCorners[0].x = pOther->aptRoadEdge[nSide].x;
        aCorners[0].y = pOther->aptOuterEdge[nSide].y & VIEW_GRID_MASK;
        aCorners[1].x = pOther->aptOuterEdge[nSide].x;
    }
    pTile = pView->pTile;
    if (pTile->bShape == TILE_SHAPE_RHIL) {
        if (pView->nDepth < EDGE_PROP_NEAR) {
            block.ptEdge1Bottom.x = pView->pTile->anOuterEdge[nSide] + pView->nWorldX;
            block.ptEdge0Bottom.x = pView->pTile->anRoadEdge[nSide] + pView->nWorldX;
            block.ptEdge0Bottom.y = pView->nWorldY;
        }
        aCorners[2].x = pView->aptOuterEdge[nSide].x;
        aCorners[3].x = pView->aptRoadEdge[nSide].x;
        aCorners[3].y = pView->aptOuterEdge[nSide].y & VIEW_GRID_MASK;
    } else {
        if (pView->nDepth < EDGE_PROP_NEAR) {
            block.ptEdge1Bottom.x = pView->pTile->anBank[nSide][0] + pView->nWorldX;
            block.ptEdge0Bottom.x = pView->pTile->anRoadEdge[nSide] + pView->nWorldX;
            block.ptEdge0Bottom.y = pView->nWorldY;
        }
        aCorners[2].x = pView->aptProfile[nSide].x;
        aCorners[3].x = pView->aptRoadEdge[nSide].x;
        aCorners[3].y = pView->aptOuterEdge[nSide].y & VIEW_GRID_MASK;
    }
    if (nSide == 0) {
        if (aCorners[0].x < 0 || VIEW_RIGHT_X < aCorners[1].x) return;
        if (pView->pTile->bLeftLanes + pView->pTile->bRightLanes > 0) {
            aCorners[1].x -= 0x10000;
            aCorners[2].x -= 0x10000;
        }
    } else {
        if (aCorners[1].x < 0 || VIEW_RIGHT_X < aCorners[0].x) return;
        if (pView->pTile->bLeftLanes + pView->pTile->bRightLanes > 0) {
            aCorners[1].x += 0x10000;
            aCorners[2].x += 0x10000;
        }
    }
    nWidth = aCorners[1].x - aCorners[0].x;
    if (nWidth < 0) nWidth = -nWidth;
    nHeight = aCorners[3].y - aCorners[0].y;
    if (nHeight < 0) nHeight = -nHeight;
    pSlot = &pView->pBucket->apLeafShape[0][nSide];
    if (!*pSlot) *pSlot = rr95_draw_art(pTile, pTile->abEdgeSprite[nSide], BANK_TABLE_EDGE_SPRITES, -1, 0);
    pNode = PrepareResourceNode(*pSlot, nWidth, nHeight);
    if (pView->nDepth < EDGE_PROP_NEAR) {
        block.nDepth = pOther->nDepth;
        block.pCorners = aCorners;
        block.pTemplate = pNode;
        block.nSide = nSide;
        EmitEdgeBlockSprites(&block);
        return;
    }
    PushHorizontalQuadNode(pNode, aCorners);
}

extern char g_bNearForkBranch;

// EmitHillSplitViews @ 0x0041d500 -- __fastcall(ECX = render slot, EDX = mode),
// stack = lean, RET 4. Mode 0 fills the gap of a split road; modes 1 and 2 draw
// both halves' shoulders, then their hill bands with the median between them,
// half B first unless the fork selector is set. Pair counts come from the segment,
// raised to the next segment's or, when that is not a split, to the fork side's
// defaults. The lean is never read.
// FUNCTION: ROADRASH 0x0041d500
void __fastcall EmitHillSplitViews(struct RenderSlot *pSlot, int nMode, int nLean)
{
    struct TileView *pViewA = pSlot->apViews[0];
    struct RingSegment *pSegment = pSlot->pSegment;
    struct TileView *pViewB = pSlot->apViews[1];
    struct RoadTile *pTile = pViewA->pTile;
    struct RingSegment *pNext;
    int nPairsA, nPairsB, nBandsA, nBandsB;

    switch (nMode) {
    case 0:
        EmitSplitGapFill(pSlot);
        return;
    case 1:
    case 2:
        if (pViewA->bVisible) EmitRoadShoulderStrip(pViewA, 1);
        if (pViewB->bVisible) EmitRoadShoulderStrip(pViewB, 0);
        pNext = pSegment->pNext;
        nPairsA = pNext->bHillBandsA;
        nPairsB = pNext->bHillBandsB;
        if (pNext->bBranchCount != 2) {
            if (pTile->apNext[0] == pTile) {
                nPairsA = 0;
                nPairsB = HILL_BAND_PAIRS;
            } else {
                nPairsA = HILL_BAND_PAIRS;
                nPairsB = 0;
            }
        }
        nBandsA = pSegment->bHillBandsA;
        if (nBandsA <= nPairsA) nBandsA = nPairsA;
        nBandsB = pSegment->bHillBandsB;
        if (nBandsB <= nPairsB) nBandsB = nPairsB;
        if (!g_bNearForkBranch) {
            if (pViewB->bVisible) EmitHillBands(pViewB, nBandsB, 0);
            if (nBandsA > HILL_BAND_PAIRS) EmitHillMedianFace(pViewA, pViewB);
            if (pViewA->bVisible) EmitHillBands(pViewA, nBandsA, 1);
        } else {
            if (pViewA->bVisible) EmitHillBands(pViewA, nBandsA, 1);
            if (nBandsA > HILL_BAND_PAIRS) EmitHillMedianFace(pViewA, pViewB);
            if (pViewB->bVisible) EmitHillBands(pViewB, nBandsB, 0);
        }
    }
}

// EmitHillMedianFace @ 0x0041d620 -- __fastcall(ECX = view A, EDX = view B).
// Closes the median between the two halves of a split road with one mapped quad
// when its X span overlaps the screen.
// FUNCTION: ROADRASH 0x0041d620
void __fastcall EmitHillMedianFace(struct TileView *pViewA, struct TileView *pViewB)
{
    POINT aCorners[4];
    struct RenderNode *pNode;

    aCorners[0] = pViewA->apNext[1]->aptProfile[5];
    aCorners[1] = pViewB->apNext[0]->aptProfile[4];
    aCorners[2] = pViewB->aptProfile[4];
    aCorners[3] = pViewA->aptProfile[5];
    if (IsQuadOnScreenX(0, aCorners, 0)) {
        pNode = ResolveHillBandShape(pViewA, 1, aCorners, 2);
        AppendMappedQuadNode(pNode, aCorners);
    }
}

// The two offsets, SCENEPROJ.C's clamps, are unused here: each enum constant counts as a declaration, and
// without them ProjectHillProfile moves off retail's code.
enum {
    HILL_PROFILE_POINTS = 6, HILL_PROFILE_SOURCE_OFFSET = 0xf0, HILL_PROFILE_TARGET_INDEX = 28,
    PROJECT_SCALE_LIMIT = 0x10000, PROJECT_HALF_UNIT = 0x8000, PROJECT_HORIZON_Y = 0x5a0000,
    PROJECT_CLAMP_POSITIVE = 0x40000000, PROJECT_CLAMP_NEGATIVE = -0x40000000
};

// ProjectHillProfile @ 0x0041d6d0 -- __fastcall(ECX = tile view), EAX = maximum Y.
// SetupTileView @ 0x00444630 stores this return into pContext->nMaxY. Only large-scale X projection is clamped,
// and the negative arm tests the product before adding the screen-center bias.
// FUNCTION: ROADRASH 0x0041d6d0
int __fastcall ProjectHillProfile(struct TileView *pView)
{
    POINT *pSource = pView->pTile->aptProfile;
    POINT *pTarget = pView->aptProfile;
    int nScale = pView->nScale;
    int nXOffset = pView->nWorldX - g_nRenderCameraX;
    int nYOffset = g_nRenderCameraY - pView->nWorldY;
    int nCount, nX, nY;
    int nMaximum = pView->nScreenY;

    if (nScale < PROJECT_SCALE_LIMIT) {
        for (nCount = HILL_PROFILE_POINTS; nCount; --nCount) {
            pTarget->x = (pSource->x + nXOffset) * nScale + (g_nViewWidth & ~1) * PROJECT_HALF_UNIT;
            ++pSource;
            nY = (nYOffset - pSource[-1].y) * nScale + PROJECT_HORIZON_Y;
            if (nMaximum < nY) nMaximum = nY;
            pTarget->y = nY;
            ++pTarget;
        }
        return nMaximum;
    }
    for (nCount = HILL_PROFILE_POINTS; nCount; --nCount) {
        nX = nXOffset + pSource->x;
        if (nX >= 0) {
            nX = nX * nScale + (g_nViewWidth & ~1) * PROJECT_HALF_UNIT;
            if (nX >= 0) pTarget->x = nX;
            else pTarget->x = PROJECT_CLAMP_POSITIVE;
        } else {
            nX *= nScale;
            if (nX < 0) pTarget->x = (g_nViewWidth & ~1) * PROJECT_HALF_UNIT + nX;
            else pTarget->x = PROJECT_CLAMP_NEGATIVE;
        }
        nY = (nYOffset - pSource->y) * nScale + PROJECT_HORIZON_Y;
        if (nMaximum < nY) nMaximum = nY;
        pTarget->y = nY;
        ++pSource;
        ++pTarget;
    }
    return nMaximum;
}
