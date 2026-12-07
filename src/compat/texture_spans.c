#include "texture_span_bounds.h"
#include "bike_shadows_bridge.h"
#include "distance_haze_bridge.h"
#include "../renderer/twin_target.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "race_texture_rows.h"

TextureRow rr95_left_edge[RR_RACE_MAX_HEIGHT], rr95_right_edge[RR_RACE_MAX_HEIGHT];

static TextureSpanFn mip_blit;
static int64_t mip_u_limit, mip_v_limit;

/* Number of samples before this axis enters or leaves the image. An outside
   run repeats the edge texel; an inside run keeps its original 16.16 step. */
static inline int axis_run(int64_t first, int32_t step, int64_t limit, int count, DWORD *start, DWORD *delta)
{
    int64_t last = first + (int64_t)step * (count - 1);
    if (first < 0) {
        *start = *delta = 0;
        return last < 0 ? count : (int)((-1 - first) / step + 1);
    }
    if (first >= limit) {
        *start = (DWORD)(limit - 1);
        *delta = 0;
        return last >= limit ? count : (int)((first - limit) / -(int64_t)step + 1);
    }
    *start = (DWORD)first;
    *delta = (DWORD)step;
    if (last < 0) return (int)(first / -(int64_t)step + 1);
    if (last >= limit) return (int)((limit - 1 - first) / step + 1);
    return count;
}

static void __fastcall bounded_span(int count, DWORD v, DWORD u, DWORD step_u, DWORD step_v)
{
    BYTE *destination = g_pTexelSpanDest;
    int64_t x = (int32_t)u, y = (int32_t)v;
    int32_t dx = (int32_t)step_u, dy = (int32_t)step_v;
    if (count < 0) count = 1;
    while (count) {
        int run = axis_run(x, dx, mip_u_limit, count, &u, &step_u);
        run = axis_run(y, dy, mip_v_limit, run, &v, &step_v);
        mip_blit(run, v, u, step_u, step_v);
        if (run == count) break;
        g_pTexelSpanDest += run;
        x += (int64_t)dx * run;
        y += (int64_t)dy * run;
        count -= run;
    }
    g_pTexelSpanDest = destination;
}

TextureSpanFn rr95_mip_span(const TextureSpanFn spans[9], int width, int height, int level)
{
    if (width <= 0 || height <= 0 || (unsigned)level >= 31) return NULL;
    int pitch = width >> level;
    if (pitch > 256) return NULL;
    unsigned shift = g_abFloorLog2[pitch];
    mip_blit = spans[shift];
    mip_u_limit = INT64_C(1) << (16 + shift);
    /* An odd-height mip keeps its partial last row. */
    mip_v_limit = (int64_t)(1 + ((height - 1) >> level)) << 16;
    return bounded_span;
}

static inline BYTE next_texel(const BYTE *source, DWORD *u, DWORD *v,
                              DWORD step_u, DWORD step_v, unsigned shift)
{
    DWORD index;
    if (!step_v) {
        index = *u >> 16;
        *u += step_u;
    } else {
        index = (((*v & UINT32_C(0xffff0000)) << shift) + *u) >> 16;
        *v += step_v;
        *u += step_u;
    }
    return source[index];
}

const unsigned char *rr95_bike_shadow_lut;

enum { SHADE_PLAIN, SHADE_RUN, SHADE_LOOSE };

static inline void shade_core(int count, DWORD v, DWORD u, DWORD step_u, DWORD step_v, unsigned shift,
                              const int twinned, uint32_t *twin)
{
    BYTE *destination = g_pTexelSpanDest;
    const BYTE *source = g_pTextureLineSource;
    const unsigned char *lut = rr95_bike_shadow_lut;
    uint32_t *side = twinned == SHADE_RUN ? rr_twin_side_of(twin) : NULL;
    long room = 0, cell = -1, i = 0;

    if (count < 0) count = 1;
    if (rr95_haze_record) cell = rr95_haze_cell(destination, count, 0, &room);
    if (!step_v) u += (v & UINT32_C(0xffff0000)) << shift;
    while (count-- > 0) {
        if (next_texel(source, &u, &v, step_u, step_v, shift)) {
            if (twinned == SHADE_PLAIN) {
                *destination = lut[*destination];
            } else if (twinned == SHADE_RUN) {
                rr_twin_shade_pixel(destination, lut, twin, side);
            } else {
                uint32_t *one = rr_twin_at(destination);
                rr_twin_shade_pixel(destination, lut, one, rr_twin_side_of(one));
            }
            if (i < room && rr95_haze_record->step[cell + i]) rr95_haze_record->written[cell + i] = *destination;
        }
        ++destination;
        ++i;
        if (twinned == SHADE_RUN) {
            ++twin;
            if (side) ++side;
        }
    }
}

const unsigned char *rr95_haze_lut;
unsigned char rr95_haze_mark;
RRHazeRecord *rr95_haze_record;
RRHazeRamp rr95_haze_ramp;

static void haze_span(int count, DWORD v, DWORD u, DWORD step_u, DWORD step_v, unsigned shift, bool transparent,
                      uint32_t *twin, uint32_t tag)
{
    BYTE *destination = g_pTexelSpanDest;
    const BYTE *source = g_pTextureLineSource;
    const unsigned char *lut = rr95_haze_lut;
    const uint32_t *colors = rr_twin_target.lut;

    if (count < 0) count = 1;
    if (!step_v) u += (v & UINT32_C(0xffff0000)) << shift;
    while (count-- > 0) {
        BYTE pixel = next_texel(source, &u, &v, step_u, step_v, shift);
        if (!transparent || pixel) {
            *destination = lut[pixel];
            if (twin) *twin = colors[*destination] | tag;
        }
        ++destination;
        if (twin) ++twin;
    }
}

static void haze_record(int count, DWORD v, DWORD u, DWORD step_u, DWORD step_v, unsigned shift, bool transparent)
{
    RRHazeRecord *record = rr95_haze_record;
    long room, cell, i;
    float at = 0;

    if (count < 0) count = 1;
    cell = rr95_haze_cell(g_pTexelSpanDest, count, rr95_haze_mark, &room);
    if (!room) return;
    if (!step_v) u += (v & UINT32_C(0xffff0000)) << shift;
    if (!rr95_haze_mark) {
        /* A nearer texel only removes haze. Transparent holes keep the mark underneath. */
        if (!transparent) memset(record->step + cell, 0, (size_t)room);
        else for (i = 0; i < room; ++i)
            if (next_texel(g_pTextureLineSource, &u, &v, step_u, step_v, shift)) record->step[cell + i] = 0;
        return;
    }
    if (record->fraction) at = rr95_haze_ramp_start(cell);
    for (i = 0; i < room; ++i, at += rr95_haze_ramp.dx) {
        BYTE pixel = next_texel(g_pTextureLineSource, &u, &v, step_u, step_v, shift);
        if (transparent && !pixel) continue;
        record->step[cell + i] = rr95_haze_mark_for(pixel);
        record->written[cell + i] = pixel;
        if (record->fraction) rr95_haze_blend_one(cell + i, at);
    }
}

static inline void texture_core(int count, DWORD v, DWORD u, DWORD step_u, DWORD step_v, unsigned shift,
                                bool transparent, const bool twinned, uint32_t *twin, uint32_t tag)
{
    BYTE *destination = g_pTexelSpanDest;
    const BYTE *source = g_pTextureLineSource;
    const uint32_t *colors = rr_twin_target.lut;
    int prefix;

    /* The original tail emits one texel for any negative count. */
    if (count < 0) count = 1;
    if (!step_v) u += (v & UINT32_C(0xffff0000)) << shift;
    prefix = count >= 4 ? (int)(-(uintptr_t)destination & 3) : 0;
    while (prefix--) {
        BYTE pixel = next_texel(source, &u, &v, step_u, step_v, shift);
        if (!transparent || pixel) {
            *destination = pixel;
            if (twinned) *twin = colors[pixel] | tag;
        }
        ++destination;
        if (twinned) ++twin;
        --count;
    }
    while (count >= 4) {
        BYTE pixels[4];
        unsigned i;
        bool all_nonzero = true;
        /* All four reads precede any store, even when texture and output alias. */
        for (i = 0; i < 4; ++i) {
            pixels[i] = next_texel(source, &u, &v, step_u, step_v, shift);
            all_nonzero = all_nonzero && pixels[i] != 0;
        }
        if (!transparent || all_nonzero) {
            memcpy(destination, pixels, sizeof(pixels));
            if (twinned) for (i = 0; i < 4; ++i) twin[i] = colors[pixels[i]] | tag;
        } else {
            for (i = 0; i < 4; ++i) {
                if (pixels[i]) {
                    destination[i] = pixels[i];
                    if (twinned) twin[i] = colors[pixels[i]] | tag;
                }
            }
        }
        destination += 4;
        if (twinned) twin += 4;
        count -= 4;
    }
    while (count-- > 0) {
        BYTE pixel = next_texel(source, &u, &v, step_u, step_v, shift);
        if (!transparent || pixel) {
            *destination = pixel;
            if (twinned) *twin = colors[pixel] | tag;
        }
        ++destination;
        if (twinned) ++twin;
    }
}

/* A true-color rider texel's twin color comes from its unpainted frame index, while the 8-bit side is unchanged. */
static void paint_core(int count, DWORD v, DWORD u, DWORD step_u, DWORD step_v, unsigned shift, bool transparent,
                       uint32_t *twin, uint32_t tag)
{
    BYTE *destination = g_pTexelSpanDest;
    const BYTE *source = g_pTextureLineSource;
    const RRTwinPaint *paint = rr_twin_target.paint;
    const uint32_t *colors = rr_twin_target.lut;
    uint32_t *side = rr_twin_side_of(twin);

    if (count < 0) count = 1;
    if (!step_v) u += (v & UINT32_C(0xffff0000)) << shift;
    while (count-- > 0) {
        DWORD index;
        if (!step_v) {
            index = u >> 16;
            u += step_u;
        } else {
            index = (((v & UINT32_C(0xffff0000)) << shift) + u) >> 16;
            v += step_v;
            u += step_u;
        }
        const BYTE *texel = source + index;
        BYTE pixel = *texel;
        if (!transparent || pixel) {
            size_t offset = (size_t)(texel - paint->base);
            uint8_t origin = texel >= paint->base && offset < paint->bytes ? paint->origin[offset] : 0;
            uint32_t color = paint->colors[origin];
            *destination = pixel;
            if (color & RR_TWIN_TRUE && paint->remap[origin] == pixel) {
                *twin = (color & 0xffffffu) | (uint32_t)RR_TWIN_TAG_LIVERY << 24;
                if (side) *side = RR_TWIN_SIDE(origin, pixel, 0);
            } else {
                *twin = colors[pixel] | tag;
            }
        }
        ++destination;
        ++twin;
        if (side) ++side;
    }
}

static uint32_t span_tag(bool transparent)
{
    uint8_t tag = rr_twin_target.quad_tag;
    if (!tag) tag = transparent ? RR_TWIN_TAG_SPRITE : RR_TWIN_TAG_SCENERY;
    return (uint32_t)tag << 24;
}

/* A span that leaves the target is drawn first and its pixels inside the target matched after. */
static void sync_loose_span(int count)
{
    const BYTE *destination = g_pTexelSpanDest;
    const uint32_t *colors = rr_twin_target.lut;
    if (count < 0) count = 1;
    for (int i = 0; i < count; ++i) {
        uint32_t *twin = rr_twin_at(destination + i);
        if (twin && (*twin & 0xffffffu) != colors[destination[i]])
            *twin = RR_TWIN_PIXEL(colors, destination[i], RR_TWIN_TAG_SYNC);
    }
}

static inline void texture_span(int count, DWORD v, DWORD u, DWORD step_u,
                                DWORD step_v, unsigned shift, bool transparent)
{
    bool shaded = transparent && rr95_bike_shadow_lut;
    uint32_t *twin = NULL;
    bool loose = false;
    if (rr_twin_target.twin) {
        twin = rr_twin_run(g_pTexelSpanDest, count < 0 ? 1u : (uint32_t)count);
        loose = !twin;
    }
    if (shaded) {
        if (twin) shade_core(count, v, u, step_u, step_v, shift, SHADE_RUN, twin);
        else if (loose) shade_core(count, v, u, step_u, step_v, shift, SHADE_LOOSE, NULL);
        else shade_core(count, v, u, step_u, step_v, shift, SHADE_PLAIN, NULL);
        return;
    }
    if (rr95_haze_lut) {
        haze_span(count, v, u, step_u, step_v, shift, transparent, twin, twin ? span_tag(transparent) : 0);
        if (loose) sync_loose_span(count);
        return;
    }
    if (rr95_haze_record) haze_record(count, v, u, step_u, step_v, shift, transparent);
    if (twin && rr_twin_target.paint) {
        paint_core(count, v, u, step_u, step_v, shift, transparent, twin, span_tag(transparent));
    } else if (twin) {
        texture_core(count, v, u, step_u, step_v, shift, transparent, true, twin, span_tag(transparent));
    } else {
        texture_core(count, v, u, step_u, step_v, shift, transparent, false, NULL, 0);
    }
    if (loose) sync_loose_span(count);
}

#define TEXTURE_SPANS(pitch, shift) \
    void __fastcall BlitOpaqueTextureSpanPitch##pitch(int count, DWORD v, DWORD u, DWORD step_u, DWORD step_v) \
    { texture_span(count, v, u, step_u, step_v, shift, false); } \
    void __fastcall BlitTransparentTextureSpanPitch##pitch(int count, DWORD v, DWORD u, DWORD step_u, DWORD step_v) \
    { texture_span(count, v, u, step_u, step_v, shift, true); }

TEXTURE_SPANS(1, 0)
TEXTURE_SPANS(2, 1)
TEXTURE_SPANS(4, 2)
TEXTURE_SPANS(8, 3)
TEXTURE_SPANS(16, 4)
TEXTURE_SPANS(32, 5)
TEXTURE_SPANS(64, 6)
TEXTURE_SPANS(128, 7)
TEXTURE_SPANS(256, 8)
