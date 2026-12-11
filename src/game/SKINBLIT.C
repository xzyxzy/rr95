#include "../compat/game_declarations.h"
#include "../compat/opponents_bridge.h"
#include "../compat/upstream_declarations.h"
#include "../compat/punch_shadow_fix_bridge.h"
#include "SKINBLIT.H"

struct BikerFileSlot;
extern struct BikerFileSlot g_aCopFramesBufferAlloc;
extern struct BikerFileSlot g_aShadoCFileAlloc;
extern struct BikerFileSlot g_aShadowFileAlloc;
extern struct BikerFileSlot g_aBobFileSlot;

void ReleaseBikerFrameTables(void);

// LoadBikerFrameTables @ 0x00443610 -- no arguments, success in EAX.
// Failure at any stage releases every already-published allocation.
// FUNCTION: ROADRASH 0x00443610
int LoadBikerFrameTables(void)
{
    int bLoaded;

    bLoaded = ReadBikerSpriteFile("Bob", &g_aBobFileSlot, g_aBobBikerFrames, BIKER_FRAME_COUNT) &&
              ReadBikerSpriteFile("Cop", &g_aCopFramesBufferAlloc, g_aCopFrames, COP_FRAME_COUNT) &&
              ReadBikerSpriteFile("Shadow", &g_aShadowFileAlloc, g_aShadowFrames, BIKER_FRAME_COUNT) &&
              ReadBikerSpriteFile("ShadoC", &g_aShadoCFileAlloc, g_aShadoCFrames, COP_FRAME_COUNT);
    if (!bLoaded) ReleaseBikerFrameTables(); else rr95_punch_shadow_fix(g_aShadowFrames[RR95_PUNCH_SHADOW_FRAME].pPixels, &g_aShadowFrames[RR95_PUNCH_SHADOW_FRAME].nWidth, &g_aShadowFrames[RR95_PUNCH_SHADOW_FRAME].nHeight);
    return bLoaded;
}

#include "POOLEDALLOC.H"

extern BYTE g_bHiResBikers;
extern BYTE g_bPreferVxdAllocation;
char *__fastcall BuildAssetPath(const char *pszPath, const char *pszName, const char *pszExtension);

// A frame table's file: the buffer and its pooled record.
struct BikerFileSlot {
    DWORD *pBuffer;          // 0x00
    struct PooledAlloc alloc; // 0x04
};

extern struct BikerFileSlot g_aCopFramesBufferAlloc;
extern struct BikerFileSlot g_aShadoCFileAlloc;
extern struct BikerFileSlot g_aShadowFileAlloc;
extern struct BikerFileSlot g_aBobFileSlot;

extern char g_szBikerFileExt[];

// ReadBikerSpriteFile @ 0x004436a0 -- __fastcall(ECX = name, EDX = allocation slot),
// stack = frame table, count. High-resolution fallback is path-only: an open/read
// failure does not retry the low-resolution file. Each frame is width, height,
// then width * height index bytes; empty frames publish a null pixel pointer.
// FUNCTION: ROADRASH 0x004436a0
int __fastcall ReadBikerSpriteFile(const char *pszName, struct BikerFileSlot *pAllocation,
                                  BikerFrame *pFrames, int nCount)
{
    int bLoaded = 0;
    char *pszPath;
    HANDLE hFile;
    DWORD nSize;
    DWORD nRead;
    BYTE *pSource;
    int nPixels;

    pszPath = g_bHiResBikers ? BuildAssetPath("Data/Bikers/Hi", pszName, g_szBikerFileExt) : 0;
    if (pszPath || (pszPath = BuildAssetPath("Data/Bikers/Lo", pszName, g_szBikerFileExt))) {
        hFile = CreateFile(pszPath, GENERIC_READ, 0, 0, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, 0);
        if (hFile != INVALID_HANDLE_VALUE) {
            nSize = GetFileSize(hFile, 0);
            AllocPooledBuffer(nSize, g_bPreferVxdAllocation, &pAllocation->pBuffer, &pAllocation->alloc);
            pSource = (BYTE *)pAllocation->pBuffer;
            if (pSource && ReadFile(hFile, pSource, nSize, &nRead, 0) && nRead == nSize) {
                for (; nCount; --nCount) {
                    pFrames->nWidth = *pSource++;
                    pFrames->nHeight = *pSource++;
                    nPixels = pFrames->nWidth * pFrames->nHeight;
                    if (nPixels) {
                        pFrames->pPixels = pSource;
                        pSource += nPixels;
                    } else pFrames->pPixels = 0;
                    ++pFrames;
                }
                bLoaded = 1;
            }
            CloseHandle(hFile);
        }
    }
    return bLoaded;
}

// ReleaseBikerFrameTables @ 0x004437a0 -- no arguments, declared __cdecl.
// Retail order is slots 0x80, 0x90, 0x70, 0xa0; each output pointer is cleared
// before its record is freed, and the last free is a tail JMP.
// FUNCTION: ROADRASH 0x004437a0
void ReleaseBikerFrameTables(void)
{
    if (g_aShadoCFileAlloc.pBuffer) {
        g_aShadoCFileAlloc.pBuffer = 0;
        FreePooledBuffer(&g_aShadoCFileAlloc.alloc);
    }
    if (g_aShadowFileAlloc.pBuffer) {
        g_aShadowFileAlloc.pBuffer = 0;
        FreePooledBuffer(&g_aShadowFileAlloc.alloc);
    }
    if (g_aCopFramesBufferAlloc.pBuffer) {
        g_aCopFramesBufferAlloc.pBuffer = 0;
        FreePooledBuffer(&g_aCopFramesBufferAlloc.alloc);
    }
    if (g_aBobFileSlot.pBuffer) {
        g_aBobFileSlot.pBuffer = 0;
        FreePooledBuffer(&g_aBobFileSlot.alloc);
    }
}

#include "SKINTAB.H"
#include "RENDERREC.H"

#include "RESULT.H"
#include "DYNFRAME.H"

// The row stride of the texture a skin is copied into.
#define SKIN_TEXTURE_PITCH 0x100

extern BikerFrame g_aShadowFrames[BIKER_FRAME_COUNT];
extern BikerFrame g_aBobBikerFrames[BIKER_FRAME_COUNT];
extern BikerFrame g_aShadoCFrames[BIKER_FRAME_COUNT];
extern BikerFrame g_aCopFrames[COP_FRAME_COUNT];

// BlitRemappedSkinBitmap @ 0x00443820 -- __fastcall(ECX = quad queue node).
// Ordinary riders use a 256-entry palette map; cop and shadow sprites copy their
// indices unchanged. The destination texture always has a 256-byte row stride.
// FUNCTION: ROADRASH 0x00443820
void __fastcall BlitRemappedSkinBitmap(struct QuadQueueNode *pQuad)
{
    struct QuadQueueNode *pNode = pQuad;
    int nFrame = pNode->nFrame;
    int nSprite = pNode->bIndex;
    BikerFrame *pFrame;
    BYTE *pSource;
    BYTE *pRow;
    BYTE *pDestination;
    BYTE *pRemap;
    int nRows;
    int nColumns;

    if (nSprite < g_nMaxRacerCount - 1 || rr95_opponents_paint_row(nSprite)) {
        pFrame = &g_aBobBikerFrames[nFrame];
        pSource = pFrame->pPixels;
        pRow = ((struct DynamicFrame *)pNode->pTexture)->pPixels;
        pRemap = nSprite < g_nMaxRacerCount - 1 ? g_abRiderSkinRemap[nSprite] : rr95_opponents_paint_row(nSprite);
        pNode->nSrcLeft = pNode->nSrcTop = 0;
        pNode->nSrcRight = pFrame->nWidth;
        pNode->nSrcBottom = pFrame->nHeight;
        for (nRows = pFrame->nHeight; nRows; --nRows) {
            pDestination = pRow;
            for (nColumns = pFrame->nWidth; nColumns; --nColumns) {
                *pDestination++ = pRemap[*pSource++];
            }
            pRow += SKIN_TEXTURE_PITCH;
        }
    } else {
        if (nSprite == BIKER_SPRITE_COP) pFrame = &g_aCopFrames[nFrame];
        else if (nSprite == BIKER_SPRITE_COP_SHADOW) pFrame = &g_aShadoCFrames[nFrame];
        else if (nSprite == BIKER_SPRITE_SHADOW) pFrame = &g_aShadowFrames[nFrame];
        else pFrame = 0;
        if (pFrame) {
            pSource = pFrame->pPixels;
            pRow = ((struct DynamicFrame *)pNode->pTexture)->pPixels;
            pNode->nSrcLeft = pNode->nSrcTop = 0;
            pNode->nSrcRight = pFrame->nWidth;
            pNode->nSrcBottom = pFrame->nHeight;
            for (nRows = pFrame->nHeight; nRows; --nRows) {
                pDestination = pRow;
                for (nColumns = pFrame->nWidth; nColumns; --nColumns) {
                    *pDestination++ = *pSource++;
                }
                pRow += SKIN_TEXTURE_PITCH;
            }
        }
    }
}
