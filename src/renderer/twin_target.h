#ifndef RR95_RENDERER_TWIN_TARGET_H
#define RR95_RENDERER_TWIN_TARGET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* What last wrote a twin pixel, kept in the twin's top byte. */
typedef enum RRTwinTag {
    RR_TWIN_TAG_NONE = 0,
    RR_TWIN_TAG_SKY,
    RR_TWIN_TAG_ROAD,
    RR_TWIN_TAG_SCENERY,
    RR_TWIN_TAG_SPRITE,
    RR_TWIN_TAG_RIDER,
    RR_TWIN_TAG_SHADOW,
    RR_TWIN_TAG_HUD,
    RR_TWIN_TAG_TEXT,
    RR_TWIN_TAG_CLOUD,
    RR_TWIN_TAG_FRAME,
    RR_TWIN_TAG_FILL,
    RR_TWIN_TAG_COPY,
    RR_TWIN_TAG_SYNC,
    RR_TWIN_TAG_SHADE,
    RR_TWIN_TAG_LIVERY,
    RR_TWIN_TAG_COUNT
} RRTwinTag;

#define RR_TWIN_PIXEL(lut, index, tag) ((lut)[(uint8_t)(index)] | (uint32_t)(tag) << 24)

/* The 3DO's see-through shadow: half the color underneath plus (4, 12, 20), per channel, clamped. */
static inline uint32_t rr_twin_shade(uint32_t pixel)
{
    uint32_t r = ((pixel >> 16) & 0xffu) / 2u + 4u, g = ((pixel >> 8) & 0xffu) / 2u + 12u, b = (pixel & 0xffu) / 2u + 20u;
    return (r < 255u ? r : 255u) << 16 | (g < 255u ? g : 255u) << 8 | (b < 255u ? b : 255u);
}

/*
 * A see-through shadow pixel, as the frame check records it beside the twin: the 8-bit index under
 * the first shadow, the 8-bit index the shadow table left, and how many shadows darkened it. With
 * RR_TWIN_SIDE_TRUE, under is the unpainted frame index of a true-color rider pixel instead, and a
 * RR_TWIN_TAG_LIVERY pixel records that index with depth 0 and the 8-bit index its paint row gave.
 */
#define RR_TWIN_SIDE(under, after, depth) ((uint32_t)(uint8_t)(under) | (uint32_t)(uint8_t)(after) << 8 | (uint32_t)(depth) << 16)
#define RR_TWIN_SIDE_UNDER(side) ((uint8_t)(side))
#define RR_TWIN_SIDE_AFTER(side) ((uint8_t)((side) >> 8))
#define RR_TWIN_SIDE_DEPTH(side) (((side) >> 16) & 0x7fffu)
#define RR_TWIN_SIDE_TRUE UINT32_C(0x80000000)

/*
 * A rider quad drawn in true colors: texels from base for bytes, the unpainted frame index of each texel in
 * origin at the same offset, the 8-bit paint row the texture was made with, and the color of each frame index
 * as RR_TWIN_TRUE | 0xRRGGBB, or 0 where the palette color stays.
 */
typedef struct RRTwinPaint {
    const uint8_t *base;
    size_t bytes;
    const uint8_t *origin;
    const uint8_t *remap;
    const uint32_t *colors;
} RRTwinPaint;

#define RR_TWIN_TRUE UINT32_C(0x01000000)

/* The true colors of the rider pixels in the frames being drawn, for the frame check; NULL when there are none. */
extern const uint32_t *rr_twin_true_colors;

/*
 * The locked indexed surface the race doors draw into. base is logical row zero of the 8-bit
 * pixels; the twin has the same pitch in pixels, so a pixel's twin sits at the same offset and an
 * 8-bit address needs no division to find it. lut maps an index to its reference color as
 * 0x00RRGGBB. quad_tag, when set, names the textured quad being drawn. side, only under the frame
 * check, has one RR_TWIN_SIDE word per twin pixel at the same offset.
 */
typedef struct RRTwinTarget {
    uint8_t *base;
    size_t bytes;
    int32_t pitch;
    uint32_t *twin;
    const uint32_t *lut;
    uint8_t quad_tag;
    uint32_t *side;
    const RRTwinPaint *paint;
} RRTwinTarget;

extern RRTwinTarget rr_twin_target;

/* The twin run for count 8-bit pixels from pixel, or NULL unless all of them lie inside the target. */
static inline uint32_t *rr_twin_run(const void *pixel, uint32_t count)
{
    const RRTwinTarget *target = &rr_twin_target;
    if (!target->twin || (const uint8_t *)pixel < target->base) return NULL;
    size_t offset = (size_t)((const uint8_t *)pixel - target->base);
    if (offset >= target->bytes || count > target->bytes - offset) return NULL;
    return target->twin + offset;
}

static inline uint32_t *rr_twin_at(const void *pixel)
{
    return rr_twin_run(pixel, 1);
}

static inline uint32_t *rr_twin_side_of(const uint32_t *twin)
{
    return rr_twin_target.side && twin ? rr_twin_target.side + (twin - rr_twin_target.twin) : NULL;
}

/* Darkens one 8-bit pixel through the palette shadow table and its twin pixel by the 3DO rule. */
static inline void rr_twin_shade_pixel(uint8_t *pixel, const uint8_t *table, uint32_t *twin, uint32_t *side)
{
    uint8_t under = *pixel, after = table[under];
    *pixel = after;
    if (!twin) return;
    uint32_t old = *twin;
    if (side) {
        uint32_t record = *side, depth = 1, flag = 0, tag = old >> 24;
        if ((tag == RR_TWIN_TAG_SHADE || tag == RR_TWIN_TAG_LIVERY) && RR_TWIN_SIDE_AFTER(record) == under) {
            depth = RR_TWIN_SIDE_DEPTH(record) + 1;
            under = RR_TWIN_SIDE_UNDER(record);
            flag = tag == RR_TWIN_TAG_LIVERY ? RR_TWIN_SIDE_TRUE : record & RR_TWIN_SIDE_TRUE;
        }
        *side = RR_TWIN_SIDE(under, after, depth < 255 ? depth : 255) | flag;
    }
    *twin = rr_twin_shade(old) | (uint32_t)RR_TWIN_TAG_SHADE << 24;
}

#endif
