#include "../compat/race_detail_bridge.h"
#include "../compat/race_resolution_bridge.h"
#include "../compat/distance_haze_bridge.h"
#include <windows.h>
#include "RENDERREC.H"
#include "DYNFRAME.H"


// SetQuadSourceRect @ 0x0040fe50 -- __fastcall(ECX = node, DL = x flag), stack = y flag.
// FUNCTION: ROADRASH 0x0040fe50
void __fastcall SetQuadSourceRect(struct QuadQueueNode *pNode, int bX, int bY)
{
    pNode->bFlipX = (BYTE)bX;
    pNode->bFlipY = (BYTE)bY;
    pNode->nSrcLeft = ((struct DynamicFrame *)pNode->pTexture)->nLeft;
    pNode->nSrcTop = ((struct DynamicFrame *)pNode->pTexture)->nTop;
    pNode->nSrcRight = ((struct DynamicFrame *)pNode->pTexture)->nRight;
    pNode->nSrcBottom = ((struct DynamicFrame *)pNode->pTexture)->nBottom;
}

// SetQuadFullRect @ 0x0040fe80 -- __fastcall(ECX = node, DL = x flag), stack = y flag.
// FUNCTION: ROADRASH 0x0040fe80
void __fastcall SetQuadFullRect(struct QuadQueueNode *pNode, int bX, int bY)
{
    pNode->bFlipX = (BYTE)bX;
    pNode->bFlipY = (BYTE)bY;
    pNode->nSrcLeft = 0;
    pNode->nSrcTop = 0;
    pNode->nSrcRight = ((struct DynamicFrame *)pNode->pTexture)->nWidth;
    pNode->nSrcBottom = ((struct DynamicFrame *)pNode->pTexture)->nHeight;
}

// ValidateDataChunk @ 0x0040feb0 -- __fastcall(ECX = nonnull chunk), EAX = chunk or null.
// FUNCTION: ROADRASH 0x0040feb0
DWORD *__fastcall ValidateDataChunk(DWORD *pChunk)
{
    return *pChunk == 0xbc614e ? pChunk : 0;
}

// InterpolateXPosition @ 0x0040fec0 -- __fastcall(ECX = node, EDX = column), stack = row, RET 4.
// Screen x of a cel corner from the node's 16.16 origin and its per-column and per-row steps.
// FUNCTION: ROADRASH 0x0040fec0
int __fastcall InterpolateXPosition(struct RenderNode *pNode, int nColumn, int nRow)
{
    return ((pNode->nHddx >> 4) * (nRow - 1) + (pNode->nHdx >> 4)) * nColumn + pNode->nVdx * (nRow - 1) + pNode->nX;
}

// InterpolateYPosition @ 0x0040fef0 -- __fastcall(ECX = node, EDX = column), stack = row, RET 4.
// Screen y of a cel corner from the node's 16.16 origin and its per-column and per-row steps.
// FUNCTION: ROADRASH 0x0040fef0
int __fastcall InterpolateYPosition(struct RenderNode *pNode, int nColumn, int nRow)
{
    return ((pNode->nHddy >> 4) * (nRow - 1) + (pNode->nHdy >> 4)) * nColumn + pNode->nVdy * (nRow - 1) + pNode->nY;
}

// CalculateBaseX @ 0x0040ff20 -- __fastcall(ECX = node, EDX = row), x in EAX.
// FUNCTION: ROADRASH 0x0040ff20
int __fastcall CalculateBaseX(struct RenderNode *pNode, int nRow)
{
    return pNode->nVdx * (nRow - 1) + pNode->nX;
}

// CalculateBaseY @ 0x0040ff30 -- __fastcall(ECX = node, EDX = row), y in EAX.
// FUNCTION: ROADRASH 0x0040ff30
int __fastcall CalculateBaseY(struct RenderNode *pNode, int nRow)
{
    return pNode->nVdy * (nRow - 1) + pNode->nY;
}




// The racer count/pointers are defined in RACESETUPSTATE.C. Retail's block
// before RENDERLIST's pooled biker paths holds the race-loop DWORD and the
// biker-sheet sentinel word and pointer. RunGameLoop @ 0x004163d0 writes the
// flag at 0x004163dc and 0x00416673.
// GLOBAL: ROADRASH 0x00466680
DWORD g_dwRaceLoopActive = 0;
// GLOBAL: ROADRASH 0x00466684
DWORD g_dwBikerSheetSentinel = 0x4269;
// GLOBAL: ROADRASH 0x00466688
DWORD *g_pBikerSheetSentinel = &g_dwBikerSheetSentinel;

// Scene render-list assembly and the biker sheet, 0x0040ff40..0x00410210.
#include "TEXTURE.H"
#include "RENDERPOOL.H"

extern struct QuadQueueNode *g_pSceneRenderListHead;

void __fastcall CopyRenderNodeData(struct QuadQueueNode *pNode, struct RenderNode *pEntry); // 0x0040ffc0

extern DWORD g_dwRenderNodeCoordShift;
extern DWORD g_dwRenderNodeCoordSnapMask;

void __fastcall LinkRenderNode(struct RenderNode *pEntry, struct QuadQueueNode *pNode); // 0x00410080

// The pool entry and its embedded rasterizer node.
#include <stddef.h>
#if defined(_WIN64)
STATIC_ASSERT(sizeof(struct RenderNode) == 0xc8 && offsetof(struct RenderNode, dwPaletteCount) == 4, SceneRenderNodeSize);
STATIC_ASSERT(sizeof(struct QuadQueueNode) == 0x48, SceneQuadQueueNodeSize);
STATIC_ASSERT(offsetof(struct RenderNode, queue) == 0x80, SceneEmbeddedQueueOffset);
STATIC_ASSERT(offsetof(struct RenderNode, aCorners) == 0x54, SceneSourceCornersOffset);
STATIC_ASSERT(offsetof(struct QuadQueueNode, aPoints) == 0x20, SceneQueuePointsOffset);
#else
STATIC_ASSERT(sizeof(struct RenderNode) == 0xa8, SceneRenderNodeSize);
STATIC_ASSERT(sizeof(struct QuadQueueNode) == 0x40, SceneQuadQueueNodeSize);
STATIC_ASSERT(offsetof(struct RenderNode, queue) == 0x68, SceneEmbeddedQueueOffset);
STATIC_ASSERT(offsetof(struct RenderNode, aCorners) == 0x44, SceneSourceCornersOffset);
STATIC_ASSERT(offsetof(struct QuadQueueNode, aPoints) == 0x18, SceneQueuePointsOffset);
#endif

#include "SESSIONROSTER.H"

// Native count/pointer storage lives in RACESETUPSTATE.C. Retain this
// declaration position for LinkRenderNode @ 0x00410080's code generation.
extern int g_nMaxRacerCount;
extern BYTE g_abFlatColorTextureChunk[48];
extern struct DynamicFrame *g_pBikerSpriteFrameSheet;


#include "POOLEDALLOC.H"

enum {
    BIKER_SHEET_FLAGS = 0x2002
};

extern BYTE g_bHiRes;                    // 0x00475380, GAMEFREE.C
extern BYTE g_bPreferVxdAllocation;      // 0x004753cc, GAMEFREE.C

struct DynamicFrame *__fastcall LoadSpriteSheetMip(const char *pszPath, BYTE bPreferVxd, struct PooledAlloc *pRecord); // 0x00432f90
int LoadBikerFrameTables(void);                                            // 0x00443610
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension); // 0x00443380

extern struct PooledAlloc g_aBikerSheetAlloc;

void ReleaseBikerFrameTables(void);                // 0x004437a0
void __fastcall FreeBikerSheetBuffer(struct PooledAlloc *pRecord); // 0x00433090

// BuildSceneRenderList @ 0x0040ff40 -- __fastcall(ECX = first pool entry).
// FlushRenderPool is the sole caller. The first entry is required, and dwPlut
// terminates only when equal to the sentinel, not merely containing its bit.
// Re-read globals around linked-list writes to preserve possible aliasing.
// The rasterizer cursor walks the QuadQueueNode embedded at RenderNode +0x68, not another RenderNode.
// The split initial test and loop break reproduce the retail tail tests; a
// combined while condition causes VC4 to share a different branch sequence.
// FUNCTION: ROADRASH 0x0040ff40
DWORD __fastcall BuildSceneRenderList(struct RenderNode *pFirst)
{
    struct RenderNode *pEntry = pFirst;
    g_pSceneRenderListHead = &pFirst->queue;
    g_pQuadQueueNextNode = g_pSceneRenderListHead;
    CopyRenderNodeData(g_pQuadQueueNextNode, pEntry);

#if defined(_WIN64)
    if (!(pEntry->dwFlags & RENDER_LIST_END)) {
#else
    if (pEntry->dwPlut != RENDER_LIST_END) {
#endif
        pEntry = pEntry->pNext;
        while (pEntry) {
            g_pQuadQueueNextNode->pNext = &pEntry->queue;
            g_pQuadQueueNextNode = g_pQuadQueueNextNode->pNext;
            CopyRenderNodeData(g_pQuadQueueNextNode, pEntry);
#if defined(_WIN64)
            if (pEntry->dwFlags & RENDER_LIST_END) {
#else
            if (pEntry->dwPlut == RENDER_LIST_END) {
#endif
                break;
            }
            pEntry = pEntry->pNext;
        }
    }

    g_pQuadQueueNextNode->pNext = 0;
    g_pQuadQueueNextNode = g_pSceneRenderListHead;
    RasterizeQuadQueue(); rr95_distance_haze_end();
    return 1;
}

// CopyRenderNodeData @ 0x0040ffc0 -- __fastcall(ECX = node, EDX = entry).
// BuildSceneRenderList is the sole caller. Signed coordinate shifts and separate
// global reads preserve the retail SAR/mask sequence and possible aliasing.
// LinkRenderNode receives the two pointers in the opposite argument order.
// FUNCTION: ROADRASH 0x0040ffc0
void __fastcall CopyRenderNodeData(struct QuadQueueNode *pNode, struct RenderNode *pEntry)
{
    DWORD coordMask = (pEntry->dwFlags & RR95_VEHICLE_ART_NODE) ? 0xffffffffu : g_dwRenderNodeCoordSnapMask; if (rr95_race_scale8 != RR_RACE_SCALE_ONE) rr95_race_project(pNode->aPoints, pEntry->aCorners); else { pNode->aPoints[0] = (pEntry->aCorners[0] >> g_dwRenderNodeCoordShift) & coordMask;
    pNode->aPoints[1] = (pEntry->aCorners[1] >> g_dwRenderNodeCoordShift) & coordMask;
    pNode->aPoints[2] = (pEntry->aCorners[2] >> g_dwRenderNodeCoordShift) & coordMask;
    pNode->aPoints[3] = (pEntry->aCorners[3] >> g_dwRenderNodeCoordShift) & coordMask;
    pNode->aPoints[4] = (pEntry->aCorners[4] >> g_dwRenderNodeCoordShift) & coordMask;
    pNode->aPoints[5] = (pEntry->aCorners[5] >> g_dwRenderNodeCoordShift) & coordMask;
    pNode->aPoints[6] = (pEntry->aCorners[6] >> g_dwRenderNodeCoordShift) & coordMask;
    pNode->aPoints[7] = (pEntry->aCorners[7] >> g_dwRenderNodeCoordShift) & coordMask;
    } LinkRenderNode(pEntry, pNode);
}

// LinkRenderNode @ 0x00410080 -- __fastcall(ECX = source entry, EDX = embedded node).
// Sprite-sheet sentinel entries use index bounds; ordinary chunks require the magic.
// FUNCTION: ROADRASH 0x00410080
void __fastcall LinkRenderNode(struct RenderNode *pEntry, struct QuadQueueNode *pNode)
{
    if (!pEntry) {
        pNode->pTexture = 0;
        return;
    }
    pNode->pTexture = pEntry->pSource;
    if (pNode->pTexture) {
        if (pEntry->pSource == g_pBikerSheetSentinel) {
            int nSprite = pEntry->dwRemapIndex;
#if defined(_WIN64)
            int nFrame = pEntry->dwFrameIndex;
#else
            int nFrame = pEntry->dwFrameOrResource;
#endif
            if (nSprite >= 0 && nFrame >= 0 &&
                ((nSprite != 0xde && nSprite != 0xdf) || nFrame < 45) &&
                ((nSprite >= g_nMaxRacerCount - 1 && nSprite != 0xe0) || nFrame < 326)) {
                pNode->pTexture = g_pBikerSpriteFrameSheet;
                pNode->bIndex = (BYTE)nSprite;
                pNode->nFrame = nFrame;
                SetQuadFullRect(pNode, pEntry->bFlipX, pEntry->bFlipY);
                return;
            }
            pNode->pTexture = 0;
            return;
        }
        pNode->pTexture = ValidateDataChunk(pNode->pTexture);
        if (pNode->pTexture) {
            SetQuadSourceRect(pNode, pEntry->bFlipX, pEntry->bFlipY);
            return;
        }
        if (pEntry->bFlatColor) {
            pNode->pTexture = (DWORD *)g_abFlatColorTextureChunk;
            pNode->bIndex = pEntry->bColor;
            return;
        }
        pNode->pTexture = 0;
    }
}

// LoadBikerSpriteData @ 0x00410160 -- no arguments; EAX = 0, or -1 on failure.
// Loads Data/Bikers/Template.MIP into the biker sprite sheet, then the four
// frame tables (freeing the sheet if they fail), and sets the resolution's
// coordinate shift and mask.
// FUNCTION: ROADRASH 0x00410160
int LoadBikerSpriteData(void)
{
    char *pszPath;

    pszPath = BuildAssetPath("Data/Bikers/", "Template", ".MIP");
    if (pszPath) {
        g_pBikerSpriteFrameSheet = LoadSpriteSheetMip(pszPath, g_bPreferVxdAllocation, &g_aBikerSheetAlloc);
        if (g_pBikerSpriteFrameSheet) {
            g_pBikerSpriteFrameSheet->dwFlags = BIKER_SHEET_FLAGS;
            g_pBikerSpriteFrameSheet->nFrameCount = 1;
            if (LoadBikerFrameTables()) {
                if (g_bHiRes) {
                    g_dwRenderNodeCoordShift = 15;
                    g_dwRenderNodeCoordSnapMask = 0xfffffffe;
                } else {
                    g_dwRenderNodeCoordShift = 16;
                    g_dwRenderNodeCoordSnapMask = 0xffffffff;
                }
                *(int *)(g_abFlatColorTextureChunk + 0xc) = 16;
                *(int *)g_abFlatColorTextureChunk = 16;
                return 0;
            }
            FreeBikerSheetBuffer(&g_aBikerSheetAlloc);
        }
    }
    return -1;
}

// ReleaseBikerSpriteData @ 0x00410210 -- no arguments, returns 0 in EAX.
// ShutdownGlobalAssets tail-jumps here: frame tables first, then the sheet.
// FUNCTION: ROADRASH 0x00410210
int ReleaseBikerSpriteData(void)
{
    ReleaseBikerFrameTables();
    FreeBikerSheetBuffer(&g_aBikerSheetAlloc);
    return 0;
}

// The x-intercept helper retained by EA's anniversary build and discarded by retail's link.
// FUN_00422c70 @ 0x00422c70 (anniversary) -- __fastcall(ECX = X1, EDX = Y1), X2/Y2 on stack, RET 8.
// The slope division is integer BEFORE conversion to double. A zero slope leads to an
// Inf/NaN-to-int conversion whose result differs between VC4 and the modern compiler;
// do not add a guard that the binary lacks. See tools/filecheck/intercept/README.md.
int __fastcall FUN_00422c70(int nX1, int nY1, int nX2, int nY2)
{
    if (nX2 == nX1) return nX1;
    return (int)((double)nX1 - (double)nY1 / ((nY2 - nY1) / (nX2 - nX1)));
}
