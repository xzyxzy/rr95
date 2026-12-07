#ifndef RR95_MIP_DIMENSIONS_H
#define RR95_MIP_DIMENSIONS_H

#include <windows.h>
#include "DYNFRAME.H"

/* Some Sierra mipmaps give only the axis used to select the level. The
   other byte is 0xff, not a shift count. Use the selected frame's rectangle
   without changing the bytes used as level thresholds. */
static inline unsigned rr95_mip_extent(unsigned exponent, const void *source, int height)
{
    if (exponent < 10) return 1u << exponent;
    const struct DynamicFrame *frame = source;
    if (frame && frame->dwMagic == DYNAMIC_FRAME_MAGIC) {
        int size = height ? frame->nBottom - frame->nTop + 1 : frame->nRight - frame->nLeft + 1;
        if (size > 0 && size < 1024) return (unsigned)size;
    }
    return 1;
}

#endif
