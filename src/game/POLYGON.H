#ifndef POLYGON_H
#define POLYGON_H

#include <windows.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif


// The raster interface needs the quad queue node, not the track records.
#define RR_QUEUE_NODE_ONLY
#include "RENDERREC.H"
#undef RR_QUEUE_NODE_ONLY

// ClipPolygonEdges @ 0x0044ce60 tests these texture-orientation and x-order bits.
#define POLYGON_TEXTURE_ORIENTATION 0x4
#define POLYGON_X_ORDER 0x8

extern struct QuadQueueNode *g_pQuadQueueNextNode;
extern signed char g_abTopEdgeStartCorner[16];
extern signed char g_abTopEdgeStartCornerReversed[16];
// FillFlatColorQuad passes five next-corner tables as literals. These four declarations still supply
// context for the polygon and texture units; the other declaration is now an intervention record.
extern BYTE g_abQuadEdgeNextCorner30[12];
extern BYTE g_abQuadEdgeNextCorner23[12];
extern BYTE g_abQuadEdgeNextCorner12[12];
extern BYTE g_abQuadEdgeNextCorner01[12];

extern DWORD g_dwRenderLeftBound;
extern DWORD g_dwRenderTop;
extern DWORD g_dwRenderWidth;
extern DWORD g_dwRenderBottom;
extern int g_dwRenderPitch;
extern BYTE *g_pFrameBuffer;
extern int g_nClipLowX;
extern int g_nClipLowY;
extern int g_nClipHighX;
extern int g_nClipHighY;

BYTE __fastcall ComputePolygonClipFlags(int *pPoints);
BYTE __fastcall ClipPolygonEdges(int *pPoints, DWORD dwFlags);
void __fastcall FillFlatColorQuad(int *pPoints, BYTE bColor);
void __fastcall FillBuffer(int nCount, BYTE bColor, BYTE *pDestination);

#endif
