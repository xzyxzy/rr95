#ifndef RR_SPRITESTATE_H
#define RR_SPRITESTATE_H

// EmitTrackSpriteQuad's sprite state: an entity's fields from pSpriteShape on (RECORDS.H), or a local one.
struct SpriteState {
    struct RenderNode *pShape;  /* 0x000 */
#if defined(_WIN64)
    WORD *pPalette;               /* 0x004, an entity's dwShapePlut */
#else
    DWORD dwPlut;               /* 0x004, an entity's dwShapePlut */
#endif
    POINT ptAnchor;             /* 0x008 */
    DWORD dwFlags;              /* 0x010, the SPRITE_* flags */
    int nAngle;                 /* 0x014 */
};

#endif
