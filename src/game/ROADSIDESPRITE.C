#if defined(_WIN64)
#include "../compat/pglc_native.h"
#include "../compat/render_bucket_native.h"
#endif
#include "../compat/draw_distance_bridge.h"
#include <windows.h>
#include "DYNFRAME.H"
#include "MIPIMAGE.H"

// FixupPackedImagePointers @ 0x0040b7b0 -- __fastcall(ECX = packed image data).
// Distinct from FixupDataPointers @ 0x0044a200.
// FUNCTION: ROADRASH 0x0040b7b0
void __fastcall FixupPackedImagePointers(DWORD *pData)
{
#if defined(_WIN64)
    return;
#endif
    if (*pData == DYNAMIC_FRAME_MAGIC) {
        // Counter-before-pointer declaration keeps EAX/EDX allocation in VC4 C mode.
        int nIndex;
        struct MipFrame *pFrame;
        struct MipImage *pImage = (struct MipImage *)&((struct DynamicFrame *)pData)->dwMipBase;

        nIndex = 0;
        if (nIndex < pImage->nFrameCount) {
            pFrame = pImage->aFrames;
            do {
                pFrame->pPixels += (DWORD)pImage;
                ++pFrame;
                ++nIndex;
            } while (nIndex < pImage->nFrameCount);
        }
    }
}

#include "ANIMREC.H"

// MaskTo16Bit @ 0x0040b7e0 -- __fastcall(ECX = an RRAN frame).
// FUNCTION: ROADRASH 0x0040b7e0
void __fastcall MaskTo16Bit(struct ShapeFrame *pFrame)
{
    pFrame->nWidth &= 0xffff;
    pFrame->nHeight &= 0xffff;
}

#include "RENDERREC.H"

extern struct RenderNode *g_pDefaultRenderTemplate;
void __fastcall EncodeRenderDimensions(struct RenderNode *);

// A chunk head in a cel file, and the AACL chunk's two offsets from the end of its head.
struct CelChunk {
    DWORD dwTag;       // 0x00
    DWORD dwSize;      // 0x04, the whole chunk's
    DWORD dwNode;      // 0x08, AACL: the RenderNode
    DWORD dwPalette;   // 0x0c, AACL: the palette
};

// ParseDataChunks @ 0x0040b800 -- __fastcall(ECX = chunks, EDX = optional palette output).
// Walk byte-sized chunk extents until a packed image or AACL completes the record.
// Kept beside its two address neighbors: alone in a unit its three pointer registers come
// out rotated. The done flag follows the pointers so the prologue zeroes through EAX.
// The payload is summed as an integer so the AACL case reads its offsets through the cursor.
// The selected CCB/AACL payload and the fallback are RenderNodes; the byte-sized
// chunk headers being walked are separate records, not that node's layout.
// FUNCTION: ROADRASH 0x0040b800
struct RenderNode *__fastcall ParseDataChunks(DWORD *pChunk, DWORD *pPaletteOut)
{
#if defined(_WIN64)
    (void)pChunk; if (pPaletteOut) *pPaletteOut = 0; return 0;
#else
    DWORD *pData = 0;
    struct RenderNode *pRecord = 0;
    DWORD *pPalette = 0;
    char bDone = 0;
    struct CelChunk *pCursor = (struct CelChunk *)pChunk;
    if (pPaletteOut) {
        *pPaletteOut = 0;
    }
    do {
        DWORD *pPayload = (DWORD *)((DWORD)pCursor + 8);
        switch (pCursor->dwTag) {
        case 0x4141434c: {
            BYTE *pBase = (BYTE *)(pCursor + 1);
            pRecord = (struct RenderNode *)(pBase + pCursor->dwNode);
            pPalette = (DWORD *)(pBase + pCursor->dwPalette);
            if (pPaletteOut) {
                *pPaletteOut = (DWORD)pPalette;
            }
            bDone = 1;
            break;
        }
        case 0x43434220: pRecord = (struct RenderNode *)(pPayload + 1); break;
        case 0x50444154:
        case 0x52504454:
        case 0x52525044:
            pData = pPayload;
            FixupPackedImagePointers(pPayload);
            bDone = 1;
            break;
        case 0x504c5554:
            ++pPayload;
            pPalette = pPayload;
            if (pPaletteOut) {
                *pPaletteOut = (DWORD)pPayload;
            }
            break;
        }
        pCursor = (struct CelChunk *)((BYTE *)pCursor + pCursor->dwSize);
    } while (!bDone);

    if (pRecord) {
        if ((pRecord->dwFlags & 0x08000000) && pPalette) {
            pRecord->dwPlut = (DWORD)pPalette;
        }
        if (pRecord->dwFlags & 0x10000000) {
            pRecord->pSource = pData;
        }
        EncodeRenderDimensions(pRecord);
    } else {
        pRecord = g_pDefaultRenderTemplate;
    }
    return pRecord;
#endif
}

#include "RENDERVIEW.H"
#include "RENDERNODE.H"

#include "TILESTREAM.H"

enum { ROADSIDE_NONE = 0xff, ROADSIDE_FALLBACK_HEIGHT = 1204, ROADSIDE_PREPARE_SIZE = 0x08000000 };

// BindRoadsideSprites @ 0x0040b8e0 -- __fastcall(ECX = tile receiving dimensions, EDX = tile view).
// The selector gate uses the argument tile, while resource lookup uses pView->pTile.
// A missing resource picks one of four root fallbacks; a missing fallback stores
// height 1204 without touching the prior visibility flag. Tiny resources disable
// the selector, but remain stored in the render bucket.
// FUNCTION: ROADRASH 0x0040b8e0
void __fastcall BindRoadsideSprites(struct RoadTile *pTile, struct TileView *pView)
{
    // The two constants are declared between the locals: each holds the place of a
    // retail local, and without them the loop's two counters swap registers.
    enum { ROADSIDE_SIZE_UNIT = 16 };
    int nHeight;
    struct PglcResource *pResource;
    struct RenderNode *pPrepared;
    enum { ROADSIDE_MIN_HEIGHT = ROADSIDE_SIZE_UNIT + 1 };
    int nSide = 0;

    do {
        if (pTile->abSideSprite[nSide] == ROADSIDE_NONE) {
            nHeight = 0;
        } else {
            pResource = rr95_draw_art(pView->pTile, pView->pTile->abSideSprite[nSide], BANK_TABLE_SIDE_SPRITES, -1, -1);
#if defined(_WIN64)
            if (!pResource) pResource = GetRootFamilyEntry(rr95_roadside_root_index(&pView->pBucket->abRootFallback[nSide]));
            if (rr95_pglc_is_resource(pResource)) {
#else
            if (!pResource) pResource = GetRootFamilyEntry(GetRandomInt() & 3);
            if (pResource) {
#endif
                pView->pBucket->apRowShape[nSide] = pResource;
                nHeight = pResource->layout.bSizeIndex * ROADSIDE_SIZE_UNIT;
                if (nHeight < ROADSIDE_MIN_HEIGHT) {
                    nHeight = 0;
                    pTile->abSideSprite[nSide] = ROADSIDE_NONE;
                } else {
                    pPrepared = PrepareResourceNode(pResource, ROADSIDE_PREPARE_SIZE, ROADSIDE_PREPARE_SIZE);
                    pTile->aptProfile[2 + nSide].y = (BYTE)IsFirstPixelZero(pPrepared);
                }
            } else {
#if defined(_WIN64)
                if (pResource) pView->pBucket->apRowShape[nSide] = 0;
#endif
                nHeight = ROADSIDE_FALLBACK_HEIGHT;
            }
        }
        pTile->aptProfile[nSide].y = nHeight;
        ++nSide;
    } while (nSide <= 1);
}

// Shared roadside data: ROADEDGE.C's cross-street run lengths precede the tunnel
// outline/portal segment; compiler alignment supplies the four-byte gap before the outline.
// GLOBAL: ROADRASH 0x00465a40
BYTE g_abCrossStreetRunLengths[4] = { 2, 4, 4, 6 };


#define TUNNEL_ARCH_POINTS 6

// Retail keeps ROADEDGE.C's tunnel arch outline and portal segment after ROADSIDESPRITE's cross-street run lengths.
// The six points run over the arch from the left road edge to the right one, x in 256ths of the road width.
// SetupTileView @ 0x00444630 and EmitTunnelPortalQuads @ 0x0040d420 read only the inner values, from 0x00465a54;
// the end points and the outer x come from the tile's edges.
// GLOBAL: ROADRASH 0x00465a48
POINT g_aptTunnelArchProfile[TUNNEL_ARCH_POINTS] = { {0, 0}, {0, 256}, {64, 512}, {192, 512}, {256, 256}, {256, 0} };
// GLOBAL: ROADRASH 0x00465a78
int g_nTunnelPortalSegmentZ = -1;
