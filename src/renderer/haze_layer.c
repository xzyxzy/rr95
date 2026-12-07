#include "haze_layer.h"
#include "twin_target.h"

#include <stddef.h>

enum { FADE_ONE = RR_RACE_HAZE_ONE, FADE_MAX = 2 * FADE_ONE, SCALE_MAX = 4 * RR_RACE_HAZE_ONE };

static uint32_t channel(uint32_t live, int32_t offset, uint32_t fade, uint32_t scale)
{
    /* Fade and scale have the same denominator. Even the largest signed offset fits this 32-bit sum. */
    const int32_t one = FADE_ONE * RR_RACE_HAZE_OFFSET_ONE;
    int32_t v = (int32_t)(live * scale * RR_RACE_HAZE_OFFSET_ONE) + offset * (int32_t)fade;
    if (v <= 0) return 0;
    v = (v + one / 2) / one;
    return v > 255 ? 255 : (uint32_t)v;
}

void rr_haze_colors(const RRRaceHaze *haze, const RRColor *live, uint32_t out[RR_RACE_HAZE_STEPS][256])
{
    for (int i = 0; i < 256; ++i) {
        const RRColor *l = &live[i];
        uint32_t fade = FADE_ONE;
        if (haze->reference) {
            const RRColor *r = &haze->reference[i];
            uint32_t sum = (uint32_t)r->red + r->green + r->blue, now = (uint32_t)l->red + l->green + l->blue;
            if (sum) fade = now * FADE_ONE / sum;
            if (fade > FADE_MAX) fade = FADE_MAX;
        }
        for (int s = 0; s < RR_RACE_HAZE_STEPS; ++s) {
            uint32_t scale = haze->scale[s] > SCALE_MAX ? SCALE_MAX : haze->scale[s];
            int32_t offset = haze->offset[s];
            out[s][i] = channel(l->red, offset, fade, scale) << 16 | channel(l->green, offset, fade, scale) << 8 |
                        channel(l->blue, offset, fade, scale);
        }
    }
}

uint32_t rr_haze_apply(const RRRaceHaze *haze, const uint32_t colors[RR_RACE_HAZE_STEPS][256], const uint8_t *frame,
                       int32_t frame_pitch, uint32_t width, uint32_t height, uint32_t *xrgb, uint32_t xrgb_pitch)
{
    if (!haze || !haze->step || !haze->written || !frame || !xrgb) return 0;
    uint32_t columns = width < haze->width ? width : haze->width, rows = height < haze->rows ? height : haze->rows;
    uint32_t bottom = haze->bottom < rows ? haze->bottom : rows, hazed = 0;
    for (uint32_t y = haze->top; y < bottom; ++y) {
        const uint8_t *step = haze->step + (size_t)y * haze->width, *written = haze->written + (size_t)y * haze->width;
        const uint8_t *f = frame + (ptrdiff_t)y * frame_pitch;
        uint32_t *o = xrgb + (size_t)y * xrgb_pitch;
        for (uint32_t x = 0; x < columns; ++x) {
            unsigned s = step[x];
            if (!s || s > RR_RACE_HAZE_STEPS || f[x] != written[x]) continue;
            o[x] = colors[s - 1][f[x]];
            ++hazed;
        }
    }
    return hazed;
}

static uint32_t hazed_pixel(const RRRaceHaze *haze, unsigned step, uint32_t shown, uint32_t reference)
{
    uint32_t fade = FADE_ONE, scale = haze->scale[step - 1] > SCALE_MAX ? SCALE_MAX : haze->scale[step - 1];
    int32_t offset = haze->offset[step - 1];
    uint32_t red = (shown >> 16) & 0xffu, green = (shown >> 8) & 0xffu, blue = shown & 0xffu;
    if (haze->reference) {
        uint32_t sum = ((reference >> 16) & 0xffu) + ((reference >> 8) & 0xffu) + (reference & 0xffu);
        if (sum) fade = (red + green + blue) * FADE_ONE / sum;
        if (fade > FADE_MAX) fade = FADE_MAX;
    }
    return channel(red, offset, fade, scale) << 16 | channel(green, offset, fade, scale) << 8 |
           channel(blue, offset, fade, scale);
}

static uint32_t mix(uint32_t from, uint32_t to, uint32_t fraction)
{
    uint32_t out = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        uint32_t a = (from >> shift) & 0xffu, b = (to >> shift) & 0xffu;
        out |= ((a * (255u - fraction) + b * fraction + 127u) / 255u) << shift;
    }
    return out;
}

static uint32_t live_color(const RRColor *live, uint8_t index)
{
    return (uint32_t)live[index].red << 16 | (uint32_t)live[index].green << 8 | live[index].blue;
}

static void check_haze(RRTwinCheck *check, uint32_t shown, uint32_t expected, uint32_t stepped, uint32_t x, uint32_t y,
                       uint8_t tag)
{
    ++check->haze_pixels;
    if (shown != stepped) ++check->haze_smoothed;
    if (shown == expected) return;
    if (!check->mismatched) {
        check->first_x = x;
        check->first_y = y;
        check->first_shown = shown;
        check->first_expected = expected;
        check->first_tag = tag;
    }
    ++check->mismatched;
    ++check->haze_mismatched;
}

uint32_t rr_haze_apply_twin(const RRRaceHaze *haze, const uint32_t colors[RR_RACE_HAZE_STEPS][256], const RRColor *live,
                            const uint8_t *frame, int32_t frame_pitch, const uint32_t *twin, int32_t twin_pitch,
                            uint32_t width, uint32_t height, uint32_t *xrgb, uint32_t xrgb_pitch, RRTwinCheck *check)
{
    if (!haze || !haze->step || !haze->written || !frame || !twin || !xrgb) return 0;
    bool smooth = haze->low && haze->fraction;
    if (check && (!smooth || !live)) check = NULL;
    uint32_t columns = width < haze->width ? width : haze->width, rows = height < haze->rows ? height : haze->rows;
    uint32_t bottom = haze->bottom < rows ? haze->bottom : rows, hazed = 0;
    for (uint32_t y = haze->top; y < bottom; ++y) {
        size_t row = (size_t)y * haze->width;
        const uint8_t *step = haze->step + row, *written = haze->written + row;
        const uint8_t *low = smooth ? haze->low + row : NULL, *fraction = smooth ? haze->fraction + row : NULL;
        const uint8_t *f = frame + (ptrdiff_t)y * frame_pitch;
        const uint32_t *t = twin + (ptrdiff_t)y * twin_pitch;
        uint32_t *o = xrgb + (size_t)y * xrgb_pitch;
        for (uint32_t x = 0; x < columns; ++x) {
            unsigned s = step[x];
            if (!s || s > RR_RACE_HAZE_STEPS || f[x] != written[x]) continue;
            ++hazed;
            uint8_t tag = (uint8_t)(t[x] >> 24);
            bool own_color = tag == RR_TWIN_TAG_SHADE || tag == RR_TWIN_TAG_LIVERY;
            if (!smooth) {
                o[x] = own_color ? hazed_pixel(haze, s, o[x], t[x]) : colors[s - 1][f[x]];
                continue;
            }
            unsigned l = low[x] <= RR_RACE_HAZE_STEPS ? low[x] : 0;
            uint32_t shown = o[x], far = hazed_pixel(haze, s, shown, t[x]);
            uint32_t near = l ? hazed_pixel(haze, l, shown, t[x]) : shown;
            o[x] = mix(near, far, fraction[x]);
            if (!check) continue;
            uint32_t base = own_color ? shown : live_color(live, f[x]);
            uint32_t stepped = own_color ? far : colors[s - 1][f[x]];
            uint32_t from = !l ? base : own_color ? near : colors[l - 1][f[x]];
            check_haze(check, o[x], mix(from, stepped, fraction[x]), stepped, x, y, tag);
        }
    }
    return hazed;
}
