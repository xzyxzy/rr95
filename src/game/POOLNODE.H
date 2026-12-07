#ifndef RR_POOLNODE_H
#define RR_POOLNODE_H

// The two ranges of a render node that the pool emitters copy as units. ReserveRenderPoolSlot
// and PushRenderNode copy POOL_NODE_PIXC_BYTES from pixc instead of the triple.
#define POOL_NODE_PIXC_BYTES 20
// nX through nHddy.
#define POOL_NODE_QUAD_BYTES 32
#pragma pack(push, 1)
struct RenderDataPair {
    DWORD adw[2];  /* 0x000 */
};
struct RenderDataTriple {
    DWORD adw[3];  /* 0x000 */
};
#pragma pack(pop)

// A render pool node: RENDERREC.H's RenderNode, with pSource and dwPlut, and dwPixc,
// dwFrameOrResource and dwRemapIndex, grouped for those copies.
struct PoolNode {
    DWORD dwFlags;                 /* 0x000 */
    struct PoolNode *pNext;        /* 0x004, RenderNode's pNext */
    struct RenderDataPair source;  /* 0x008, pSource and dwPlut */
    int nX;                        /* 0x010 */
    int nY;                        /* 0x014 */
    int nHdx;                      /* 0x018 */
    int nHdy;                      /* 0x01c */
    int nVdx;                      /* 0x020 */
    int nVdy;                      /* 0x024 */
    int nHddx;                     /* 0x028 */
    int nHddy;                     /* 0x02c */
    struct RenderDataTriple pixc;  /* 0x030, dwPixc, dwFrameOrResource and dwRemapIndex */
    int nWidth;                    /* 0x03c */
    int nHeight;                   /* 0x040 */
    int aCorners[8];               /* 0x044 */
    BYTE bFlipX;                   /* 0x064 */
    BYTE bFlipY;                   /* 0x065 */
    BYTE bFlatColor;               /* 0x066 */
    BYTE bColor;                   /* 0x067 */
    DWORD adwQueue[16];            /* 0x068, the QuadQueueNode */
};

#endif
