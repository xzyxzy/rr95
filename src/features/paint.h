#ifndef RR95_PAINT_H
#define RR95_PAINT_H

#include <stdint.h>

static inline int rr95_at_least_one(int value)
{
    return value < 1 ? 1 : value;
}

static inline unsigned rr95_scale255(unsigned value, unsigned factor)
{
    unsigned v = value * factor + 128;
    return (v + (v >> 8)) >> 8;
}

static inline void rr95_blend(uint32_t *dst, uint32_t color, unsigned coverage)
{
    unsigned a = coverage == 255 ? color >> 24 : rr95_scale255(color >> 24, coverage);
    if (!a) return;
    if (a == 255) {
        *dst = color | 0xff000000u;
        return;
    }
    unsigned keep = 255 - a, old = *dst;
    unsigned r = rr95_scale255((color >> 16) & 255, a) + rr95_scale255((old >> 16) & 255, keep);
    unsigned g = rr95_scale255((color >> 8) & 255, a) + rr95_scale255((old >> 8) & 255, keep);
    unsigned b = rr95_scale255(color & 255, a) + rr95_scale255(old & 255, keep);
    unsigned alpha = a + rr95_scale255(old >> 24, keep);
    *dst = alpha << 24 | r << 16 | g << 8 | b;
}

#endif
