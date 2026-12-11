#ifndef RR_ANIMREC_H
#define RR_ANIMREC_H

// One frame of an animation shape: its render node, cel data, anchor, collision boxes and size.
struct ShapeFrame {
    struct RenderNode *pNode;  /* 0x000 */
    DWORD *pSource;            /* 0x004 */
    POINT *pAnchor;            /* 0x008 */
    int *pBoxes;               /* 0x00c */
    int nBoxCount;             /* 0x010 */
    int nWidth;                /* 0x014 */
    int nHeight;               /* 0x018 */
};

// A CEL or PLUT chunk's head, ahead of its render node template or palette, and the frame count's index in pFrameInfo.
#define SHAPE_CHUNK_HEAD_BYTES 12
#define SHAPE_INFO_FRAME_COUNT 4

// An RRAN animation shape chunk: a header the size of one frame, then the frames.
#if defined(_WIN64)
struct AnimShape; struct LegacyAnimShape {
#else
struct AnimShape {
#endif
    DWORD dwTag;                   /* 0x000 */
    int nSize;                     /* 0x004 */
    int *pFrameInfo;               /* 0x008, frame count at [SHAPE_INFO_FRAME_COUNT] */
    BYTE *pCelChunk;               /* 0x00c, render node template after its head */
    BYTE *pPlutChunk;              /* 0x010, palette after its head */
    DWORD adwFramesHead[2];        /* 0x014, the 'RRFD' chunk head over aFrames, its tag and size; the tag ends FixupDataPointers' offset list */
    struct ShapeFrame aFrames[1];  /* 0x01c */
};

#ifndef RR_ANIM_SHAPES_ONLY
// One cel of an animation group.
struct AnimCel {
    short nUnk00;       /* 0x000 */
    short nShapeFrame;  /* 0x002, its AnimShape frame, one-based */
    BYTE abUnk04[24];   /* 0x004 */
};

// A group of a CANS chunk: the head, then its cels.
struct AnimGroup {
    int nId;                  /* 0x000, its index, one-based */
    int nCelCount;            /* 0x004 */
    int nDuration;            /* 0x008, in units of 20 per tick */
    int nUnk0C;               /* 0x00c */
    struct AnimCel aCels[1];  /* 0x010 */
};

// A row of a CANS chunk's identifier directory.
struct AnimEntry {
    int nId;          /* 0x000 */
    int anUnk04[3];   /* 0x004 */
};
#endif

#endif
