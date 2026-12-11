#if defined(_WIN64)
#include "../compat/scene_art_native.h"
#endif
#include "../compat/draw_distance_bridge.h"
#include "../compat/race_detail_bridge.h"
#include "../compat/native_120hz_bridge.h"
#include "HAZARDANIM.H"
#include "RENDERVIEW.H"
#include "CAMERAFRAME.H"

// ROADDISPATCH.C's depth nearer than which nothing is projected; one shared definition moves ClipSplitQuadToNearDepth.
#define NEAR_CLIP_DEPTH 0xd2

#include "DYNFRAME.H"

struct RenderNode *__fastcall PushScaledSpriteNode(struct RenderNode *pTemplate, int *pSpan);
struct RenderNode *__fastcall AppendMappedQuadNode(struct RenderNode *pTemplate, POINT *pCorners);
struct RenderNode *__fastcall PushHorizontalQuadNode(struct RenderNode *pTemplate, POINT *pCorners);
DWORD *__fastcall GetRenderNodeSource(struct RenderNode *pNode, int nUnused);
void __fastcall ProjectScenerySprite(struct TileView *pView, struct SceneryList *pList, int nIndex, char bResolved);

enum {
    SHAPE_DYNAMIC_FRAME = 12345678,
    SCENERY_MIRROR_X = 0x1,
    SCENERY_BOXES_KNOWN = 0x4
};

// ANIMLOOK.H now declares these two record tags.
#include "ANIMREC.H"

// DispatchTileSpriteList @ 0x0044b5f0 -- __fastcall(ECX = tile view, EDX = minimum position), stack = limit, RET 4.
// Projects each of the tile's scenery placements whose lateral offset lies in
// [minimum, limit).
// FUNCTION: ROADRASH 0x0044b5f0
void __fastcall DispatchTileSpriteList(struct TileView *pView, int nMinPos, int nMaxPos)
{
    struct RoadTile *pTile = pView->pTile;
    int i;
    int nPos;

    for (i = 0; i < pTile->scenery.bCount; ++i) {
        nPos = pTile->scenery.anLane[i];
        if (nPos >= nMinPos && nPos < nMaxPos)
            ProjectScenerySprite(pView, &pTile->scenery, i, 0);
    }
}

// EmitTrackSpriteQuad projects with g_nViewWidth (0x0046667c), not the separate g_nViewportBaseWidth (0x00466674).
extern int g_anPerspectiveScale[0x1100], g_nViewWidth, g_nViewHeight;
extern DWORD g_adwReciprocalTable[1024];

// ProjectScenerySprite @ 0x0044b630 -- __fastcall(ECX = tile view, EDX = scenery list), stack = index, resolved flag, RET 8.
// Resolves the list's shape record (cached per list, or per entry when resolved),
// projects entry index between this view and the next, culls it against the view
// and emits a perspective quad node.
// FUNCTION: ROADRASH 0x0044b630
void __fastcall ProjectScenerySprite(struct TileView *pView, struct SceneryList *pList, int nIndex, char bResolved)
{
    int nScale;
    int nSize;
    struct ShapeFrame *pRecord;
    struct RenderNode *pShape;
    struct DynamicFrame *pChunk;
    void **pSlot;
    struct TileView *pNext;
    int nX;
    int nY;
    int aSpan[4];

    nScale = rr95_draw_scale(pView->nDepth + 0x80);
    nSize = pList->bSize * nScale >> 2;
    // An unsigned stride on a byte pointer keeps the apHazardCache offset out of the scaled index, as retail does.
#if defined(_WIN64)
    if (bResolved) pRecord = pView->pBucket->apHazardCache[nIndex * 3];
#else
    if (bResolved) pRecord = *(struct ShapeFrame **)((BYTE *)pView->pBucket->apHazardCache + nIndex * 12U);
#endif
    else pRecord = pView->pBucket->pSceneryRecord;
    if (pRecord) pShape = pRecord->pNode;
    if (pRecord && pShape) {
        pShape->pSource = pRecord->pSource;
        pShape->nWidth = g_adwReciprocalTable[pRecord->nWidth];
        pShape->nHeight = g_adwReciprocalTable[pRecord->nHeight];
        pChunk = (struct DynamicFrame *)pRecord->pSource;
#if defined(_WIN64)
        if (pChunk && pChunk->dwMagic == SHAPE_DYNAMIC_FRAME && (unsigned)(pChunk->nRight - pChunk->nLeft) < 1024 && (unsigned)(pChunk->nBottom - pChunk->nTop) < 1024) {
#else
        if (pChunk->dwMagic == SHAPE_DYNAMIC_FRAME) {
#endif
            pShape->nWidth = g_adwReciprocalTable[pChunk->nRight - pChunk->nLeft];
            pShape->nHeight = g_adwReciprocalTable[pChunk->nBottom - pChunk->nTop];
        }
    } else {
        if (bResolved) {
            pSlot = &pView->pBucket->apHazardShape[nIndex];
            if (!*pSlot) *pSlot = rr95_draw_art(pView->pTile, pList->bShape, BANK_TABLE_HAZARDS, -1, 0);
        } else {
            pSlot = &pView->pBucket->pSceneryShape;
            if (!*pSlot) *pSlot = rr95_draw_art(pView->pTile, pList->bShape, BANK_TABLE_SCENERY, -1, -1);
        }
        if (!*pSlot) return;
        pRecord = SelectShapeFrameRecord(*pSlot, 2);
        if (!pRecord) return;
        pShape = pRecord->pNode;
        if (!pShape) return;
#if defined(_WIN64)
        if (bResolved) pView->pBucket->apHazardCache[nIndex * 3] = pRecord;
#else
        if (bResolved) *(struct ShapeFrame **)((BYTE *)pView->pBucket->apHazardCache + nIndex * 12U) = pRecord;
#endif
        else pView->pBucket->pSceneryRecord = pRecord;
        pChunk = (struct DynamicFrame *)pRecord->pSource;
#if defined(_WIN64)
        if (pChunk && pChunk->dwMagic == SHAPE_DYNAMIC_FRAME && (unsigned)(pChunk->nRight - pChunk->nLeft) < 1024 && (unsigned)(pChunk->nBottom - pChunk->nTop) < 1024) {
#else
        if (pChunk->dwMagic == SHAPE_DYNAMIC_FRAME) {
#endif
            pShape->nWidth = g_adwReciprocalTable[pChunk->nRight - pChunk->nLeft];
            pShape->nHeight = g_adwReciprocalTable[pChunk->nBottom - pChunk->nTop];
        }
        if (!rr95_native120_drawing() && !(pList->bFlags & SCENERY_BOXES_KNOWN) && pRecord->nBoxCount) {
#if defined(_WIN64)
            rr95_scene_copy_collision(pView->pTile, (unsigned)nIndex, bResolved, pList, pRecord);
#else
            pList->bBoxCount = (BYTE)pRecord->nBoxCount;
            pList->pBoxes = pRecord->pBoxes;
            pChunk = (struct DynamicFrame *)pRecord->pSource;
            if (pChunk->dwMagic == SHAPE_DYNAMIC_FRAME) {
                pList->dwFrameFlags = pChunk->dwFlags;
                pList->pFrameData = (int *)pChunk->adwFrameData;
            }
            pList->bFlags |= SCENERY_BOXES_KNOWN;
#endif
        }
    }
#if defined(_WIN64)
    const POINT origin = {0}; const POINT *pAnchor = pRecord->pAnchor ? pRecord->pAnchor : &origin;
#endif
    pNext = pView->apNext[0];
    nX = (((pView->nWorldX + pNext->nWorldX) >> 1) + pList->anLane[nIndex] - g_nRenderCameraX) * nScale +
         VIEW_CENTER_X;
    if (pList->bFlags & SCENERY_MIRROR_X) {
#if defined(_WIN64)
        nX += pAnchor->x * nSize;
#else
        nX += pRecord->pAnchor->x * nSize;
#endif
        if (nX <= 0) return;
        aSpan[3] = -nSize;
        if (nX - nSize * CEL_SIZE(pShape->nWidth) >= VIEW_RIGHT_X) return;
    } else {
#if defined(_WIN64)
        nX -= pAnchor->x * nSize;
#else
        nX -= pRecord->pAnchor->x * nSize;
#endif
        if (VIEW_RIGHT_X <= nX) return;
        aSpan[3] = nSize;
        if (nSize * CEL_SIZE(pShape->nWidth) + nX <= 0) return;
    }
    nY = (g_nRenderCameraY - ((pView->nWorldY + pNext->nWorldY) >> 1) - pList->anHeight[nIndex]) * nScale -
#if defined(_WIN64)
         pAnchor->y * nSize + VIEW_HORIZON_Y;
#else
         pRecord->pAnchor->y * nSize + VIEW_HORIZON_Y;
#endif
    if (VIEW_BOTTOM_Y < pView->pOwner->nClipY) {
        if ((g_nViewHeight + 1) << 16 <= nY) return;
    } else if (pView->pOwner->nClipY <= nY) return;
    aSpan[1] = nX;
    aSpan[0] = nY;
    aSpan[2] = nSize;
    PushScaledSpriteNode(pShape, aSpan);
}

typedef struct TileHazard TileHazard;
#if defined(_WIN64)
STATIC_ASSERT(sizeof(TileHazard) == 0x18 && offsetof(TileHazard, pBoxes) == 0x08 && offsetof(TileHazard, nLane) == 0x10, TileHazardSize);
STATIC_ASSERT(sizeof(((struct RoadTile *)0)->aHazard) == 0x30, TileHazardPairSize);
#else
STATIC_ASSERT(sizeof(TileHazard) == 0x10, TileHazardSize);
STATIC_ASSERT(sizeof(((struct RoadTile *)0)->aHazard) == 0x20, TileHazardPairSize);
#endif

// EmitTileHazards @ 0x0044b980 -- __fastcall(ECX = tile view, EDX = type mask), stack = minimum, limit, RET 8.
// Projects the tile's hazards (aHazard, from RHZD) whose kind bit is in the mask and whose
// lane lies in [minimum, limit), then caches the collision boxes the projection
// resolved back into the hazard.
// FUNCTION: ROADRASH 0x0044b980
void __fastcall EmitTileHazards(struct TileView *pView, DWORD dwTypeMask, int nMinPos, int nMaxPos)
{
    struct RoadTile *pTile = pView->pTile;
    TileHazard *pHazard = pTile->aHazard;
    int i;
#if defined(_WIN64)
    struct SceneryList aList = {0};
#else
    struct SceneryList aList;
#endif

    for (i = 0;
#if defined(_WIN64)
    i < pTile->bHazardCount && i < 2;
#else
    i < pTile->bHazardCount;
#endif
    ++pHazard, ++i) {
        if ((dwTypeMask & (1 << pHazard->bKind)) && nMinPos <= pHazard->nLane && nMaxPos > pHazard->nLane) {
            aList.bSize = 8;
            aList.bShape = pHazard->bShape;
            aList.bFlags = pHazard->bFlags;
            aList.anLane[i] = pHazard->nLane;
            aList.anHeight[i] = pHazard->nHeight;
            ProjectScenerySprite(pView, &aList, i, 1);
            if ((aList.bFlags ^ pHazard->bFlags) & SCENERY_BOXES_KNOWN) {
                pHazard->bFlags |= SCENERY_BOXES_KNOWN;
                pHazard->bBoxCount = aList.bBoxCount;
                pHazard->pBoxes = aList.pBoxes;
            }
        }
    }
}

// GLOBAL: ROADRASH 0x00475618
int g_nAutoScaleSpriteWidth = 448;
extern int g_anRenderCameraSnapshot[10];

#include "SPRITESTATE.H"
#if defined(_WIN64)
STATIC_ASSERT(sizeof(struct SpriteState) == 0x20, SpriteStateSize);
#else
STATIC_ASSERT(sizeof(struct SpriteState) == 0x18, SpriteStateSize);
#endif

// SPRITEQUAD.H's values and prototypes. That header cannot follow CAMERAFRAME.H, whose camera macros clash
// with its externs, and ahead of it moves ProjectScenerySprite.
enum {
    SPRITE_MIRROR_X = 0x1, SPRITE_SCALE_DOUBLE = 0x10000, SPRITE_SCALE_QUADRUPLE = 0x20000,
    SPRITE_DYNAMIC_FRAME = 12345678, SPRITE_FRAME_FIXED_SIZE = 0x1, SPRITE_TUNNEL = 3,
    SPRITE_TUNNEL_BIAS = 0x01000001
};
struct RenderNode *__fastcall ReserveRenderPoolSlot(struct RenderNode *pTemplate);
void __fastcall RotateNodeQuadByAngle(struct RenderNode *pNode, int *pSpan, POINT *pAnchor, int nAngle);
void __fastcall ComputeNodeStepsByReciprocal(struct RenderNode *pNode, int *pSpan);

// EmitTrackSpriteQuad @ 0x0044ba40 -- __fastcall(ECX = tile view, EDX = sprite state), stack = scale, x, y, position, clip.
// Projection is calculated before auto-scale division; anchors passed to rotation are the already scaled offsets.
// FUNCTION: ROADRASH 0x0044ba40
void __fastcall EmitTrackSpriteQuad(struct TileView *pView, struct SpriteState *pSprite, int nScale, int nX, int nY, DWORD dwPosition, char bClip)
{
    int nSize, nFactor, nTop, nScaledWidth; const int baseScale = nScale;
    struct RenderNode *pShape = pSprite->pShape;
    DWORD dwFlags, dwDepth;
    POINT ptAnchor;
    int aSpan[4];
    struct DynamicFrame *pDescriptor;
    struct RenderNode *pNode;

#if defined(_WIN64)
    if (!pShape || !pShape->pSource) return;
#else
    if (!pShape) return;
#endif
    pDescriptor = (struct DynamicFrame *)pShape->pSource;
#if defined(_WIN64)
    if (pDescriptor->dwMagic == SPRITE_DYNAMIC_FRAME && !(pDescriptor->dwFlags & SPRITE_FRAME_FIXED_SIZE) && (unsigned)(pDescriptor->nRight - pDescriptor->nLeft) < 1024 && (unsigned)(pDescriptor->nBottom - pDescriptor->nTop) < 1024) {
#else
    if (pDescriptor->dwMagic == SPRITE_DYNAMIC_FRAME && !(pDescriptor->dwFlags & SPRITE_FRAME_FIXED_SIZE)) {
#endif
        pShape->nWidth = g_adwReciprocalTable[pDescriptor->nRight - pDescriptor->nLeft];
        pShape->nHeight = g_adwReciprocalTable[pDescriptor->nBottom - pDescriptor->nTop];
    }
    dwFlags = pSprite->dwFlags;
    if (dwFlags & SPRITE_SCALE_DOUBLE) nScale *= 2;
    if (dwFlags & SPRITE_SCALE_QUADRUPLE) nScale <<= 2;
    dwDepth = dwPosition & 255;
    ptAnchor = pSprite->ptAnchor;
    if (dwFlags & SPRITE_MIRROR_X) {
        nSize = pShape->nWidth;
        if (nSize >= 0) nSize &= 0x1ff;
        else nSize = 1 << (nSize & 31);
        ptAnchor.x = nSize - ptAnchor.x;
    }
    nX += (pView->apNext[0]->nWorldX - pView->nWorldX) * (int)dwDepth >> 8;
    nY += (pView->apNext[0]->nWorldY - pView->nWorldY) * (int)dwDepth >> 8;
    nX += pView->nWorldX;
    nY += pView->nWorldY;
    dwDepth += pView->nDepth;
    nFactor = rr95_draw_scale((int)dwDepth);
    nX = (nX - g_nRenderCameraX) * nFactor + VIEW_CENTER_X;
    nTop = (g_nRenderCameraY - nY) * nFactor + VIEW_HORIZON_Y;
    if (!nScale) {
        nSize = pShape->nWidth;
        if (nSize >= 0) nSize &= 0x1ff;
        else nSize = 1 << (nSize & 31);
#if defined(_WIN64)
        if (!nSize) return;
#endif
        nScale = ((g_nAutoScaleSpriteWidth * 0x270 >> 8) * nFactor) / nSize;
    } else nScale = (nScale >> 6) * nFactor >> 2;
    // The scaled height reuses the position argument's slot, as retail does.
    dwPosition = nScale * CEL_SIZE(pShape->nHeight);
    if (ptAnchor.y == CEL_SIZE(pShape->nHeight)) ptAnchor.y = dwPosition;
    else if (ptAnchor.y) ptAnchor.y = nScale * ptAnchor.y;
    nTop -= ptAnchor.y;
    if (pView->pOwner->nClipY <= nTop && bClip) return;
    aSpan[0] = nTop;
    aSpan[2] = nTop + dwPosition;
    nScaledWidth = nScale * CEL_SIZE(pShape->nWidth);
    if (ptAnchor.x == CEL_SIZE(pShape->nWidth)) ptAnchor.x = nScaledWidth;
    else if (ptAnchor.x) ptAnchor.x = nScale * ptAnchor.x;
    nX -= ptAnchor.x;
    nScaledWidth += nX;
    if (nScaledWidth <= 0 || nX >= VIEW_RIGHT_X) return;
    if (dwFlags & SPRITE_MIRROR_X) {
        aSpan[1] = nScaledWidth;
        aSpan[3] = nX;
    } else {
        aSpan[1] = nX;
        aSpan[3] = nScaledWidth;
    }
    pNode = ReserveRenderPoolSlot(pShape); rr95_race_detail_mark_sprite(pNode, baseScale);
    if (pView->pTile->bShape == SPRITE_TUNNEL &&
        pView->apNext[0]->pTile->bShape == SPRITE_TUNNEL) {
        pNode->dwPixc += SPRITE_TUNNEL_BIAS;
    }
    if (pSprite->nAngle) {
        RotateNodeQuadByAngle(pNode, aSpan, &ptAnchor, pSprite->nAngle);
        return;
    }
    ComputeNodeStepsByReciprocal(pNode, aSpan);
}

enum { PROJECT_CLAMP_POSITIVE = 0x40000000, PROJECT_CLAMP_NEGATIVE = -0x40000000 };

// EmitEdgeBlockQuads @ 0x0044bd40 -- __fastcall(ECX = edge block).
// Steps the block's two edges from their top points (the deep end, the next view at nDepth) toward the
// camera in 1 << shift strips, depth falling by 0x100 >> shift per strip, projecting each strip's lower
// edge and appending a mapped quad per strip; bInset insets the projected strip.
// FUNCTION: ROADRASH 0x0044bd40
void __fastcall EmitEdgeBlockQuads(struct EdgeBlock *pBlock)
{
    struct RenderNode *pTemplate = pBlock->pTemplate;
    int nStep;
    int nDepthStep;
    int nRow;
    int nDepth;
    int nShift;
    int nScale;
    int aStep[4];
    int nX;
    char bRight;
    int nSteps;
    struct RenderNode *pNode;
    int nRowStep;
    POINT aCorners[4];
    int nAccX0, nAccY0, nAccX1, nAccY1;
    int nSize;

    if (!pTemplate) return;
    nShift = pBlock->nDepth >= STRIP_LOD_FAR_DEPTH ? 1 : (pBlock->nDepth < STRIP_LOD_MID_DEPTH) + 2;
    nSteps = 1 << nShift;
    nSize = pTemplate->nHeight;
    nRow = 0;
    nRowStep = CEL_SIZE(nSize) >> nShift;
    aStep[0] = pBlock->ptEdge0Bottom.x - pBlock->ptEdge0Top.x;
    aStep[1] = pBlock->ptEdge0Bottom.y - pBlock->ptEdge0Top.y;
    aStep[2] = pBlock->ptEdge1Bottom.x - pBlock->ptEdge1Top.x;
    aStep[3] = pBlock->ptEdge1Bottom.y - pBlock->ptEdge1Top.y;
    bRight = pBlock->ptEdge1Top.x > pBlock->ptEdge0Top.x;
    pTemplate->nHeight = nSize - nShift;
    aCorners[0] = pBlock->pCorners[0];
    aCorners[1] = pBlock->pCorners[1];
    nDepth = pBlock->nDepth;
    nDepthStep = 0x100 >> nShift;
    nDepth -= nDepthStep;
    nStep = 1;
    if (nSteps >= 1) {
        nAccY1 = aStep[3];
        nAccX1 = aStep[2];
        nAccY0 = aStep[1];
        nAccX0 = aStep[0];
        do {
            if (nDepth <= NEAR_CLIP_DEPTH) break;
            if (pBlock->nLimitY <= aCorners[0].y && pBlock->nLimitY <= aCorners[1].y) break;
            if (bRight) {
                if (VIEW_RIGHT_X <= aCorners[0].x) break;
            } else if (aCorners[0].x <= 0) break;
            if (nSteps == nStep) {
                aCorners[2] = pBlock->pCorners[2];
                aCorners[3] = pBlock->pCorners[3];
            } else {
                nScale = rr95_draw_scale(nDepth);
                nX = pBlock->ptEdge0Top.x + ((nAccX0 >> nShift) - g_nRenderCameraX);
                if (nX >= 0) {
                    nX = nX * nScale + VIEW_CENTER_X;
                    if (nX >= 0) aCorners[3].x = nX;
                    else aCorners[3].x = PROJECT_CLAMP_POSITIVE;
                } else {
                    nX *= nScale;
                    if (nX < 0) aCorners[3].x = VIEW_CENTER_X + nX;
                    else aCorners[3].x = PROJECT_CLAMP_NEGATIVE;
                }
                aCorners[3].y = (g_nRenderCameraY - (nAccY0 >> nShift) - pBlock->ptEdge0Top.y) * nScale + VIEW_HORIZON_Y;
                nX = pBlock->ptEdge1Top.x + ((nAccX1 >> nShift) - g_nRenderCameraX);
                if (nX >= 0) {
                    nX = nX * nScale + VIEW_CENTER_X;
                    if (nX >= 0) aCorners[2].x = nX;
                    else aCorners[2].x = PROJECT_CLAMP_POSITIVE;
                } else {
                    nX *= nScale;
                    if (nX < 0) aCorners[2].x = VIEW_CENTER_X + nX;
                    else aCorners[2].x = PROJECT_CLAMP_NEGATIVE;
                }
                aCorners[2].y = (g_nRenderCameraY - (nAccY1 >> nShift) - pBlock->ptEdge1Top.y) * nScale + VIEW_HORIZON_Y;
                if (pBlock->bInset) {
                    aCorners[3].y -= 0xc000;
                    aCorners[2].y += 0xc000;
                    if (!pBlock->nSide) {
                        aCorners[3].x -= 0x8000;
                        aCorners[2].x -= 0x8000;
                    } else {
                        aCorners[3].x += 0x8000;
                        aCorners[2].x += 0x8000;
                    }
                }
            }
            pNode = AppendMappedQuadNode(pBlock->pTemplate, aCorners);
            pNode->pSource = GetRenderNodeSource(pNode, nRow);
            aCorners[0].x = aCorners[3].x;
            aCorners[0].y = aCorners[3].y;
            aCorners[1].x = aCorners[2].x;
            aCorners[1].y = aCorners[2].y;
            nDepth -= nDepthStep;
            nRow += nRowStep;
            nAccY1 += aStep[3];
            nAccX1 += aStep[2];
            nAccY0 += aStep[1];
            nAccX0 += aStep[0];
        } while (++nStep <= nSteps);
    }
    pBlock->pTemplate->nHeight += nShift;
}

// EmitEdgeBlockSprites @ 0x0044c0e0 -- __fastcall(ECX = edge block).
// Steps edge 0 in x and y and edge 1 in x only, from the block's deep end (its top) toward the camera, in
// 1 << shift strips; each strip's lower edge is projected (the last takes pCorners[2] and [3]) and pushed
// as a horizontal-quad node, with edge 1's projected x moved 4 pixels toward the nSide screen edge.
// FUNCTION: ROADRASH 0x0044c0e0
void __fastcall EmitEdgeBlockSprites(struct EdgeBlock *pBlock)
{
    struct RenderNode *pTemplate = pBlock->pTemplate;
    int nSize;
    int nStep;
    int nShift;
    int nDepthStep;
    int nSteps;
    int nX0, nY0, nX1;
    int nAccX0, nAccY0, nAccX1;
    int nDepth;
    int nRow;
    int nScale;
    POINT aCorners[4];
    int nStepX0, nStepY0, nStepX1;
    int nX;
    int nRowStep;
    struct RenderNode *pNode;

    if (!pTemplate) return;
    // This if chain gives retail's corner-copy registers; the (x < STRIP_LOD_MID_DEPTH) + 2 form does not.
    if (pBlock->nDepth >= STRIP_LOD_FAR_DEPTH) nShift = 1;
    else if (pBlock->nDepth >= STRIP_LOD_MID_DEPTH) nShift = 2;
    else nShift = 3;
    nSteps = 1 << nShift;
    nSize = pTemplate->nHeight;
    nRow = 0;
    nRowStep = CEL_SIZE(nSize) >> nShift;
    nStepX0 = pBlock->ptEdge0Bottom.x - (nX0 = pBlock->ptEdge0Top.x);
    nStepY0 = pBlock->ptEdge0Bottom.y - (nY0 = pBlock->ptEdge0Top.y);
    nStepX1 = pBlock->ptEdge1Bottom.x - (nX1 = pBlock->ptEdge1Top.x);
    pTemplate->nHeight = nSize - nShift;
    aCorners[0] = pBlock->pCorners[0];
    aCorners[1] = pBlock->pCorners[1];
    nDepth = pBlock->nDepth;
    nDepthStep = 0x100 >> nShift;
    nDepth -= nDepthStep;
    nStep = 1;
    if (nSteps >= 1) {
        nAccX1 = nStepX1;
        nAccY0 = nStepY0;
        nAccX0 = nStepX0;
        do {
            if (VIEW_BOTTOM_Y <= aCorners[0].y) break;
            if (pBlock->nSide == 1) {
                if (VIEW_RIGHT_X <= aCorners[0].x) break;
            } else if (aCorners[0].x <= 0) break;
            if (nDepth <= NEAR_CLIP_DEPTH) break;
            if (nSteps == nStep) {
                aCorners[2] = pBlock->pCorners[2];
                aCorners[3] = pBlock->pCorners[3];
            } else {
                nScale = rr95_draw_scale(nDepth);
                nX = nX0 + ((nAccX0 >> nShift) - g_nRenderCameraX);
                if (nX >= 0) {
                    nX = nX * nScale + VIEW_CENTER_X;
                    if (nX >= 0) aCorners[3].x = nX;
                    else aCorners[3].x = PROJECT_CLAMP_POSITIVE;
                } else {
                    nX *= nScale;
                    if (nX < 0) aCorners[3].x = VIEW_CENTER_X + nX;
                    else aCorners[3].x = PROJECT_CLAMP_NEGATIVE;
                }
                aCorners[3].y = ((g_nRenderCameraY - (nAccY0 >> nShift) - nY0) * nScale + VIEW_HORIZON_Y) & VIEW_GRID_MASK;
                nX = nX1 + ((nAccX1 >> nShift) - g_nRenderCameraX);
                if (nX >= 0) {
                    nX = nX * nScale + VIEW_CENTER_X;
                    if (nX >= 0) aCorners[2].x = nX;
                    else aCorners[2].x = PROJECT_CLAMP_POSITIVE;
                } else {
                    nX *= nScale;
                    if (nX < 0) aCorners[2].x = VIEW_CENTER_X + nX;
                    else aCorners[2].x = PROJECT_CLAMP_NEGATIVE;
                }
                if (!pBlock->nSide) aCorners[2].x -= 0x40000;
                else aCorners[2].x += 0x40000;
            }
            pNode = PushHorizontalQuadNode(pBlock->pTemplate, aCorners);
            pNode->pSource = GetRenderNodeSource(pNode, nRow);
            aCorners[0].x = aCorners[3].x;
            aCorners[0].y = aCorners[3].y;
            aCorners[1].x = aCorners[2].x;
            nDepth -= nDepthStep;
            nRow += nRowStep;
            nAccX1 += nStepX1;
            nAccY0 += nStepY0;
            nAccX0 += nStepX0;
        } while (++nStep <= nSteps);
    }
    pBlock->pTemplate->nHeight += nShift;
}
