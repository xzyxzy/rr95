#ifndef SKINBLIT_H
#define SKINBLIT_H

#include <windows.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

#pragma pack(push, 1)
typedef struct BikerFrame {
    BYTE *pPixels; // 0x00
    BYTE nWidth; // 0x04
    BYTE nHeight; // 0x05
    BYTE _pad06[0x08 - 0x06]; // 0x06
} BikerFrame;
#pragma pack(pop)
#if defined(_WIN64)
STATIC_ASSERT(sizeof(BikerFrame) == 0xc, BikerFrameSize);
#else
STATIC_ASSERT(sizeof(BikerFrame) == 8, BikerFrameSize);
#endif

enum BikerSpriteId {
    BIKER_SPRITE_COP = 222,
    BIKER_SPRITE_COP_SHADOW = 223,
    BIKER_SPRITE_SHADOW = 224,
    BIKER_FRAME_COUNT = 326,
    COP_FRAME_COUNT = 45
};

extern BYTE g_abRiderSkinRemap[15][256];
extern BikerFrame g_aShadowFrames[BIKER_FRAME_COUNT];
extern BikerFrame g_aBobBikerFrames[BIKER_FRAME_COUNT];
extern BikerFrame g_aShadoCFrames[BIKER_FRAME_COUNT];
extern BikerFrame g_aCopFrames[COP_FRAME_COUNT];
struct QuadQueueNode;
// BlitRemappedSkinBitmap @ 0x00443820 -- __fastcall(ECX = quad queue node).
void __fastcall BlitRemappedSkinBitmap(struct QuadQueueNode *);

#endif
