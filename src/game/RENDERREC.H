// POLYGON.H defines RR_QUEUE_NODE_ONLY to get only the quad queue node.
#ifndef RR_QUEUE_NODE
#define RR_QUEUE_NODE
struct QuadQueueNode {
    struct QuadQueueNode *pNext;  /* 0x000 */
    void *pTexture;               /* 0x004, a DYNFRAME.H struct DynamicFrame */
    int nSrcLeft;                 /* 0x008 */
    int nSrcTop;                  /* 0x00c */
    int nSrcRight;                /* 0x010 */
    int nSrcBottom;               /* 0x014 */
    int aPoints[8];               /* 0x018 */
    int nFrame;                   /* 0x038 */
    BYTE bIndex;                  /* 0x03c */
    BYTE bFlipX;                  /* 0x03d */
    BYTE bFlipY;                  /* 0x03e */
    BYTE bPad3F;                  /* 0x03f */
};
#endif

// A unit that cannot afford the whole header defines RR_RENDERREC_TILES_ONLY to get only what ends at RingSegment.
#if !defined(RR_RENDERREC_TILES) && !defined(RR_QUEUE_NODE_ONLY)
#define RR_RENDERREC_TILES

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

// The render slots. BuildWorldRenderList fills all but the last, which only gives the last filled slot a pSlot[1]:
// that slot's visibility test reads its first view's nScreenY, never set and so zero.
#define RENDER_SLOT_COUNT 34
// A road has two sides, and each side of a tile's profile three points.
#define ROAD_SIDE_COUNT 2
#define PROFILE_POINTS_PER_SIDE 3
// A bucket's event art, by the group and column GetMafGroupLeaf takes.
#define ARCH_SHAPE_GROUPS 2
#define ARCH_SHAPE_COLUMNS 3
// A RenderNode's nWidth or nHeight: a nonnegative field holds a 9-bit size, a negative one a
// power-of-two exponent. Retail rereads the field at each use, as the macro does.
#define CEL_SIZE(n) ((n) >= 0 ? (n) & 0x1ff : 1 << ((n) & 31))
// Screen positions in 16.16 pixels, for units that declare g_nViewWidth and g_nViewHeight: the
// projection's center column and horizon row, and the screen's right edge and bottom.
#define VIEW_CENTER_X ((g_nViewWidth & ~1) * 0x8000)
#define VIEW_HORIZON_Y 0x5a0000
#define VIEW_RIGHT_X (g_nViewWidth << 16)
#define VIEW_BOTTOM_Y (g_nViewHeight << 16)
// Snaps a 16.16 screen position down to a quarter pixel.
#define VIEW_GRID_MASK ~0x3fff
// g_anPerspectiveScale's index for a depth: one entry per two depth units.
#define PERSPECTIVE_INDEX(d) (((d) & ~1U) >> 1)
// EmitEdgeFacePair's last argument: below zero the per-side edge sprites, else the event art.
#define EDGE_FACE_EDGE_SPRITES (-1)
#define EDGE_FACE_EVENT_ART 0
// An edge block nearer than these depths is cut into more strips (EmitHillBands, EmitEdgeBlockQuads).
#define STRIP_LOD_FAR_DEPTH 0x3d2
#define STRIP_LOD_MID_DEPTH 0x1d2

struct TileHazard {
    BYTE bShape;     /* 0x000 */
    BYTE bFlags;     /* 0x001 */
    BYTE bKind;      /* 0x002 */
    BYTE bBoxCount;  /* 0x003 */
    int *pBoxes;     /* 0x004 */
    int nLane;       /* 0x008 */
    int nHeight;     /* 0x00c */
};

struct SceneryList {
    BYTE bCount;         /* 0x000 */
    BYTE bBoxCount;      /* 0x001 */
    BYTE bSize;          /* 0x002 */
    BYTE bShape;         /* 0x003 */
    BYTE bFlags;         /* 0x004 */
    BYTE abPad05[3];     /* 0x005 */
    int *pBoxes;         /* 0x008 */
    int anLane[8];       /* 0x00c */
    int anHeight[8];     /* 0x02c */
    DWORD dwFrameFlags;  /* 0x04c */
    int *pFrameData;     /* 0x050 */
};

struct RoadTile {
    void *pNode;                   /* 0x000, the road node it was laid from, TILENODE.H's struct TileNode */
    int nNodePosition;             /* 0x004, its 8.8 position in pNode, whole tiles */
    struct RoadTile *apNext[4];    /* 0x008 */
    struct RoadTile *apPrev[4];    /* 0x018 */
    struct RingSegment *pSegment;  /* 0x028 */
    int nRightWidth;               /* 0x02c, in 8.8 lanes of 250 units, right of nCenter */
    int nLeftWidth;                /* 0x030, in 8.8 lanes, left of nCenter */
    BYTE bRightLanes;              /* 0x034, nRightWidth rounded up to whole lanes */
    BYTE bLeftLanes;               /* 0x035, nLeftWidth rounded up */
    BYTE bLaneFlags;               /* 0x036, 1 and 2 the branches it is on, 4 and 8 the ones abBranch[0] and [1] name, 0x20 this level's finish; a single-road tile is 7 */
    BYTE bEventFlags;              /* 0x037, GetEventFlags' low byte */
    BYTE bEventType;               /* 0x038, the RSEC event's type plus one */
    BYTE bEventParam;              /* 0x039, its bParam0 */
    signed char bRailInset;        /* 0x03a, its bParam1, a railed section's inset */
    BYTE bRailFlags;               /* 0x03b, its bParam2, a railed section's rail sides and height */
    BYTE bShape;                   /* 0x03c */
    BYTE bHazardCount;             /* 0x03d */
    BYTE abPad3E[2];               /* 0x03e */
    struct TileHazard aHazard[2];  /* 0x040 */
    struct SceneryList scenery;    /* 0x060, the RROB placements PlaceTileScenery lays on the tile */
    int nCurveAngle;               /* 0x0b4 */
    int nCurve;                    /* 0x0b8 */
    int nGrade;                    /* 0x0bc */
    int nElevation;                /* 0x0c0 */
    int nRoadWidth;                /* 0x0c4 */
    int nGradeAngle;               /* 0x0c8 */
    int nCenter;                   /* 0x0cc */
    int nLaneLeft;                 /* 0x0d0 */
    int nLaneRight;                /* 0x0d4 */
    int nSeamLaneLeft;             /* 0x0d8 */
    int nSeamLaneRight;            /* 0x0dc */
    int anRoadEdge[2];             /* 0x0e0 */
    int anOuterEdge[ROAD_SIDE_COUNT]; /* 0x0e8 */
    POINT aptProfile[ROAD_SIDE_COUNT * PROFILE_POINTS_PER_SIDE]; /* 0x0f0 */
    int anBandShade[6];            /* 0x120 */
    int anShoulderWidth[2];        /* 0x138 */
    int anShoulderHeight[2];       /* 0x140 */
    BYTE abSideSprite[2];          /* 0x148 */
    BYTE abEdgeSprite[2];          /* 0x14a */
    int anBank[2][3];              /* 0x14c */
};

// The g_pSegmentTable slot of a track position: a segment spans 0x100 positions, and the ring of
// TILE_RING_COUNT (128) segments wraps.
#define TILE_RING_INDEX(nPosition) (((nPosition) & 0x7f00) >> 8)
struct RingSegment {
    struct RingSegment *pNext;    /* 0x000 */
    struct RingSegment *pPrev;    /* 0x004 */
    int nPosition;                /* 0x008 */
    struct RoadTile *apTiles[4];  /* 0x00c, &aTiles[0] and [1], then the tiles of the branches abBranch[0] and [1] name; all four &aTiles[0] on a single road */
    BYTE bBranchCount;            /* 0x01c, the strip's nChannels: 2 from a split until past its span with the branch latched and through a merge's span, else 1 */
    signed char bChannel;         /* 0x01d, the strip's nActive */
    signed char bForkDepth;       /* 0x01e, the strip's nForkDepth, clamped at -128 */
    signed char bHillBandsA;      /* 0x01f */
    signed char bHillBandsB;      /* 0x020 */
    BYTE abPad21[3];              /* 0x021 */
    int nBranchGap;               /* 0x024, the strip's nBranchGap */
    int nBranchSpread;            /* 0x028, the strip's nBranchSpread */
    int nForkEvent;               /* 0x02c, the strip's bForkEvent, a FORK_EVENT_*; -1 until bound */
    struct RoadTile aTiles[2];    /* 0x030, one tile per branch */
};

#endif

#if !defined(RR_RENDERREC_H) && !defined(RR_QUEUE_NODE_ONLY) && !defined(RR_RENDERREC_TILES_ONLY)
#define RR_RENDERREC_H

struct RenderBucket {
    int nKey;                  /* 0x000 */
#if defined(_WIN64)
    BYTE abRootFallback[2]; ULONGLONG qwArtEpoch;                  /* 0x000 */
#endif
    void *apRowShape[6];       /* 0x004, PGLC resources (RENDERNODE.H), as are the two below */
    void *apLeafShape[4][2];   /* 0x01c */
    void *apArchShape[ARCH_SHAPE_GROUPS * ARCH_SHAPE_COLUMNS]; /* 0x03c */
    DWORD dwUnused54;          /* 0x054, InitializeRenderSlots clears it in the template, which SetupTileView copies over a rebound bucket; nothing reads it */
    void *pSceneryShape;       /* 0x058, an ANIMREC.H struct AnimShape */
    DWORD adwUnused5C[2];      /* 0x05c, cleared and copied the same way; nothing reads it */
    void *pSceneryRecord;      /* 0x064, an ANIMREC.H struct ShapeFrame */
    void *apHazardShape[2];    /* 0x068, the AnimShapes EmitTileHazards resolves for aHazard[0] and [1] */
    DWORD adwUnused70[2];      /* 0x070, cleared and copied the same way; nothing reads it */
    void *apHazardCache[6];    /* 0x078, [0] and [3] the two hazards' ShapeFrames; [4] and [5], AnimShapes read by DrawRiderSpriteAndHazardEffect, are only ever zeroed */
};

struct TileView {
    struct TileView *apNext[2];    /* 0x000 */
    struct RenderSlot *pOwner;     /* 0x008 */
    struct RoadTile *pTile;        /* 0x00c */
    int nWorldX;                   /* 0x010 */
    int nWorldY;                   /* 0x014 */
    int nDepth;                    /* 0x018 */
    int nHeading;                  /* 0x01c */
    int nScale;                    /* 0x020 */
    int nLaneScale;                /* 0x024 */
    int nFarY;                     /* 0x028 */
    int nFarUnused;                /* 0x02c, never read; its one store is BuildWorldRenderList copying nNearUnused here with the rest of the edge */
    int nFarLeftX;                 /* 0x030 */
    int nFarRightX;                /* 0x034 */
    int nNearY;                    /* 0x038 */
    int nNearUnused;               /* 0x03c, never set, so zero; only that copy reads it */
    int nNearLeftX;                /* 0x040 */
    int nNearRightX;               /* 0x044 */
    int nScreenX;                  /* 0x048 */
    int nScreenY;                  /* 0x04c */
    POINT aptRoadEdge[ROAD_SIDE_COUNT];  /* 0x050 */
    POINT aptOuterEdge[ROAD_SIDE_COUNT]; /* 0x060 */
    POINT aptProfile[ROAD_SIDE_COUNT * PROFILE_POINTS_PER_SIDE]; /* 0x070 */
    POINT aptCrossCorner[2];       /* 0x0a0 */
    int nScreenElevation;          /* 0x0b0 */
    POINT aptArch[6];              /* 0x0b4 */
    int anUnusedE4[4];             /* 0x0e4, never read or written */
    POINT ptWallTop;               /* 0x0f4 */
    struct RenderBucket *pBucket;  /* 0x0fc */
    BYTE bVisible;                 /* 0x100 */
    BYTE abPad101[3];              /* 0x101 */
};

struct RenderSlot {
    struct RingSegment *pSegment;   /* 0x000 */
    int nBranchCount;               /* 0x004, its segment's bBranchCount */
    int nTile;                      /* 0x008 */
    BYTE bVisible;                  /* 0x00c */
    BYTE abPad0D[3];                /* 0x00d */
    int nClipY;                     /* 0x010 */
    struct TileView *apViews[2];    /* 0x014 */
    struct TileView aViews[2];      /* 0x01c */
};

struct RenderContext {
    int nStepY;                     /* 0x000 */
    int nWorldY;                    /* 0x004 */
    int nStepX;                     /* 0x008 */
    int nWorldX;                    /* 0x00c */
    int nDepth;                     /* 0x010 */
    int nCameraX;                   /* 0x014 */
    int nCameraY;                   /* 0x018 */
    int nMaxY;                      /* 0x01c */
    struct TileView *pPrevLeft;     /* 0x020 */
    struct TileView *pPrevRight;    /* 0x024 */
};

struct RenderNode {
    DWORD dwFlags;               /* 0x000 */
#if defined(_WIN64)
    DWORD dwPaletteCount;               /* 0x000 */
#endif
    struct RenderNode *pNext;    /* 0x004 */
    DWORD *pSource;              /* 0x008 */
#if defined(_WIN64)
    WORD *pPalette;                /* 0x00c */
#else
    DWORD dwPlut;                /* 0x00c */
#endif
    int nX;                      /* 0x010 */
    int nY;                      /* 0x014 */
    int nHdx;                    /* 0x018 */
    int nHdy;                    /* 0x01c */
    int nVdx;                    /* 0x020 */
    int nVdy;                    /* 0x024 */
    int nHddx;                   /* 0x028 */
    int nHddy;                   /* 0x02c */
    DWORD dwPixc;                /* 0x030 */
#if defined(_WIN64)
    DWORD dwFrameIndex;     /* 0x034, frame index on a shape template; owning resource on a sprite node */
#else
    DWORD dwFrameOrResource;     /* 0x034, frame index on a shape template; owning resource on a sprite node */
#endif
    DWORD dwRemapIndex;          /* 0x038, remap page on a biker-sheet node (pSource is g_pBikerSheetSentinel) */
    int nWidth;                  /* 0x03c */
    int nHeight;                 /* 0x040 */
    int aCorners[8];             /* 0x044 */
    BYTE bFlipX;                 /* 0x064 */
    BYTE bFlipY;                 /* 0x065 */
    BYTE bFlatColor;             /* 0x066 */
    BYTE bColor;                 /* 0x067 */
#if defined(_WIN64)
    struct PglcResource *pResource; struct QuadQueueNode queue;  /* 0x068 */
#else
    struct QuadQueueNode queue;  /* 0x068 */
#endif
};

struct EdgeBlock {
    int nSide;                     /* 0x000 */
    int nDepth;                    /* 0x004 */
    int nLimitY;                   /* 0x008 */
    POINT ptEdge0Top;              /* 0x00c */
    POINT ptEdge1Top;              /* 0x014 */
    POINT ptEdge1Bottom;           /* 0x01c */
    POINT ptEdge0Bottom;           /* 0x024 */
    struct RenderNode *pTemplate;  /* 0x02c */
    POINT *pCorners;               /* 0x030 */
    BYTE bInset;                   /* 0x034 */
    BYTE abPad35[3];               /* 0x035 */
};

#endif
