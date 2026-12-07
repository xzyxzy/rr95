#include "twin.h"

#include <string.h>

RRTwinTarget rr_twin_target;
const uint32_t *rr_twin_true_colors;

void rr_twin_lut_from_entries(const uint8_t entries[1024], uint32_t lut[256])
{
    for (int i = 0; i < 256; ++i) {
        const uint8_t *entry = entries + i * 4;
        lut[i] = (uint32_t)entry[0] << 16 | (uint32_t)entry[1] << 8 | entry[2];
    }
}

static bool map_channel(uint8_t *curve, bool *seen, uint8_t from, uint8_t to)
{
    if (seen[from] && curve[from] != to) return false;
    seen[from] = true;
    curve[from] = to;
    return true;
}

static void fill_channel(uint8_t *curve, const bool *seen)
{
    int low = -1;
    for (int v = 0; v < 256; ++v) {
        if (!seen[v]) continue;
        int from = low < 0 ? 0 : low, base = low < 0 ? 0 : curve[low], span = v - from;
        for (int u = from + 1; u < v; ++u) curve[u] = (uint8_t)(base + ((curve[v] - base) * (u - from) + span / 2) / span);
        if (low < 0 && v > 0) curve[0] = 0;
        low = v;
    }
    if (low <= 0) {
        if (low < 0) for (int u = 0; u < 256; ++u) curve[u] = (uint8_t)u;
        return;
    }
    for (int u = low + 1; u < 256; ++u) {
        int value = (curve[low] * u + low / 2) / low;
        curve[u] = (uint8_t)(value < 255 ? value : 255);
    }
}

bool rr_twin_tone_build(const uint32_t reference[256], const RRColor live[256], RRTwinTone *out)
{
    bool seen[3][256];
    RRTwinTone tone;
    memset(seen, 0, sizeof seen);
    for (int v = 0; v < 256; ++v) tone.red[v] = tone.green[v] = tone.blue[v] = (uint8_t)v;
    tone.identity = true;
    for (int i = 0; i < 256; ++i) {
        uint8_t r = (uint8_t)(reference[i] >> 16), g = (uint8_t)(reference[i] >> 8), b = (uint8_t)reference[i];
        if (!map_channel(tone.red, seen[0], r, live[i].red) || !map_channel(tone.green, seen[1], g, live[i].green) ||
            !map_channel(tone.blue, seen[2], b, live[i].blue))
            return false;
        if (live[i].red != r || live[i].green != g || live[i].blue != b) tone.identity = false;
    }
    fill_channel(tone.red, seen[0]);
    fill_channel(tone.green, seen[1]);
    fill_channel(tone.blue, seen[2]);
    *out = tone;
    return true;
}

void rr_twin_convert_row(const uint32_t *twin, uint32_t width, const RRTwinTone *tone, uint32_t *out)
{
    if (tone->identity) {
        for (uint32_t x = 0; x < width; ++x) out[x] = twin[x] & 0xffffffu;
        return;
    }
    for (uint32_t x = 0; x < width; ++x) {
        uint32_t pixel = twin[x];
        out[x] = (uint32_t)tone->red[(uint8_t)(pixel >> 16)] << 16 | (uint32_t)tone->green[(uint8_t)(pixel >> 8)] << 8 |
                 tone->blue[(uint8_t)pixel];
    }
}

uint64_t rr_twin_sync_rect(const uint8_t *pixels, int32_t pitch, uint32_t *twin, int32_t twin_pitch,
                           const uint32_t lut[256], uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                           uint8_t tag)
{
    uint64_t changed = 0;
    for (uint32_t row = 0; row < height; ++row) {
        const uint8_t *from = pixels + (ptrdiff_t)(y + row) * pitch + x;
        uint32_t *to = twin + (ptrdiff_t)(y + row) * twin_pitch + x;
        for (uint32_t column = 0; column < width; ++column) {
            uint32_t color = lut[from[column]];
            if ((to[column] & 0xffffffu) != color || !(to[column] >> 24)) {
                to[column] = color | (uint32_t)tag << 24;
                ++changed;
            }
        }
    }
    return changed;
}

static bool true_color(const uint32_t *true_colors, uint32_t side, uint32_t *color)
{
    if (!true_colors || !(true_colors[RR_TWIN_SIDE_UNDER(side)] & RR_TWIN_TRUE)) return false;
    *color = true_colors[RR_TWIN_SIDE_UNDER(side)] & 0xffffffu;
    return true;
}

void rr_twin_expect_shades(const uint8_t *indexed, const uint32_t *twin, const uint32_t *side,
                           const uint32_t reference[256], const uint32_t *true_colors, const RRTwinTone *tone,
                           uint32_t width, uint32_t *expected, RRTwinCheck *check)
{
    for (uint32_t x = 0; x < width; ++x) {
        uint8_t tag = (uint8_t)(twin[x] >> 24);
        if ((tag != RR_TWIN_TAG_SHADE && tag != RR_TWIN_TAG_LIVERY) || RR_TWIN_SIDE_AFTER(side[x]) != indexed[x]) continue;
        uint32_t color = reference[RR_TWIN_SIDE_UNDER(side[x])];
        if ((tag == RR_TWIN_TAG_LIVERY || side[x] & RR_TWIN_SIDE_TRUE) && !true_color(true_colors, side[x], &color))
            continue;
        for (uint32_t depth = RR_TWIN_SIDE_DEPTH(side[x]); depth; --depth) color = rr_twin_shade(color);
        rr_twin_convert_row(&color, 1, tone, expected + x);
        if (tag == RR_TWIN_TAG_LIVERY) ++check->painted;
        else ++check->shaded;
    }
}

void rr_twin_compare_row(const uint32_t *shown, const uint32_t *expected, const uint32_t *twin,
                         uint32_t width, uint32_t y, RRTwinCheck *check)
{
    check->pixels += width;
    if (!memcmp(shown, expected, (size_t)width * sizeof *shown)) return;
    for (uint32_t x = 0; x < width; ++x) {
        if (shown[x] == expected[x]) continue;
        uint8_t tag = (uint8_t)(twin[x] >> 24);
        if (!check->mismatched) {
            check->first_x = x;
            check->first_y = y;
            check->first_shown = shown[x];
            check->first_expected = expected[x];
            check->first_tag = tag;
        }
        ++check->mismatched;
        ++check->by_tag[tag < RR_TWIN_TAG_LIMIT ? tag : RR_TWIN_TAG_LIMIT - 1];
    }
}

void rr_twin_note_rect(const uint8_t *before, const uint8_t *pixels, int32_t pitch, uint32_t x, uint32_t y,
                       uint32_t width, uint32_t height, uint8_t tag)
{
    if (!rr_twin_target.twin || !before || !pixels) return;
    for (uint32_t row = 0; row < height; ++row) {
        const uint8_t *was = before + (size_t)row * width, *now = pixels + (ptrdiff_t)(y + row) * pitch + x;
        if (!memcmp(was, now, width)) continue;
        for (uint32_t column = 0; column < width; ++column) {
            if (was[column] == now[column]) continue;
            uint32_t *twin = rr_twin_at(now + column);
            if (twin) *twin = RR_TWIN_PIXEL(rr_twin_target.lut, now[column], tag);
        }
    }
}

const char *rr_twin_tag_name(uint8_t tag)
{
    static const char *const names[RR_TWIN_TAG_COUNT] = {
        "none", "sky", "road", "scenery", "sprite", "rider", "shadow", "hud", "text", "cloud", "frame", "fill",
        "copy", "sync", "shade", "livery",
    };
    return tag < RR_TWIN_TAG_COUNT ? names[tag] : "unknown";
}
