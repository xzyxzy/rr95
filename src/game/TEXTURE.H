#ifndef TEXTURE_H
#define TEXTURE_H

#include "POLYGON.H"

#pragma pack(push, 1)
typedef struct TextureVertex {
    short nX; // 0x00
    short nY; // 0x02
    WORD wU; // 0x04
    WORD wV; // 0x06
} TextureVertex;

typedef struct TextureRow {
    int nX; // 0x00, signed 16.16
    int nU; // 0x04, wrapping 16.16
    int nV; // 0x08, wrapping 16.16
} TextureRow;
#pragma pack(pop)
STATIC_ASSERT(sizeof(TextureVertex) == 8, TextureVertexSize);
STATIC_ASSERT(sizeof(TextureRow) == 12, TextureRowSize);

enum TextureRenderFlags {
    TEXTURE_ZERO_TRANSPARENT = 0x2,
    TEXTURE_REMAP_SKIN = 0x2000,
    TEXTURE_FLAT_NODE = 0x10,
    TEXTURE_ROW_COUNT = 480,
    TEXTURE_RECIPROCAL_COUNT = 640
};

typedef void (__fastcall *TextureSpanFn)(int nCount, DWORD dwV, DWORD dwU,
                                        DWORD dwStepU, DWORD dwStepV);
extern BYTE *g_pTextureLineSource;
#define TEXTURE_QUAD_VERTICES 4
extern TextureVertex g_aTextureQuadVertices[TEXTURE_QUAD_VERTICES];
extern BYTE *g_pTexelSpanDest;
extern TextureRow g_aTextureRightEdge[TEXTURE_ROW_COUNT];
extern TextureRow g_aTextureLeftEdge[TEXTURE_ROW_COUNT];
extern TextureSpanFn g_pfnTextureSpan;
extern int g_anReciprocalTable[TEXTURE_RECIPROCAL_COUNT];
extern BYTE g_abFloorLog2[257];
extern DWORD g_dwRaceLoopActive;
extern BYTE g_bBackBufferDDLocked;
extern DWORD g_dwFlatPolygonMask;

void __fastcall InterpolateTextureEdge(TextureRow *pRows, int nFirst, int nLast,
                                       int nStartY, int nEndY);
void __fastcall DrawTextureSpans(int nStartY, int nEndY);
void DrawTexturedQuad(void);
DWORD RasterizeQuadQueue(void);

void __fastcall BlitOpaqueTextureSpanPitch1(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitOpaqueTextureSpanPitch2(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitOpaqueTextureSpanPitch4(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitOpaqueTextureSpanPitch8(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitOpaqueTextureSpanPitch16(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitOpaqueTextureSpanPitch32(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitOpaqueTextureSpanPitch64(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitOpaqueTextureSpanPitch128(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitOpaqueTextureSpanPitch256(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitTransparentTextureSpanPitch1(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitTransparentTextureSpanPitch2(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitTransparentTextureSpanPitch4(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitTransparentTextureSpanPitch8(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitTransparentTextureSpanPitch16(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitTransparentTextureSpanPitch32(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitTransparentTextureSpanPitch64(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitTransparentTextureSpanPitch128(int, DWORD, DWORD, DWORD, DWORD);
void __fastcall BlitTransparentTextureSpanPitch256(int, DWORD, DWORD, DWORD, DWORD);

#endif
