#if defined(_WIN64)
#include "../compat/texture_image_native.h"
#endif
#include "../compat/distance_haze_bridge.h"
#include "../compat/race_resolution_bridge.h"
#include "../compat/widescreen_bridge.h"
// DISPCEL.C -- the cel layer: the reciprocal table, render templates and viewport, node setup and the render
// pool's emitters.
#include <windows.h>
#include <string.h>
#include "RENDERREC.H"
#include "POOLNODE.H"
#include "RENDERPOOL.H"

// Defined first on purpose: the initialized globals keep retail's .data order.
extern BYTE g_bHiRes;

// The viewport defaults stay together in VIEWWIDTH.C. Keep their declarations
// here so moving the data does not change cl 10's function register allocation.
extern int g_nViewportBaseWidth;
extern int g_nViewHeight;
extern BYTE g_bRenderPoolReady;
extern struct RenderNode *g_pRenderPoolBase;

extern DWORD g_adwReciprocalTable[1024];
extern struct RenderNode *g_pFlatColorTemplate;
extern struct RenderNode *g_pDefaultRenderTemplate;
// The pool's count, last slot and cursor, defined after the functions. Declared here: with the pool
// functions, FillNodeRectFromSpan, SetQuadCornerRect and MapNodeToHorizontalQuad move.
extern int g_nRenderPoolCount;
extern struct RenderNode *g_pRenderPoolTailSlot;
extern struct RenderNode *g_pRenderPoolFirstEmptySlot;

// BuildReciprocalDivideTable @ 0x0044fb10 -- no arguments, declared __cdecl.
// InitializeRenderResources is the sole caller. Writes entries 1..1023, leaving
// entry 0 untouched. Signed locals preserve the retail SAR/IDIV/JL sequence.
// Powers of two encode log2 with bit 31; other entries encode quotient + divisor.
// FUNCTION: ROADRASH 0x0044fb10
void BuildReciprocalDivideTable(void)
{
    DWORD *pEntry = g_adwReciprocalTable;
    int nDivisor = 1;

    do {
        ++pEntry;
        if ((-nDivisor & nDivisor) == nDivisor) {
            int nValue = nDivisor >> 1;
            unsigned int nShift = 0;

            while (nValue != 0) {
                nValue >>= 1;
                ++nShift;
            }
            *pEntry = nShift | 0x80000000;
        } else {
            *pEntry = ((0x400000 / nDivisor) << 9) | nDivisor;
        }
        ++nDivisor;
    } while (nDivisor < 0x400);
}

// EncodeRenderDimensions @ 0x0044fb60 -- __fastcall(ECX = render record).
// Negative dimensions encode a five-bit power-of-two shift.
// FUNCTION: ROADRASH 0x0044fb60
void __fastcall EncodeRenderDimensions(struct RenderNode *pRecord)
{
    if (pRecord) {
        DWORD nWidth = pRecord->nWidth;
        DWORD nHeight;
        DWORD nIndex;
        if ((int)nWidth >= 0) {
            nWidth &= 0x1ff;
        } else {
            nWidth = 1 << ((BYTE)nWidth & 31);
        }
        pRecord->nWidth = g_adwReciprocalTable[nWidth];
        nHeight = pRecord->nHeight;
        if ((int)nHeight >= 0) {
            nIndex = nHeight & 0x1ff;
        } else {
            nIndex = 1 << ((BYTE)nHeight & 31);
        }
        pRecord->nHeight = g_adwReciprocalTable[nIndex];
    }
}

// With these parameters unnamed, or the enum as a macro, FillNodeRectFromSpan and
// other functions below move off retail's registers.
void __fastcall ConfigureScaledViewport(int nWidth, int nHeight); // 0x0044fcb0
struct RenderNode *CreateRenderTemplate(void); // 0x0044fc10
char __fastcall AllocateRenderPool(int nCount); // 0x00450370, AL = success
void __fastcall PoolFree(void *pAllocation); // 0x00414980

enum { RENDER_POOL_ENTRIES = 250 };

// InitializeRenderResources @ 0x0044fbc0 -- no arguments, declared __cdecl.
// SetupRaceEnvironment is the sole caller. The two templates are allocated on
// every call; only the render pool/table are guarded. Preserve their order:
// first initialization reads zero table entries before the table is built.
// FUNCTION: ROADRASH 0x0044fbc0
void InitializeRenderResources(void)
{
    ConfigureScaledViewport(g_nViewportBaseWidth, g_nViewHeight);
    g_pFlatColorTemplate = CreateRenderTemplate();
    g_pDefaultRenderTemplate = CreateRenderTemplate();

    if (!g_bRenderPoolReady) {
        AllocateRenderPool(RENDER_POOL_ENTRIES);
        BuildReciprocalDivideTable();
        g_bRenderPoolReady = 1;
    }
}

// With its parameter unnamed, FillNodeRectFromSpan, ComputeNodeStepsByReciprocal and MapFlatNodeToQuad move.
DWORD *__fastcall PoolAlloc(unsigned int nBytes); // 0x00414910, ECX = size

// CreateRenderTemplate @ 0x0044fc10 -- no arguments, EAX = allocated template.
// Called twice by InitializeRenderResources. The template's pSource points at the three dwords allocated after
// its node. Preserve the two scale reads from table element 2 and right-to-left paired zero stores.
// FUNCTION: ROADRASH 0x0044fc10
struct RenderNode *CreateRenderTemplate(void)
{
    struct RenderNode *pTemplate = (struct RenderNode *)PoolAlloc(sizeof(struct RenderNode) + 3 * sizeof(DWORD));

    if (pTemplate) {
        pTemplate->dwFlags = 0x7f660120;
        pTemplate->pNext = 0;
        pTemplate->pSource = (DWORD *)(pTemplate + 1);
#if defined(_WIN64)
        pTemplate->pPalette = 0; pTemplate->dwPaletteCount = 0;
#else
        pTemplate->dwPlut = 0;
#endif
        pTemplate->nWidth = g_adwReciprocalTable[2];
        pTemplate->nHeight = g_adwReciprocalTable[2];
        pTemplate->nX = pTemplate->nY = 0;
        pTemplate->nHdx = pTemplate->nHdy = 0;
        pTemplate->nVdx = pTemplate->nVdy = 0;
        pTemplate->nHddx = pTemplate->nHddy = 0;
    }

    return pTemplate;
}

// ShutdownRenderResources @ 0x0044fc70 -- no arguments, declared __cdecl.
// ShutdownRaceState is the sole caller. The pool free is guarded, while both
// template frees are unconditional. The original clears only the flag, not
// any pointers, and tail-calls PoolFree for the flat-color template.
// FUNCTION: ROADRASH 0x0044fc70
void ShutdownRenderResources(void)
{
    if (g_bRenderPoolReady) {
        if (g_pRenderPoolBase) {
            PoolFree(g_pRenderPoolBase);
        }
        g_bRenderPoolReady = 0;
    }

    PoolFree(g_pDefaultRenderTemplate);
    PoolFree(g_pFlatColorTemplate);
}

// With its parameters unnamed, SetQuadCornerRect and three other functions move.
void __fastcall SetRenderDimensions(DWORD dwX, DWORD dwY, DWORD dwWidth, DWORD dwHeight);

// ConfigureScaledViewport @ 0x0044fcb0 -- __fastcall(ECX = base width,
// EDX = base height). Called by InitializeRenderResources and LoadRace.
// x86 SHL masks the count in hardware. An explicit & 0x1f makes MSVC 4.0
// emit an extra AND and register move absent from the retail code.
// FUNCTION: ROADRASH 0x0044fcb0
void __fastcall ConfigureScaledViewport(int nWidth, int nHeight)
{
    SetRenderDimensions(0, 0, rr95_wide_raster_width(nWidth << g_bHiRes), rr95_race_px(nHeight << g_bHiRes));
}

struct RenderNode *__fastcall ReserveRenderPoolSlot(struct RenderNode *pTemplate);
void __fastcall MapFlatNodeToRect(struct RenderNode *pSprite, int *pRect);
void __fastcall MapFlatNodeToQuad(struct RenderNode *pSprite, POINT *pCorner);

// EmitFlatColorRect @ 0x0044fcd0 -- __fastcall(ECX = rectangle, DL = palette index).
// FUNCTION: ROADRASH 0x0044fcd0
struct RenderNode *__fastcall EmitFlatColorRect(int *pRect, BYTE bColor)
{
    struct RenderNode *pNode = ReserveRenderPoolSlot(g_pFlatColorTemplate);
    MapFlatNodeToRect(pNode, pRect);
    pNode->bFlatColor = 1;
    pNode->bColor = bColor;
    return pNode;
}

// EmitFlatColorQuad @ 0x0044fd00 -- __fastcall(ECX = four corners, DL = palette index).
// FUNCTION: ROADRASH 0x0044fd00
struct RenderNode *__fastcall EmitFlatColorQuad(POINT *pCorners, BYTE bColor)
{
    struct RenderNode *pNode = ReserveRenderPoolSlot(g_pFlatColorTemplate);
    MapFlatNodeToQuad(pNode, pCorners);
    pNode->bFlatColor = 1;
    pNode->bColor = bColor;
    return pNode;
}

// FillNodeRectFromSpan @ 0x0044fd30 -- __fastcall(ECX = optional node, EDX = top/left/bottom/right span).
// Swapping the vertical endpoints is temporary; the caller's span is restored before return.
// FUNCTION: ROADRASH 0x0044fd30
void __fastcall FillNodeRectFromSpan(struct RenderNode *pSprite, int *pSpan)
{
    struct RenderNode *pNode = pSprite;
    BYTE bReverse;

    if (!pNode) return;
    pNode->nX = pSpan[1];
    pNode->nY = pSpan[0];
    pNode->nHdy = 0;
    pNode->nVdx = 0;
    pNode->nHddx = 0;
    pNode->nHddy = 0;
    pNode->nHdx = ((pSpan[3] - pSpan[1]) * 16) >> (pNode->nWidth & 31);
    pNode->nVdy = (pSpan[2] - pSpan[0]) >> (pNode->nHeight & 31);
    bReverse = pSpan[2] < pSpan[0];
    pNode->bFlipY = bReverse;
    if (bReverse) {
        int nTemp = pSpan[0];
        pSpan[0] = pSpan[2];
        pSpan[2] = nTemp;
    }
    pNode->aCorners[0] = pNode->nX;
    pNode->aCorners[1] = pNode->nY;
    pNode->aCorners[2] = pSpan[3] - pSpan[1] + pNode->aCorners[0];
    pNode->aCorners[3] = pNode->aCorners[1];
    pNode->aCorners[4] = pNode->aCorners[2];
    pNode->aCorners[5] = pSpan[2] - pSpan[0] + pNode->aCorners[3];
    pNode->aCorners[6] = pNode->aCorners[0];
    pNode->aCorners[7] = pNode->aCorners[5];
    if (bReverse) {
        int nTemp = pSpan[0];
        pSpan[0] = pSpan[2];
        pSpan[2] = nTemp;
    }
    pNode->bFlipX = pSpan[3] < pSpan[1];
}

// SetQuadHorizontalExtent @ 0x0044fe00 -- __fastcall(ECX = optional node, EDX = span).
// The source is re-read after the destination store, preserving overlapping inputs.
// FUNCTION: ROADRASH 0x0044fe00
void __fastcall SetQuadHorizontalExtent(struct RenderNode *pSprite, int *pSpan)
{
    struct RenderNode *pNode = pSprite;

    if (!pNode) return;
    pNode->aCorners[0] = pSpan[1];
    pNode->aCorners[2] = pNode->aCorners[0] - pSpan[1] + pSpan[3];
    pNode->aCorners[4] = pNode->aCorners[2];
    pNode->aCorners[6] = pNode->aCorners[0];
}

// ComputeNodeStepsByReciprocal @ 0x0044fe30 -- __fastcall(ECX = optional node, EDX = span).
// The encoded dimensions carry either an exponent or a reciprocal; two exponents use the separate shift path.
// FUNCTION: ROADRASH 0x0044fe30
void __fastcall ComputeNodeStepsByReciprocal(struct RenderNode *pSprite, int *pSpan)
{
    struct RenderNode *pNode = pSprite;
    int nReciprocal;
    BYTE bReverse;

    if (!pNode) return;
    if ((DWORD)pNode->nWidth & (DWORD)pNode->nHeight & 0x80000000) {
        FillNodeRectFromSpan(pSprite, pSpan);
        return;
    }
    pNode->nX = pSpan[1];
    pNode->nY = pSpan[0];
    pNode->nHdy = 0;
    pNode->nVdx = 0;
    pNode->nHddx = 0;
    pNode->nHddy = 0;
    if (pNode->nWidth >= 0) nReciprocal = pNode->nWidth >> 15;
    else nReciprocal = 0x10000 >> (pNode->nWidth & 31);
    pNode->nHdx = ((pSpan[3] - pSpan[1]) >> 8) * nReciprocal >> 4;
    if (pNode->nHeight >= 0) nReciprocal = pNode->nHeight >> 15;
    else nReciprocal = 0x10000 >> (pNode->nHeight & 31);
    pNode->nVdy = ((pSpan[2] - pSpan[0]) >> 8) * nReciprocal >> 8;
    bReverse = pSpan[2] < pSpan[0];
    pNode->bFlipY = bReverse;
    if (bReverse) {
        int nTemp = pSpan[0];
        pSpan[0] = pSpan[2];
        pSpan[2] = nTemp;
    }
    pNode->aCorners[0] = pNode->nX;
    pNode->aCorners[1] = pNode->nY;
    pNode->aCorners[2] = pSpan[3] - pSpan[1] + pNode->aCorners[0];
    pNode->aCorners[3] = pNode->aCorners[1];
    pNode->aCorners[4] = pNode->aCorners[2];
    pNode->aCorners[5] = pSpan[2] - pSpan[0] + pNode->aCorners[3];
    pNode->aCorners[6] = pNode->aCorners[0];
    pNode->aCorners[7] = pNode->aCorners[5];
    if (bReverse) {
        int nTemp = pSpan[0];
        pSpan[0] = pSpan[2];
        pSpan[2] = nTemp;
    }
    pNode->bFlipX = pSpan[3] < pSpan[1];
}

// SetQuadCornerRect @ 0x0044ff50 -- __fastcall(ECX = optional node, EDX = top/left/bottom/right span).
// Spans the node's quad over the span with the vertical endpoints ordered, then restores the caller's span;
// bFlipY and bFlipX flag a reversed vertical and horizontal span.
// FUNCTION: ROADRASH 0x0044ff50
void __fastcall SetQuadCornerRect(struct RenderNode *pSprite, int *pSpan)
{
    struct RenderNode *pNode = pSprite;
    int nTemp;
    BYTE bReverse;

    if (!pNode) return;
    bReverse = pSpan[2] < pSpan[0];
    pNode->bFlipY = bReverse;
    if (bReverse) {
        nTemp = pSpan[0];
        pSpan[0] = pSpan[2];
        pSpan[2] = nTemp;
    }
    pNode->aCorners[1] = pNode->aCorners[3] = pSpan[0];
    pNode->aCorners[5] = pNode->aCorners[7] = pSpan[2];
    pNode->aCorners[0] = pNode->aCorners[6] = pSpan[1];
    pNode->aCorners[2] = pNode->aCorners[4] = pSpan[3];
    if (bReverse) {
        nTemp = pSpan[0];
        pSpan[0] = pSpan[2];
        pSpan[2] = nTemp;
    }
    pNode->bFlipX = pSpan[3] < pSpan[1];
}

// PlaceNodeAtNativeScale @ 0x0044ffc0 -- __fastcall(ECX = sprite node or null, EDX = x), stack = y, RET 4.
// Places the node at (x, y) in 16.16 at unit scale and spans its quad by the cel size;
// a negative size field holds a power-of-two exponent instead of a size.
// FUNCTION: ROADRASH 0x0044ffc0
void __fastcall PlaceNodeAtNativeScale(struct RenderNode *pSprite, int nX, int nY)
{
    int nWidth;
    int nHeight;
    struct RenderNode *pNode = pSprite;

    if (!pNode) return;
    if (pNode->nWidth >= 0) {
        nWidth = pNode->nWidth & 0x1ff;
    } else {
        nWidth = 1 << (pNode->nWidth & 0x1f);
    }
    if (pNode->nHeight >= 0) {
        nHeight = pNode->nHeight & 0x1ff;
    } else {
        nHeight = 1 << (pNode->nHeight & 0x1f);
    }
    pNode->nX = nX << 16;
    pNode->nY = nY << 16;
    pNode->nHdy = 0;
    pNode->nVdx = 0;
    pNode->nHddx = 0;
    pNode->nHddy = 0;
    pNode->nHdx = 0x100000;
    pNode->nVdy = 0x10000;
    pNode->aCorners[0] = pNode->nX;
    pNode->aCorners[1] = pNode->nY;
    pNode->aCorners[2] = (nWidth << 16) + pNode->aCorners[0];
    pNode->aCorners[3] = pNode->aCorners[1];
    pNode->aCorners[4] = pNode->aCorners[2];
    pNode->aCorners[5] = (nHeight << 16) + pNode->aCorners[3];
    pNode->aCorners[6] = pNode->aCorners[0];
    pNode->aCorners[7] = pNode->aCorners[5];
}

// GetRenderNodeSource @ 0x00450070 -- __fastcall(ECX = optional render node, EDX = unused), its pSource in EAX.
// Returns the node's pSource, or zero for a null node.
// FUNCTION: ROADRASH 0x00450070
DWORD *__fastcall GetRenderNodeSource(struct RenderNode *pNode, int nUnused)
{
    if (!pNode) return 0;
    return pNode->pSource;
}

// MapNodeToVerticalQuad @ 0x00450080 -- __fastcall(ECX = optional node, EDX = four corners).
// Copies the corners into the node's quad, reusing the top corners' x for the bottom pair,
// and derives its 16.16 steps, scaled down by the nWidth/nHeight size exponents.
// FUNCTION: ROADRASH 0x00450080
void __fastcall MapNodeToVerticalQuad(struct RenderNode *pSprite, POINT *pCorner)
{
    struct RenderNode *pNode = pSprite;
    int nShiftX;
    int nShiftY;
    int nX;
    int nY;
    int nDeltaY;

    if (!pNode) return;
    nShiftX = pNode->nWidth & 0x1f;
    nShiftY = pNode->nHeight & 0x1f;
    nX = pCorner[0].x;
    nY = pCorner[0].y;
    pNode->nX = nX;
    pNode->nY = nY;
    nDeltaY = nY - pCorner[1].y;
    pNode->nHdx = ((pCorner[1].x - nX) << 4) >> nShiftX;
    pNode->nHdy = -(nDeltaY << 4) >> nShiftX;
    pNode->nVdx = 0;
    pNode->nVdy = (pCorner[3].y - nY) >> nShiftY;
    nDeltaY += pCorner[2].y - pCorner[3].y;
    nShiftX += nShiftY;
    pNode->nHddx = 0;
    pNode->nHddy = (nDeltaY << 4) >> nShiftX;
    pNode->aCorners[0] = pCorner[0].x;
    pNode->aCorners[1] = pCorner[0].y;
    pNode->aCorners[2] = pCorner[1].x;
    pNode->aCorners[3] = pCorner[1].y;
    pNode->aCorners[5] = pCorner[2].y;
    pNode->aCorners[7] = pCorner[3].y;
    pNode->aCorners[6] = pCorner[0].x;
    pNode->aCorners[4] = pCorner[1].x;
}

// MapNodeToHorizontalQuad @ 0x00450140 -- __fastcall(ECX = optional node, EDX = corners).
// Y edges are horizontal; existing direction flags are only set, never cleared here.
// FUNCTION: ROADRASH 0x00450140
void __fastcall MapNodeToHorizontalQuad(struct RenderNode *pSprite, POINT *pCorner)
{
    struct RenderNode *pNode = pSprite;
    int nShiftX;
    int nShiftY;
    int nX;
    int nY;
    int nDeltaX;

    if (!pNode) return;
    nShiftX = pNode->nWidth & 0x1f;
    nShiftY = pNode->nHeight & 0x1f;
    nX = pCorner[0].x;
    nY = pCorner[0].y;
    pNode->nX = nX;
    pNode->nY = nY;
    nDeltaX = nX - pCorner[1].x;
    pNode->nHdx = -(nDeltaX << 4) >> nShiftX;
    pNode->nHdy = 0;
    pNode->nVdx = (pCorner[3].x - nX) >> nShiftY;
    pNode->nVdy = (pCorner[3].y - nY) >> nShiftY;
    nDeltaX += pCorner[2].x - pCorner[3].x;
    nShiftX += nShiftY;
    pNode->nHddx = (nDeltaX << 4) >> nShiftX;
    pNode->nHddy = 0;
    pNode->aCorners[0] = pCorner[0].x;
    pNode->aCorners[1] = pCorner[0].y;
    pNode->aCorners[2] = pCorner[1].x;
    pNode->aCorners[4] = pCorner[2].x;
    pNode->aCorners[6] = pCorner[3].x;
    pNode->aCorners[7] = pCorner[3].y;
    pNode->aCorners[3] = pCorner[0].y;
    pNode->aCorners[5] = pCorner[3].y;
    if (pNode->aCorners[7] < pNode->aCorners[1] || pNode->aCorners[5] < pNode->aCorners[3]) pNode->bFlipY = 1;
    if (pNode->aCorners[2] < pNode->aCorners[0] || pNode->aCorners[4] < pNode->aCorners[6]) pNode->bFlipX = 1;
}

// MapFlatNodeToQuad @ 0x00450230 -- __fastcall(ECX = optional node, EDX = four corners).
// Copies the corners into the node's quad and derives its steps at a fixed scale.
// FUNCTION: ROADRASH 0x00450230
void __fastcall MapFlatNodeToQuad(struct RenderNode *pSprite, POINT *pCorner)
{
    struct RenderNode *pNode = pSprite;
    int nX;
    int nY;
    int nDeltaX;
    int nDeltaY;

    if (!pNode) return;
    nX = pCorner[0].x;
    nY = pCorner[0].y;
    pNode->nX = nX;
    pNode->nY = nY;
    nDeltaX = nX - pCorner[1].x;
    nDeltaY = nY - pCorner[1].y;
    pNode->nHdx = -(nDeltaX * 8);
    pNode->nHdy = -(nDeltaY * 8);
    pNode->nVdx = (pCorner[3].x - nX) >> 1;
    pNode->nVdy = (pCorner[3].y - nY) >> 1;
    nDeltaX += pCorner[2].x - pCorner[3].x;
    nDeltaY += pCorner[2].y - pCorner[3].y;
    pNode->nHddx = nDeltaX * 4;
    pNode->nHddy = nDeltaY * 4;
    pNode->aCorners[0] = pCorner[0].x;
    pNode->aCorners[1] = pCorner[0].y;
    pNode->aCorners[2] = pCorner[1].x;
    pNode->aCorners[3] = pCorner[1].y;
    pNode->aCorners[4] = pCorner[2].x;
    pNode->aCorners[5] = pCorner[2].y;
    pNode->aCorners[6] = pCorner[3].x;
    pNode->aCorners[7] = pCorner[3].y;
}

// MapFlatNodeToRect @ 0x004502e0 -- __fastcall(ECX = optional node, EDX = left/top/right/bottom rect).
// Places the node on the pixel rect in 16.16 and spans its quad over it.
// FUNCTION: ROADRASH 0x004502e0
void __fastcall MapFlatNodeToRect(struct RenderNode *pSprite, int *pRect)
{
    struct RenderNode *pNode = pSprite;

    if (!pNode) return;
    pNode->nX = pRect[0] << 16;
    pNode->nY = pRect[1] << 16;
    pNode->nHdx = (pRect[2] - pRect[0]) << 19;
    pNode->nHdy = 0;
    pNode->nVdx = 0;
    pNode->nVdy = (pRect[3] - pRect[1]) << 15;
    pNode->nHddx = 0;
    pNode->nHddy = 0;
    pNode->aCorners[0] = pNode->nX;
    pNode->aCorners[1] = pNode->nY;
    pNode->aCorners[2] = ((pRect[2] - pRect[0]) << 16) + pNode->aCorners[0];
    pNode->aCorners[3] = pNode->aCorners[1];
    pNode->aCorners[4] = pNode->aCorners[2];
    pNode->aCorners[5] = ((pRect[3] - pRect[1]) << 16) + pNode->aCorners[3];
    pNode->aCorners[6] = pNode->aCorners[0];
    pNode->aCorners[7] = pNode->aCorners[5];
}

DWORD __fastcall BuildSceneRenderList(struct RenderNode *pFirst); // 0x0040ff40

// AllocateRenderPool @ 0x00450370 -- __fastcall(ECX = signed entry count).
// InitializeRenderResources is the sole caller and supplies 250. Return AL only.
// A second memset after PoolAlloc is deliberate. Entry pNext links to the next
// entry; queue.pNext links to the next entry's queue. The last pNext is one-past-allocation,
// while its queue.pNext is null. Failure clears only the allocation/base pointer.
// FUNCTION: ROADRASH 0x00450370
char __fastcall AllocateRenderPool(int nCount)
{
    unsigned int nBytes;
    struct RenderNode *pBase;
    struct RenderNode *pLast;
    struct RenderNode *pEntry;
    int nIndex;
    g_pRenderPoolBase = 0;
#if defined(_WIN64)
    if (nCount <= 0 || (unsigned)nCount > UINT32_MAX / sizeof(struct RenderNode)) return 0; nBytes = (unsigned)nCount * sizeof(struct RenderNode);
#else
    nBytes = nCount * sizeof(struct RenderNode);
#endif
    g_pRenderPoolBase = (struct RenderNode *)PoolAlloc(nBytes);
    if (!g_pRenderPoolBase) {
        return 0;
    }

    memset(g_pRenderPoolBase, 0, nBytes);

    pBase = g_pRenderPoolBase;
    pLast = (struct RenderNode *)((BYTE *)pBase + nBytes) - 1;
    g_nRenderPoolCount = nCount;
    g_pRenderPoolFirstEmptySlot = pBase;
    g_pRenderPoolTailSlot = pLast;
    nIndex = 0;
    pEntry = pBase;
    for (; nIndex < g_nRenderPoolCount - 1; ++nIndex) {
        pEntry->pNext = pEntry + 1;
        pEntry->queue.pNext = &pEntry[1].queue;
        ++pEntry;
    }

    g_pRenderPoolTailSlot->pNext = pEntry + 1;
    g_pRenderPoolTailSlot->queue.pNext = 0;
    return 1;
}

// FlushRenderPool @ 0x00450420 -- no arguments, declared __cdecl.
// RenderGameScreen and the six pool-emission paths call this. Mark the last
// used entry before submission, then reload the base after the helper call.
// Empty pools do nothing; the last valid slot and the allocation remain intact.
// FUNCTION: ROADRASH 0x00450420
void FlushRenderPool(void)
{
    struct RenderNode *pNext = g_pRenderPoolFirstEmptySlot;

    if (pNext != g_pRenderPoolBase) {
        pNext[-1].dwFlags |= RENDER_LIST_END;
#if !defined(_WIN64)
        pNext[-1].dwPlut = RENDER_LIST_END;
#endif
        if (rr95_distance_haze_active()) { struct RenderNode *pHaze; for (pHaze = g_pRenderPoolBase; pHaze < pNext; ++pHaze) { pHaze->queue.bPad3F = (BYTE)rr95_distance_haze_node(pHaze, pHaze->dwPixc); rr95_distance_haze_ramp(pHaze, pHaze->dwPixc, &pHaze->queue, pHaze->aCorners); } rr95_distance_haze_flushed(g_pRenderPoolBase); } BuildSceneRenderList(g_pRenderPoolBase);
        g_pRenderPoolFirstEmptySlot = g_pRenderPoolBase;
    }
}

#if defined(_WIN64)
STATIC_ASSERT(offsetof(struct RenderNode, nHddy) + sizeof(int) - offsetof(struct RenderNode, nX) == POOL_NODE_QUAD_BYTES, NativeRenderQuadSpan);
#else
STATIC_ASSERT(sizeof(struct RenderDataPair) == 8 && sizeof(struct RenderDataTriple) == 12, RenderDataSize);
STATIC_ASSERT(sizeof(struct PoolNode) == 0xa8, PoolNodeSize);
#endif

// The emitters copy a node's source pair and its dwPixc triple as units, through POOLNODE.H's grouping of them.
#if defined(_WIN64)
#define COPY_NODE_SOURCE(pTo, pFrom) do { (pTo)->pSource = (pFrom)->pSource; (pTo)->pPalette = (pFrom)->pPalette; (pTo)->dwPaletteCount = (pFrom)->dwPaletteCount; (pTo)->pResource = (pFrom)->pResource; } while (0)
#define COPY_NODE_PIXC(pTo, pFrom) do { (pTo)->dwPixc = (pFrom)->dwPixc; (pTo)->dwFrameIndex = (pFrom)->dwFrameIndex; (pTo)->dwRemapIndex = (pFrom)->dwRemapIndex; } while (0)
#else
#define COPY_NODE_SOURCE(pTo, pFrom) (((struct PoolNode *)(pTo))->source = ((struct PoolNode *)(pFrom))->source)
#define COPY_NODE_PIXC(pTo, pFrom) (((struct PoolNode *)(pTo))->pixc = ((struct PoolNode *)(pFrom))->pixc)
#endif

// ReserveRenderPoolSlot @ 0x00450470 -- __fastcall(ECX = optional template), reserved node in EAX.
// The last slot is usable; flushing occurs only after the cursor has passed it, then the cursor is reloaded.
// FUNCTION: ROADRASH 0x00450470
struct RenderNode *__fastcall ReserveRenderPoolSlot(struct RenderNode *pTemplate)
{
    struct RenderNode *pNode;
    struct RenderNode *pSource = pTemplate;

    if (!pTemplate) pSource = g_pDefaultRenderTemplate;
    pNode = g_pRenderPoolFirstEmptySlot;
    if (pNode > g_pRenderPoolTailSlot) {
        FlushRenderPool();
        pNode = g_pRenderPoolFirstEmptySlot;
    }
    g_pRenderPoolFirstEmptySlot = pNode + 1;
    pNode->dwFlags = (pSource->dwFlags & 0xbfeeffff) | 0x38084000;
    pNode->bFlatColor = 0;
    pNode->bFlipX = 0;
    pNode->bFlipY = 0;
    COPY_NODE_SOURCE(pNode, pSource);
#if defined(_WIN64)
    COPY_NODE_PIXC(pNode, pSource); pNode->nWidth = pSource->nWidth; pNode->nHeight = pSource->nHeight;
#else
    memcpy(&pNode->dwPixc, &pSource->dwPixc, POOL_NODE_PIXC_BYTES);
#endif
    return pNode;
}

// PushRenderNode @ 0x004504f0 -- __fastcall(ECX = optional source template), node in EAX.
// The last slot is usable; a flush rewinds the cursor to the pool base, so it is reloaded.
// FUNCTION: ROADRASH 0x004504f0
struct RenderNode *__fastcall PushRenderNode(struct RenderNode *pTemplate)
{
    struct RenderNode *pNode;
    struct RenderNode *pSource = pTemplate;

    if (!pTemplate) pSource = g_pDefaultRenderTemplate;
    pNode = g_pRenderPoolFirstEmptySlot;
    if (pNode > g_pRenderPoolTailSlot) {
        FlushRenderPool();
        pNode = g_pRenderPoolFirstEmptySlot;
    }
    pNode->dwFlags = (pSource->dwFlags & 0xbfeeffff) | 0x38084000;
    pNode->bFlatColor = 0;
    pNode->bFlipX = 0;
    pNode->bFlipY = 0;
    COPY_NODE_SOURCE(pNode, pSource);
    memcpy(&pNode->nX, &pSource->nX, POOL_NODE_QUAD_BYTES);
#if defined(_WIN64)
    COPY_NODE_PIXC(pNode, pSource); pNode->nWidth = pSource->nWidth; pNode->nHeight = pSource->nHeight;
#else
    memcpy(&pNode->dwPixc, &pSource->dwPixc, POOL_NODE_PIXC_BYTES);
#endif
    memcpy(pNode->aCorners, pSource->aCorners, sizeof(pNode->aCorners));
    g_pRenderPoolFirstEmptySlot = pNode + 1;
    return pNode;
}

// AppendMappedQuadNode @ 0x00450580 -- __fastcall(ECX = optional template, EDX = corners), node in EAX.
// The two exponent branches preserve the order of negation and arithmetic shifting.
// FUNCTION: ROADRASH 0x00450580
struct RenderNode *__fastcall AppendMappedQuadNode(struct RenderNode *pTemplate, POINT *pCorners)
{
    struct RenderNode *pNode;
    struct RenderNode *pSource = pTemplate;
    int nXShift, nYShift, nCombined;
    int nX, nY, nDX, nDY;

    if (!pTemplate) pSource = g_pDefaultRenderTemplate;
    pNode = g_pRenderPoolFirstEmptySlot;
    if (pNode > g_pRenderPoolTailSlot) {
        FlushRenderPool();
        pNode = g_pRenderPoolFirstEmptySlot;
    }
    pNode->dwFlags = (pSource->dwFlags & 0xbfeeffff) | 0x38084000;
    pNode->bFlatColor = 0;
    pNode->bFlipX = 0;
    pNode->bFlipY = 0;
    COPY_NODE_SOURCE(pNode, pSource);
    COPY_NODE_PIXC(pNode, pSource);
    nXShift = pSource->nWidth & 31; nYShift = pSource->nHeight & 31;
    nX = pCorners[0].x; nY = pCorners[0].y;
    pNode->nX = nX; pNode->nY = nY;
    nDX = nX - pCorners[1].x; nDY = nY - pCorners[1].y;
    if (nXShift >= 4) {
        pNode->nHdx = -nDX >> (nXShift - 4);
        pNode->nHdy = -nDY >> (nXShift - 4);
    } else {
        pNode->nHdx = -(nDX << (4 - nXShift));
        pNode->nHdy = -(nDY << (4 - nXShift));
    }
    nCombined = nXShift + nYShift;
    pNode->nVdx = (pCorners[3].x - nX) >> nYShift;
    pNode->nVdy = (pCorners[3].y - nY) >> nYShift;
    nDX = nDX - pCorners[3].x + pCorners[2].x;
    nDY = nDY - pCorners[3].y + pCorners[2].y;
    if (nCombined >= 4) {
        nCombined -= 4;
        pNode->nHddx = nDX >> nCombined;
        pNode->nHddy = nDY >> nCombined;
    } else {
        nCombined = 4 - nCombined;
        pNode->nHddx = nDX << nCombined;
        pNode->nHddy = nDY << nCombined;
    }
    pNode->aCorners[0] = pCorners[0].x; pNode->aCorners[1] = pCorners[0].y;
    pNode->aCorners[2] = pCorners[1].x; pNode->aCorners[3] = pCorners[1].y;
    pNode->aCorners[4] = pCorners[2].x; pNode->aCorners[5] = pCorners[2].y;
    pNode->aCorners[6] = pCorners[3].x; pNode->aCorners[7] = pCorners[3].y;
    if (pNode->aCorners[7] < pNode->aCorners[1] || pNode->aCorners[5] < pNode->aCorners[3])
        pNode->bFlipY = 1;
    if (pNode->aCorners[2] < pNode->aCorners[0] || pNode->aCorners[4] < pNode->aCorners[6])
        pNode->bFlipX = 1;
    g_pRenderPoolFirstEmptySlot = pNode + 1;
    return pNode;
}

// PushHorizontalQuadNode @ 0x00450720 -- __fastcall(ECX = optional template, EDX = corners), node in EAX.
// FUNCTION: ROADRASH 0x00450720
struct RenderNode *__fastcall PushHorizontalQuadNode(struct RenderNode *pTemplate, POINT *pCorners)
{
    struct RenderNode *pNode;
    struct RenderNode *pSource = pTemplate;
    int nXShift, nYShift;
    int nX, nY, nDX;

    if (!pTemplate) pSource = g_pDefaultRenderTemplate;
    pNode = g_pRenderPoolFirstEmptySlot;
    if (pNode > g_pRenderPoolTailSlot) {
        FlushRenderPool();
        pNode = g_pRenderPoolFirstEmptySlot;
    }
    pNode->dwFlags = (pSource->dwFlags & 0xbfeeffff) | 0x38084000;
    pNode->bFlatColor = 0;
    pNode->bFlipX = 0;
    pNode->bFlipY = 0;
    COPY_NODE_SOURCE(pNode, pSource);
    COPY_NODE_PIXC(pNode, pSource);
    nXShift = pSource->nWidth & 31; nYShift = pSource->nHeight & 31;
    nX = pCorners[0].x; nY = pCorners[0].y;
    pNode->nX = nX; pNode->nY = nY;
    nDX = nX - pCorners[1].x;
    pNode->nHdx = -(nDX << 4) >> nXShift;
    pNode->nHdy = 0;
    pNode->nVdx = (pCorners[3].x - nX) >> nYShift;
    pNode->nVdy = (pCorners[3].y - nY) >> nYShift;
    nDX += pCorners[2].x - pCorners[3].x;
    nXShift += nYShift;
    pNode->nHddx = (nDX << 4) >> nXShift;
    pNode->nHddy = 0;
    pNode->aCorners[0] = pCorners[0].x; pNode->aCorners[1] = pCorners[0].y;
    pNode->aCorners[2] = pCorners[1].x; pNode->aCorners[4] = pCorners[2].x;
    pNode->aCorners[6] = pCorners[3].x; pNode->aCorners[7] = pCorners[3].y;
    pNode->aCorners[3] = pCorners[0].y; pNode->aCorners[5] = pCorners[3].y;
    if (pNode->aCorners[7] < pNode->aCorners[1] || pNode->aCorners[5] < pNode->aCorners[3])
        pNode->bFlipY = 1;
    if (pNode->aCorners[2] < pNode->aCorners[0] || pNode->aCorners[4] < pNode->aCorners[6])
        pNode->bFlipX = 1;
    g_pRenderPoolFirstEmptySlot = pNode + 1;
    return pNode;
}

// PushAxisAlignedNode @ 0x00450870 -- __fastcall(ECX = optional template, EDX = y/x/height/width), node in EAX.
// FUNCTION: ROADRASH 0x00450870
struct RenderNode *__fastcall PushAxisAlignedNode(struct RenderNode *pTemplate, int *pSpan)
{
    struct RenderNode *pNode;
    struct RenderNode *pSource = pTemplate;

    if (!pTemplate) pSource = g_pDefaultRenderTemplate;
    pNode = g_pRenderPoolFirstEmptySlot;
    if (pNode > g_pRenderPoolTailSlot) {
        FlushRenderPool();
        pNode = g_pRenderPoolFirstEmptySlot;
    }
    pNode->dwFlags = (pSource->dwFlags & 0xbfeeffff) | 0x38084000;
    pNode->bFlatColor = 0;
    pNode->bFlipX = 0;
    pNode->bFlipY = 0;
    COPY_NODE_SOURCE(pNode, pSource);
    COPY_NODE_PIXC(pNode, pSource);
    pNode->nX = pSpan[1]; pNode->nY = pSpan[0];
    pNode->nHdy = 0; pNode->nVdx = 0; pNode->nHddx = 0; pNode->nHddy = 0;
    pNode->nHdx = pSpan[3] << 4; pNode->nVdy = pSpan[2];
    pNode->aCorners[0] = pNode->nX; pNode->aCorners[1] = pNode->nY;
    pNode->aCorners[2] = pSpan[3] + pNode->aCorners[0]; pNode->aCorners[3] = pNode->aCorners[1];
    pNode->aCorners[4] = pNode->aCorners[2]; pNode->aCorners[5] = pSpan[2] + pNode->aCorners[3];
    pNode->aCorners[6] = pNode->aCorners[0]; pNode->aCorners[7] = pNode->aCorners[5];
    pNode->bFlipX = pSpan[3] < 0;
    g_pRenderPoolFirstEmptySlot = pNode + 1;
    return pNode;
}

// RENDERLIST.C's interpolation helpers. With their parameters unnamed, RotateNodeQuadByAngle moves.
int __fastcall InterpolateXPosition(struct RenderNode *pNode, int nColumn, int nRow);
int __fastcall InterpolateYPosition(struct RenderNode *pNode, int nColumn, int nRow);
int __fastcall CalculateBaseX(struct RenderNode *pNode, int nRow);
int __fastcall CalculateBaseY(struct RenderNode *pNode, int nRow);

// PushScaledSpriteNode @ 0x00450960 -- __fastcall(ECX = optional template, EDX = y/x/height/width), node in EAX.
// Like PushAxisAlignedNode, but the quad's other three corners are stepped from the node's own
// gradients over the cel size.
// FUNCTION: ROADRASH 0x00450960
struct RenderNode *__fastcall PushScaledSpriteNode(struct RenderNode *pTemplate, int *pSpan)
{
    struct RenderNode *pSource = pTemplate;
    struct RenderNode *pNode;
    int nWidth;
    int nHeight;
    int nSize;

    if (!pTemplate) pSource = g_pDefaultRenderTemplate;
    pNode = g_pRenderPoolFirstEmptySlot;
    if (pNode > g_pRenderPoolTailSlot) {
        FlushRenderPool();
        pNode = g_pRenderPoolFirstEmptySlot;
    }
    pNode->dwFlags = (pSource->dwFlags & 0xbfeeffff) | 0x38084000;
    pNode->bFlatColor = 0;
    pNode->bFlipX = 0;
    pNode->bFlipY = 0;
    COPY_NODE_SOURCE(pNode, pSource);
    COPY_NODE_PIXC(pNode, pSource);
    pNode->nX = pSpan[1];
    pNode->nY = pSpan[0];
    pNode->nHdy = 0;
    pNode->nVdx = 0;
    pNode->nHddx = 0;
    pNode->nHddy = 0;
    pNode->nHdx = pSpan[3] << 4;
    pNode->nVdy = pSpan[2];
    nWidth = pSource->nWidth;
    if (nWidth >= 0) {
        nWidth &= 0x1ff;
    } else {
        nWidth = 1 << (nWidth & 31);
    }
    // Retail keeps the reloaded field in its own register while it builds the height, which needs the DWORD read.
    nHeight = CEL_SIZE(nSize = *(DWORD *)&pSource->nHeight);
    pNode->aCorners[0] = pNode->nX;
    pNode->aCorners[1] = pNode->nY;
    pNode->aCorners[2] = InterpolateXPosition(pNode, nWidth, 1);
    pNode->aCorners[3] = InterpolateYPosition(pNode, nWidth, 1);
    ++nHeight;
    pNode->aCorners[4] = InterpolateXPosition(pNode, nWidth, nHeight);
    pNode->aCorners[5] = InterpolateYPosition(pNode, nWidth, nHeight);
    pNode->aCorners[6] = CalculateBaseX(pNode, nHeight);
    pNode->aCorners[7] = CalculateBaseY(pNode, nHeight);
    pNode->bFlipX = pSpan[3] < 0;
    g_pRenderPoolFirstEmptySlot = pNode + 1;
    return pNode;
}

#include "DYNFRAME.H"

// IsFirstPixelZero @ 0x00450ab0 -- __fastcall(ECX = optional prepared node), AL boolean.
// True without a node, or when the first pixel of its source frame is zero.
// FUNCTION: ROADRASH 0x00450ab0
char __fastcall IsFirstPixelZero(struct RenderNode *pNode)
{
#if defined(_WIN64)
    BYTE *pixels = pNode ? rr95_texture_level((const struct DynamicFrame *)pNode->pSource, 0) : 0;
    return !pixels || !*pixels;
#else
    if (!pNode) return 1;
    return *((struct DynamicFrame *)pNode->pSource)->pPixels == 0;
#endif
}

// RECORDS.H's binary angle macros; including that header moves this unit.
#define ANGLE_FULL_TURN 0x1000000
#define ANGLE_HALF_TURN 0x800000
#define ANGLE_TO_SINE_INDEX(nAngle) (((nAngle) << 4) >> 16)

void __fastcall GetSinCosForAngle(DWORD dwAngle, int *pSin, int *pCos);

// RotateNodeQuadByAngle @ 0x00450ad0 -- __fastcall(ECX = optional node, EDX = span), stack = anchor pair, angle.
// The 0xffff00ff mask clears span bits 8..15 before signed division; it is not ordinary fixed-point rounding.
// FUNCTION: ROADRASH 0x00450ad0
void __fastcall RotateNodeQuadByAngle(struct RenderNode *pSprite, int *pSpan, POINT *pAnchor, int nAngle)
{
    int nSin, nCos, nWidth, nHeight, nDX, nStepX, nStepY;
    int nOffsetX, nOffsetY, nUnitY, nUnitX, nAxisX, nAxisY;
    int aQuad[8];
    BYTE bReverse;
    struct RenderNode *pNode = pSprite;

    if (!pNode) return;
    if (nAngle >= ANGLE_HALF_TURN) nAngle -= ANGLE_FULL_TURN;
    GetSinCosForAngle(ANGLE_TO_SINE_INDEX(nAngle), &nSin, &nCos);
    if (pNode->nWidth >= 0) nWidth = pNode->nWidth & 0x1ff;
    else nWidth = 1 << (pNode->nWidth & 31);
    if (pNode->nHeight >= 0) nHeight = pNode->nHeight & 0x1ff;
    else nHeight = 1 << (pNode->nHeight & 31);
    // Read as DWORD so the reversal test below keeps retail's operand order.
    nDX = ((DWORD *)pSpan)[3] - ((DWORD *)pSpan)[1];
    nStepX = ((nDX & ~0xff00) >> 8) / nWidth;
    nStepY = (((pSpan[2] - pSpan[0]) & ~0xff00) >> 8) / nHeight;
    nOffsetX = pAnchor->x * nStepX >> 8;
    nOffsetY = pAnchor->y * nStepY >> 8;
    if (pSpan[1] > pSpan[3]) {
        bReverse = 1;
        nOffsetX = nDX - nOffsetX;
    } else bReverse = 0;
    pNode->bFlipX = bReverse;
    nUnitY = nOffsetY >> 16;
    nUnitX = nOffsetX >> 16;
    aQuad[0] = nSin * nUnitY - nCos * nUnitX + pSpan[1] + nOffsetX;
    aQuad[1] = pSpan[0] - nSin * nUnitX - nCos * nUnitY + nOffsetY;
    if (bReverse) nSin = -nSin;
    aQuad[6] = aQuad[0] - (nStepX * nSin >> 8) * nHeight;
    aQuad[7] = (nStepY * nCos >> 8) * nHeight + aQuad[1];
    nAxisX = (nStepX * nCos >> 8) * nWidth;
    nAxisY = (nStepY * nSin >> 8) * nWidth;
    aQuad[2] = aQuad[0] + nAxisX;
    aQuad[3] = aQuad[1] + nAxisY;
    aQuad[4] = aQuad[6] + nAxisX;
    aQuad[5] = aQuad[7] + nAxisY;
    pNode->aCorners[0] = aQuad[0];
    pNode->aCorners[1] = aQuad[1];
    pNode->aCorners[2] = aQuad[2];
    pNode->aCorners[3] = aQuad[3];
    pNode->aCorners[4] = aQuad[4];
    pNode->aCorners[5] = aQuad[5];
    pNode->aCorners[6] = aQuad[6];
    pNode->aCorners[7] = aQuad[7];
}

extern int g_nRenderPoolCount;
extern struct RenderNode *g_pRenderPoolTailSlot;
extern struct RenderNode *g_pRenderPoolFirstEmptySlot;

// Only InitializeRenderResources @ 0x0044fbc0 and ShutdownRenderResources
// @ 0x0044fc70 read/write this byte. It precedes the separate tile-state block.
// GLOBAL: ROADRASH 0x00476cb4
BYTE g_bRenderPoolReady = 0;

// Three 1996 procedures retail's linker read and discarded. EA's anniversary image keeps them with the
// cel layer's procedures above, at the addresses below, which belong to that image; its incremental link
// prunes nothing and nothing in either image calls them. See tools/filecheck/renderpool/README.md
// for verification and limits.

// MapNodeToQuad @ 0x0046c390 (anniversary) -- __fastcall(ECX = optional node, EDX = four corners).
// The general form of the three mappers above: both step pairs, scaled down by the node's own size exponents.
// With both exponents 1 it gives MapFlatNodeToQuad's fixed scale.
void __fastcall MapNodeToQuad(struct RenderNode *pSprite, POINT *pCorner)
{
    struct RenderNode *pNode = pSprite;
    int nShiftX;
    int nShiftY;
    int nX;
    int nY;
    int nDeltaX;
    int nDeltaY;

    if (!pNode) return;
    nX = pCorner[0].x;
    nY = pCorner[0].y;
    pNode->nX = nX;
    pNode->nY = nY;
    nDeltaX = nX - pCorner[1].x;
    nDeltaY = nY - pCorner[1].y;
    nShiftX = pNode->nWidth & 0x1f;
    if (nShiftX >= 4) {
        pNode->nHdx = -nDeltaX >> (nShiftX - 4);
        pNode->nHdy = -nDeltaY >> (nShiftX - 4);
    } else {
        pNode->nHdx = -(nDeltaX << (4 - nShiftX));
        pNode->nHdy = -(nDeltaY << (4 - nShiftX));
    }
    nShiftY = pNode->nHeight & 0x1f;
    pNode->nVdx = (pCorner[3].x - nX) >> nShiftY;
    pNode->nVdy = (pCorner[3].y - nY) >> nShiftY;
    nDeltaX += pCorner[2].x - pCorner[3].x;
    nDeltaY += pCorner[2].y - pCorner[3].y;
    nShiftX += nShiftY;
    if (nShiftX >= 4) {
        nShiftX -= 4;
        pNode->nHddx = nDeltaX >> nShiftX;
        pNode->nHddy = nDeltaY >> nShiftX;
    } else {
        nShiftX = 4 - nShiftX;
        pNode->nHddx = nDeltaX << nShiftX;
        pNode->nHddy = nDeltaY << nShiftX;
    }
    pNode->aCorners[0] = pCorner[0].x;
    pNode->aCorners[1] = pCorner[0].y;
    pNode->aCorners[2] = pCorner[1].x;
    pNode->aCorners[3] = pCorner[1].y;
    pNode->aCorners[4] = pCorner[2].x;
    pNode->aCorners[5] = pCorner[2].y;
    pNode->aCorners[6] = pCorner[3].x;
    pNode->aCorners[7] = pCorner[3].y;
}

// PushOrderedHorizontalQuadNode @ 0x0046cc90 (anniversary) -- __fastcall(ECX = optional template, EDX = corners),
// node in EAX. PushHorizontalQuadNode, but a quad whose bottom edge lies above its top edge is stored with
// the two edges exchanged as well as flagged.
struct RenderNode *__fastcall PushOrderedHorizontalQuadNode(struct RenderNode *pTemplate, POINT *pCorners)
{
    struct RenderNode *pNode;
    struct RenderNode *pSource = pTemplate;
    int nXShift, nYShift;
    int nX, nY, nDX;
    int nTemp;

    if (!pTemplate) pSource = g_pDefaultRenderTemplate;
    pNode = g_pRenderPoolFirstEmptySlot;
    if (pNode > g_pRenderPoolTailSlot) {
        FlushRenderPool();
        pNode = g_pRenderPoolFirstEmptySlot;
    }
    pNode->dwFlags = (pSource->dwFlags & 0xbfeeffff) | 0x38084000;
    pNode->bFlatColor = 0;
    pNode->bFlipX = 0;
    pNode->bFlipY = 0;
    COPY_NODE_SOURCE(pNode, pSource);
    COPY_NODE_PIXC(pNode, pSource);
    nXShift = pSource->nWidth & 31; nYShift = pSource->nHeight & 31;
    nX = pCorners[0].x; nY = pCorners[0].y;
    pNode->nX = nX; pNode->nY = nY;
    nDX = nX - pCorners[1].x;
    pNode->nHdx = -(nDX << 4) >> nXShift;
    pNode->nHdy = 0;
    pNode->nVdx = (pCorners[3].x - nX) >> nYShift;
    pNode->nVdy = (pCorners[3].y - nY) >> nYShift;
    nDX += pCorners[2].x - pCorners[3].x;
    nXShift += nYShift;
    pNode->nHddx = (nDX << 4) >> nXShift;
    pNode->nHddy = 0;
    pNode->aCorners[0] = pCorners[0].x; pNode->aCorners[1] = pCorners[0].y;
    pNode->aCorners[2] = pCorners[1].x; pNode->aCorners[4] = pCorners[2].x;
    pNode->aCorners[6] = pCorners[3].x; pNode->aCorners[7] = pCorners[3].y;
    pNode->aCorners[3] = pCorners[0].y; pNode->aCorners[5] = pCorners[3].y;
    if (pNode->aCorners[7] < pNode->aCorners[1]) {
        pNode->bFlipY = 1;
        nTemp = pNode->aCorners[0]; pNode->aCorners[0] = pNode->aCorners[6]; pNode->aCorners[6] = nTemp;
        nTemp = pNode->aCorners[1]; pNode->aCorners[1] = pNode->aCorners[7]; pNode->aCorners[7] = nTemp;
    }
    if (pNode->aCorners[5] < pNode->aCorners[3]) {
        pNode->bFlipY = 1;
        nTemp = pNode->aCorners[2]; pNode->aCorners[2] = pNode->aCorners[4]; pNode->aCorners[4] = nTemp;
        nTemp = pNode->aCorners[3]; pNode->aCorners[3] = pNode->aCorners[5]; pNode->aCorners[5] = nTemp;
    }
    if (pNode->aCorners[2] < pNode->aCorners[0] || pNode->aCorners[4] < pNode->aCorners[6])
        pNode->bFlipX = 1;
    g_pRenderPoolFirstEmptySlot = pNode + 1;
    return pNode;
}

// nHdx through dwRemapIndex: the six steps and the dwPixc triple.
#if defined(_WIN64)
#define POOL_NODE_STEP_BYTES (offsetof(struct RenderNode, nWidth) - offsetof(struct RenderNode, nHdx))
#else
#define POOL_NODE_STEP_BYTES 36
#endif

// PushRenderNodeSteps @ 0x0046d1d0 (anniversary) -- __fastcall(ECX = optional source template), node in EAX.
// PushRenderNode without the position, the size or the quad: the node takes the template's steps and shading.
struct RenderNode *__fastcall PushRenderNodeSteps(struct RenderNode *pTemplate)
{
    struct RenderNode *pNode;
    struct RenderNode *pSource = pTemplate;

    if (!pTemplate) pSource = g_pDefaultRenderTemplate;
    pNode = g_pRenderPoolFirstEmptySlot;
    if (pNode > g_pRenderPoolTailSlot) {
        FlushRenderPool();
        pNode = g_pRenderPoolFirstEmptySlot;
    }
    pNode->dwFlags = (pSource->dwFlags & 0xbfeeffff) | 0x38084000;
    pNode->bFlatColor = 0;
    pNode->bFlipX = 0;
    pNode->bFlipY = 0;
    COPY_NODE_SOURCE(pNode, pSource);
    memcpy(&pNode->nHdx, &pSource->nHdx, POOL_NODE_STEP_BYTES);
    g_pRenderPoolFirstEmptySlot = pNode + 1;
    return pNode;
}
