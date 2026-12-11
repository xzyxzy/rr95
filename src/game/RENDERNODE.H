#ifndef RR_RENDERNODE_H
#define RR_RENDERNODE_H

#include <windows.h>

#define RENDER_NODE_DWORDS 42
#define RESOURCE_MAGIC 0x434c4750

// The eight layout bytes at +0x14 in a PGLC resource head.
struct PglcLayout {
    BYTE bFlags;           /* 0x00, the type in RESOURCE_TYPE_MASK, RESOURCE_HEIGHT_LOD, RESOURCE_LOG_DIMENSIONS */
    BYTE bCellTableIndex;  /* 0x01, the cell table's dword index */
    BYTE bSizeIndex;       /* 0x02, +0x16: a mip resource's dimension pairs' dword index; BindRoadsideSprites and EmitCrossStreetSpriteRun read a size in 16s */
    BYTE bUnused03;        /* 0x03, +0x17, zero in every resource the game ships; nothing reads it */
    BYTE bLastColumn;      /* 0x04, a grid's last column, or a mip resource's last level */
    BYTE bLastRow;         /* 0x05, a grid's last row */
    BYTE bLogWidth;        /* 0x06, log2 of the first column's width */
    BYTE bLogHeight;       /* 0x07, log2 of the first row's height */
};

// The fixed head of a PGLC graphics resource: its chunk size, three offsets the image fixups relocate, then the
// layout bytes. Its tables follow at dword indexes counted from dwMagic: the cell table at
// layout.bCellTableIndex and a mip resource's width and height byte pairs at layout.bSizeIndex.
struct PglcResource {
    DWORD dwMagic;             /* 0x00, RESOURCE_MAGIC */
    DWORD dwSize;              /* 0x04, the chunk's byte size: the CCB chunk that holds the node starts there; nothing reads it */
#if defined(_WIN64)
    struct RenderNode *pNode;              /* 0x08, its RenderNode, an offset from +0x0c until relocated */
    WORD *pPalette;              /* 0x0c, the node's dwPlut, an offset from +0x0c until relocated */
    const DWORD *pPreamble;          /* 0x10, an offset from +0x08 until relocated, to the PRE chunk's PRE0 and PRE1 words, a pair per column; nothing reads it */
    struct PglcLayout layout; struct RR95PglcCell *pCells; BYTE bArchPrefix;  /* 0x14 */
#else
    DWORD dwNode;              /* 0x08, its RenderNode, an offset from +0x0c until relocated */
    DWORD dwPlut;              /* 0x0c, the node's dwPlut, an offset from +0x0c until relocated */
    DWORD dwPreamble;          /* 0x10, an offset from +0x08 until relocated, to the PRE chunk's PRE0 and PRE1 words, a pair per column; nothing reads it */
    struct PglcLayout layout;  /* 0x14 */
#endif
};

// A unit that defines RR_PGLC_RECORDS_ONLY before including this header gets only the two records above.
#ifndef RR_PGLC_RECORDS_ONLY
enum {
    RESOURCE_TYPE_MASK = 0x03,
    RESOURCE_MIPMAP = 1,
    RESOURCE_HEIGHT_LOD = 0x20,
    RESOURCE_LOG_DIMENSIONS = 0x40
};

struct RenderNode *__fastcall EmitFlatColorRect(int *pRect, BYTE bColor);
struct RenderNode *__fastcall EmitFlatColorQuad(POINT *pCorners, BYTE bColor);
void __fastcall SetQuadHorizontalExtent(struct RenderNode *pNode, int *pSpan);
void __fastcall MapNodeToHorizontalQuad(struct RenderNode *pNode, POINT *pCorners);
struct RenderNode *__fastcall PushRenderNode(struct RenderNode *pTemplate);
struct RenderNode *__fastcall AppendMappedQuadNode(struct RenderNode *pTemplate, POINT *pCorners);
struct RenderNode *__fastcall PushHorizontalQuadNode(struct RenderNode *pTemplate, POINT *pCorners);
struct RenderNode *__fastcall PushAxisAlignedNode(struct RenderNode *pTemplate, int *pSpan);
struct RenderNode *__fastcall PrepareResourceNode(struct PglcResource *pResource, int nWidth, int nHeight);
struct RenderNode *__fastcall SelectSpriteMipLevel(struct PglcResource *pResource, int nWidth, int nHeight);
struct RenderNode *__fastcall BindFirstSpriteCell(struct PglcResource *pResource);
struct RenderNode *__fastcall SelectSpriteGridCell(struct PglcResource *pResource, int nWidth, int nHeight);
char __fastcall IsFirstPixelZero(struct RenderNode *pNode);
#endif

#endif
