#ifndef RR95_COMPAT_SPRITE_WIRE_H
#define RR95_COMPAT_SPRITE_WIRE_H

#include <stddef.h>
#include <stdint.h>

static inline uint32_t rr95_sprite_u32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static inline uint16_t rr95_sprite_u16(const unsigned char *p)
{
    return (uint16_t)(p[0] | (unsigned)p[1] << 8);
}

static inline const unsigned char *rr95_sprite_span(const unsigned char *image, size_t size,
                                                     size_t offset, size_t bytes)
{
    return offset <= size && bytes <= size - offset ? image + offset : NULL;
}

#endif
