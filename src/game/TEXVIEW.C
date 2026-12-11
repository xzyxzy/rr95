#if defined(_WIN64)
#include "../compat/texture_image_native.h"
#endif
#include "../compat/fixed_math.h"
#include "../compat/race_texture_rows.h"
#include "../compat/race_detail_bridge.h"
#include "../compat/texture_span_bounds.h"
#include "TEXTURE.H"
#include "TEXTAB.H"
#include <stdlib.h>
#include "DYNFRAME.H"

// Retail inlines these 16.16 helpers, which are written in assembly and return in EAX.
#pragma warning(disable: 4035)

#pragma warning(default: 4035)

enum TextureEdgeChoice {
    TEXTURE_EDGES_TIED,
    TEXTURE_LEFT_EDGE,
    TEXTURE_RIGHT_EDGE
};

// DrawTexturedQuad @ 0x004180b0 -- no arguments, C default __cdecl.
// Walks backward/forward from the topmost vertex, skipping horizontal top edges.
// Equal edge endpoints advance the left chain first. Mip selection takes the
// smaller of the X/Y reductions, then shifts all four unsigned UV pairs in place.
// FUNCTION: ROADRASH 0x004180b0
void DrawTexturedQuad(void)
{
    TextureSpanFn opaque[9] = {
        BlitOpaqueTextureSpanPitch1, BlitOpaqueTextureSpanPitch2, BlitOpaqueTextureSpanPitch4, BlitOpaqueTextureSpanPitch8,
        BlitOpaqueTextureSpanPitch16, BlitOpaqueTextureSpanPitch32, BlitOpaqueTextureSpanPitch64, BlitOpaqueTextureSpanPitch128, BlitOpaqueTextureSpanPitch256
    };
    TextureSpanFn transparent[9] = {
        BlitTransparentTextureSpanPitch1, BlitTransparentTextureSpanPitch2, BlitTransparentTextureSpanPitch4, BlitTransparentTextureSpanPitch8,
        BlitTransparentTextureSpanPitch16, BlitTransparentTextureSpanPitch32, BlitTransparentTextureSpanPitch64, BlitTransparentTextureSpanPitch128,
        BlitTransparentTextureSpanPitch256
    };
    int nTop = 0;
    DWORD nFirstY, nLastY;
    int nLeftStart, nLeftEnd;
    DWORD nLeftStartY;
    int nRightStart, nRightEnd;
    int nMipX, nMipY;
    DWORD nRightStartY;
    int nLeftEndY, nRightEndY;
    int nSide, nPrevious, nStartY, nEndY, i;
    DWORD dwDestinationSize, dwSourceSize;
    struct DynamicFrame *pTexture;

    for (i = 1; i <= TEXTURE_QUAD_VERTICES - 1; ++i) {
        if (g_aTextureQuadVertices[nTop].nY > g_aTextureQuadVertices[i].nY) nTop = i;
    }
    nFirstY = g_aTextureQuadVertices[nTop].nY;
    nLastY = g_aTextureQuadVertices[0].nY;
    for (i = 1; i <= TEXTURE_QUAD_VERTICES - 1; ++i) {
        if ((int)nLastY < g_aTextureQuadVertices[i].nY) nLastY = g_aTextureQuadVertices[i].nY;
    }
    if (nLastY == nFirstY) return;

    nLeftStartY = nRightStartY = nFirstY;
    nLeftStart = nRightStart = nTop;
    nLeftEnd = nTop - 1;
    if (nLeftEnd == -1) nLeftEnd = TEXTURE_QUAD_VERTICES - 1;
    nLeftEndY = g_aTextureQuadVertices[nLeftEnd].nY;
    if (nFirstY == nLeftEndY) {
        do {
            nLeftStart = nLeftEnd;
            nLeftStartY = g_aTextureQuadVertices[nLeftStart].nY;
            nLeftEnd = nLeftStart - 1;
            if (nLeftEnd == -1) nLeftEnd = TEXTURE_QUAD_VERTICES - 1;
            nLeftEndY = g_aTextureQuadVertices[nLeftEnd].nY;
        } while (nLeftStartY == nLeftEndY);
    }
    nRightEnd = nTop + 1;
    if (nRightEnd > TEXTURE_QUAD_VERTICES - 1) nRightEnd = 0;
    nRightEndY = g_aTextureQuadVertices[nRightEnd].nY;
    if (nFirstY == nRightEndY) {
        do {
            nRightStart = nRightEnd;
            nRightStartY = g_aTextureQuadVertices[nRightStart].nY;
            nRightEnd = nRightStart + 1;
            if (nRightEnd > TEXTURE_QUAD_VERTICES - 1) nRightEnd = 0;
            nRightEndY = g_aTextureQuadVertices[nRightEnd].nY;
        } while (nRightEndY == nRightStartY);
    }

    pTexture = g_pQuadQueueNextNode->pTexture;
    nMipY = 0;
    nMipX = 0;
    dwDestinationSize = (DWORD)abs(g_nClipHighY - g_nClipLowY) + 1;
    dwSourceSize = (DWORD)abs(g_pQuadQueueNextNode->nSrcBottom - g_pQuadQueueNextNode->nSrcTop) + 1;
    while (dwDestinationSize < (dwSourceSize >> 1)) {
        if (pTexture->nFrameCount <= ++nMipY) { --nMipY; break; }
        dwSourceSize >>= 1;
    }
    dwDestinationSize = (DWORD)abs(g_nClipHighX - g_nClipLowX) + 1;
    dwSourceSize = (DWORD)abs(g_pQuadQueueNextNode->nSrcRight - g_pQuadQueueNextNode->nSrcLeft) + 1;
    while (dwDestinationSize < (dwSourceSize >> 1)) {
        if (pTexture->nFrameCount <= ++nMipX) { --nMipX; break; }
        dwSourceSize >>= 1;
    }
    if (nMipY > nMipX) nMipY = nMipX;
    nMipY = rr95_race_detail_vehicle_mip(g_pQuadQueueNextNode, pTexture->nWidth, pTexture->nFrameCount, nMipY); if ((unsigned)nMipY >= 31) return; if (nMipY) {
        for (i = 0; i <= TEXTURE_QUAD_VERTICES - 1; ++i) {
            g_aTextureQuadVertices[i].wU >>= nMipY;
            g_aTextureQuadVertices[i].wV >>= nMipY;
        }
#if defined(_WIN64)
        g_pTextureLineSource = rr95_texture_level(pTexture, (unsigned)nMipY); if (!g_pTextureLineSource) return;
#else
        g_pTextureLineSource = (&pTexture->pPixels)[nMipY * DYNAMIC_FRAME_RECORD_DWORDS];
#endif
    } else {
#if defined(_WIN64)
        g_pTextureLineSource = rr95_texture_level(pTexture, 0); if (!g_pTextureLineSource) return;
#else
        g_pTextureLineSource = pTexture->pPixels;
#endif
    }
    g_pfnTextureSpan = rr95_mip_span((pTexture->dwFlags & TEXTURE_ZERO_TRANSPARENT) ? transparent : opaque, pTexture->nWidth, pTexture->nHeight, nMipY);
    if (!g_pfnTextureSpan) return;

    InterpolateTextureEdge(rr95_left_edge, nLeftStart, nLeftEnd, nLeftStartY, nLeftEndY);
    InterpolateTextureEdge(rr95_right_edge, nRightStart, nRightEnd, nRightStartY, nRightEndY);
    nSide = nRightEndY == nLeftEndY ? TEXTURE_EDGES_TIED : (nRightEndY <= nLeftEndY) + 1;
    for (;;) {
        if (nLeftEndY == nLastY && nRightEndY == nLastY) {
            nEndY = g_dwRenderBottom;
            if ((int)nLastY <= nEndY) nEndY = nLastY;
            nStartY = g_dwRenderTop;
            if (nStartY <= (int)nFirstY) nStartY = nFirstY;
            DrawTextureSpans(nStartY, nEndY);
            return;
        }
        if (nSide == TEXTURE_LEFT_EDGE || nSide == TEXTURE_EDGES_TIED) {
            nPrevious = nLeftEnd;
            nStartY = g_aTextureQuadVertices[nPrevious].nY;
            if (--nLeftEnd == -1) nLeftEnd = TEXTURE_QUAD_VERTICES - 1;
            nLeftEndY = g_aTextureQuadVertices[nLeftEnd].nY;
            InterpolateTextureEdge(rr95_left_edge, nPrevious, nLeftEnd, nStartY, nLeftEndY);
        } else if (nSide == TEXTURE_RIGHT_EDGE || nSide == TEXTURE_EDGES_TIED) {
            nPrevious = nRightEnd;
            nStartY = g_aTextureQuadVertices[nPrevious].nY;
            if (++nRightEnd > TEXTURE_QUAD_VERTICES - 1) nRightEnd = 0;
            nRightEndY = g_aTextureQuadVertices[nRightEnd].nY;
            InterpolateTextureEdge(rr95_right_edge, nPrevious, nRightEnd, nStartY, nRightEndY);
        }
        nSide = nRightEndY == nLeftEndY ? TEXTURE_EDGES_TIED : (nRightEndY <= nLeftEndY) + 1;
    }
}

#define EMIT_TEXTURE_ROWS(updates) do { \
    for (nY = nStartY; nY <= nEndY; ++nY) { \
        if (nY >= 0) { pRows[nY].nX = nX; pRows[nY].nU = nU; pRows[nY].nV = nV; } \
        updates; \
    } \
} while (0)

// InterpolateTextureEdge @ 0x004184a0 -- __fastcall(ECX = row buffer, EDX = first
// vertex), stack = last vertex, first scanline, last scanline; RET 12.
// XY are signed words, UV unsigned words. The original IDIV/IMUL/SHRD operations
// first truncate a 16.16 reciprocal, then each product; a direct endpoint divide
// gives different pixels. Negative terminal rows are clamped as unsigned to 479.
// FUNCTION: ROADRASH 0x004184a0
void __fastcall InterpolateTextureEdge(TextureRow *pRows, int nFirst, int nLast, int nStartY, int nEndY)
{
    int nHeight = (int)((DWORD)(nEndY - nStartY) << 16);
    int nX, nU, nV;
    int nReciprocal;
    int nStepX, nStepU, nStepV;
    int nY;

    if (!nHeight) return;
    nX = (int)((DWORD)(int)g_aTextureQuadVertices[nFirst].nX << 16);
    nU = (int)((DWORD)g_aTextureQuadVertices[nFirst].wU << 16);
    nV = (int)((DWORD)g_aTextureQuadVertices[nFirst].wV << 16);
    nReciprocal = FixedDiv(0x10000, nHeight);
    nStepX = FixedMul((int)(((DWORD)(int)g_aTextureQuadVertices[nLast].nX << 16) - nX), nReciprocal);
    nStepU = FixedMul((int)(((DWORD)g_aTextureQuadVertices[nLast].wU << 16) - nU), nReciprocal);
    nStepV = FixedMul((int)(((DWORD)g_aTextureQuadVertices[nLast].wV << 16) - nV), nReciprocal);
    if ((DWORD)nEndY > RR_RACE_MAX_HEIGHT - 1) nEndY = RR_RACE_MAX_HEIGHT - 1;

    if (nStepX) {
        if (nStepU && nStepV) {
            EMIT_TEXTURE_ROWS(nX += nStepX; nU += nStepU; nV += nStepV);
        } else if (nStepU) {
            EMIT_TEXTURE_ROWS(nX += nStepX; nU += nStepU);
        } else {
            EMIT_TEXTURE_ROWS(nX += nStepX; nV += nStepV);
        }
    } else if (nStepU && nStepV) {
        EMIT_TEXTURE_ROWS(nU += nStepU; nV += nStepV);
    } else if (nStepU) {
        EMIT_TEXTURE_ROWS(nU += nStepU);
    } else if (nStepV) {
        EMIT_TEXTURE_ROWS(nV += nStepV);
    } else {
        EMIT_TEXTURE_ROWS((void)0);
    }
}

extern TextureRow g_aTextureRightEdge[TEXTURE_ROW_COUNT];
extern TextureSpanFn g_pfnTextureSpan;
extern TextureRow g_aTextureLeftEdge[TEXTURE_ROW_COUNT];

// DrawTextureSpans @ 0x00418760 -- __fastcall(ECX = first row, EDX = last row).
// Swapped crossings exchange the complete X/U/V records in place. Both UV values
// advance when the left edge is cropped; the final span uses ECX = count, EDX = V
// and stack U/dU/dV.
// FUNCTION: ROADRASH 0x00418760
void __fastcall DrawTextureSpans(int nStartY, int nEndY)
{
    int nY, nReciprocal, nRight, nCount, nWidth;
    TextureRow saved;
    int nStepV, nU, nV, nStepU, nLeft, nSkip;

    for (nY = nStartY; nY <= nEndY; ++nY) {
        nRight = rr95_right_edge[nY].nX >> 16;
        if (nRight > 0) {
            nLeft = rr95_left_edge[nY].nX >> 16;
            if (nRight < nLeft) {
                saved = rr95_left_edge[nY];
                rr95_left_edge[nY] = rr95_right_edge[nY];
                rr95_right_edge[nY] = saved;
                nCount = nLeft;
                nLeft = nRight;
                nRight = nCount;
            }
            nCount = nRight - nLeft;
            if (nLeft < 0) {
                nSkip = -nLeft;
                nLeft = 0;
            } else {
                nWidth = g_dwRenderWidth;
                if (nLeft < nWidth || nRight < nWidth) nSkip = 0;
                else nCount = 0;
            }

            if (nCount) {
                if ((DWORD)nCount >= TEXTURE_RECIPROCAL_COUNT) nReciprocal = 0x10000 / nCount;
                else nReciprocal = g_anReciprocalTable[nCount - 1];
                nU = rr95_left_edge[nY].nU;
                nV = rr95_left_edge[nY].nV;
                nStepU = FixedMul((int)((DWORD)rr95_right_edge[nY].nU - nU), nReciprocal);
                nStepV = FixedMul((int)((DWORD)rr95_right_edge[nY].nV - nV), nReciprocal);
                if (nSkip) {
                    nU += nSkip * nStepU;
                    nV += nSkip * nStepV;
                    nCount -= nSkip;
                }
                if (nCount > (int)g_dwRenderWidth - nLeft) nCount = g_dwRenderWidth - nLeft;
                g_pTexelSpanDest = g_pFrameBuffer + nY * g_dwRenderPitch + nLeft;
                g_pfnTextureSpan(nCount, nV, nU, nStepU, nStepV);
            }
        }
    }
}
