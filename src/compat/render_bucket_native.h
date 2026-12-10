#ifndef RR95_RENDER_BUCKET_NATIVE_H
#define RR95_RENDER_BUCKET_NATIVE_H

#include <windows.h>
#include "RENDERREC.H"

int GetRandomInt(void);

static inline unsigned rr95_roadside_root_index(BYTE *choice)
{
    /* Zero means unchosen, so root entry zero can be remembered too. */
    if (!*choice) *choice = (BYTE)(1 + (GetRandomInt() & 3));
    return *choice - 1u;
}

static inline int rr95_rebind_art_bucket(struct RenderBucket *bucket, const struct RenderBucket *empty,
                                        int tile, ULONGLONG epoch)
{
    int same_tile = bucket->nKey == tile;
    if (bucket->qwArtEpoch == epoch && (same_tile || bucket->nKey < 0)) return 0;
    /* Bank changes invalidate borrowed pointers, not the tile's random choices. */
    BYTE left = same_tile ? bucket->abRootFallback[0] : 0;
    BYTE right = same_tile ? bucket->abRootFallback[1] : 0;
    *bucket = *empty;
    bucket->nKey = tile;
    bucket->qwArtEpoch = epoch;
    bucket->abRootFallback[0] = left;
    bucket->abRootFallback[1] = right;
    return 1;
}

#endif
