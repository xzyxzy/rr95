#include "sky_layer.h"
#include "twin_target.h"

#include <math.h>
#include <stddef.h>

bool rr_sky_valid(const RRRaceSky *sky, uint32_t frame_width, uint32_t frame_height)
{
    if (!sky || (!sky->written && !sky->by_tag) || !sky->horizon || !sky->width || !sky->rows || sky->x < 0 || sky->y < 0)
        return false;
    if (sky->width > RR_SKY_MAX_WIDTH || sky->rows > RR_SKY_MAX_ROWS || (sky->written && sky->written_pitch < sky->width))
        return false;
    if ((uint32_t)sky->x + sky->width > frame_width || (uint32_t)sky->y + sky->rows > frame_height) return false;
    if (!sky->horizon_width || sky->horizon_width > RR_SKY_MAX_WIDTH || sky->rows > sky->horizon_height ||
        sky->horizon_height > RR_SKY_MAX_ROWS)
        return false;
    if (sky->art_count > RR_SKY_ART_LIMIT || (sky->art_count && !sky->art)) return false;
    if (sky->gradient.rows > RR_SKY_MAX_ROWS) return false;
    for (uint32_t i = 0; i < sky->art_count; ++i)
        if (sky->art[i].width > RR_SKY_ART_MAX || sky->art[i].height > RR_SKY_ART_MAX) return false;
    return !sky->cloud_count || (sky->clouds && sky->art_count && sky->open);
}

static uint32_t rgb(const RRColor *c)
{
    return (uint32_t)c->red << 16 | (uint32_t)c->green << 8 | c->blue;
}

static uint8_t scaled(uint8_t top, uint8_t live, uint8_t reference)
{
    if (!reference) return top;
    uint32_t v = ((uint32_t)top * live + reference / 2u) / reference;
    return (uint8_t)(v > 255 ? 255 : v);
}

static uint8_t blend(uint8_t from, uint8_t to, uint32_t part, uint32_t whole)
{
    return (uint8_t)(((uint32_t)from * (whole - part) + (uint32_t)to * part + whole / 2) / whole);
}

RRColor rr_sky_gradient_color(const RRRaceSkyGradient *gradient, RRColor live, uint32_t row)
{
    if (!gradient || !gradient->rows) return live;
    enum { LAST = RR_SKY_GRADIENT_STOPS - 1 };
    uint32_t rows = gradient->rows, stop = LAST, part = 0;
    if (row < rows) {
        uint32_t at = row * LAST;
        stop = at / rows;
        part = at % rows;
    }
    const RRColor *a = &gradient->stops[stop], *b = &gradient->stops[stop < LAST ? stop + 1 : LAST];
    const RRColor *ref = &gradient->reference;
    return (RRColor){scaled(blend(a->red, b->red, part, rows), live.red, ref->red),
                     scaled(blend(a->green, b->green, part, rows), live.green, ref->green),
                     scaled(blend(a->blue, b->blue, part, rows), live.blue, ref->blue), live.alpha};
}

uint64_t rr_sky_gradient_key(const RRRaceSkyGradient *gradient)
{
    if (!gradient || !gradient->rows) return 0;
    uint64_t key = 14695981039346656037ull;
    uint32_t parts[RR_SKY_GRADIENT_STOPS + 3] = {gradient->rows, gradient->index, rgb(&gradient->reference)};
    for (unsigned i = 0; i < RR_SKY_GRADIENT_STOPS; ++i) parts[3 + i] = rgb(&gradient->stops[i]);
    for (unsigned i = 0; i < sizeof parts / sizeof *parts; ++i) key = (key ^ parts[i]) * 1099511628211ull;
    return key;
}

uint32_t rr_sky_horizon_column(int32_t pan, uint32_t horizon_width, uint32_t column)
{
    int64_t u = ((int64_t)column - pan) % (int64_t)horizon_width;
    return (uint32_t)(u < 0 ? u + horizon_width : u);
}

uint32_t rr_sky_horizon_repeats(uint32_t band_width, uint32_t horizon_width)
{
    return horizon_width ? band_width / horizon_width + 2 : 0;
}

void rr_sky_horizon_pixels(const RRRaceSky *sky, const RRColor *palette, uint32_t repeats, uint32_t *opaque,
                           uint32_t *cutout)
{
    uint32_t width = sky->horizon_width, pitch = width * repeats;
    const RRRaceSkyGradient *g = &sky->gradient;
    for (uint32_t y = 0; y < sky->horizon_height; ++y) {
        const uint8_t *row = sky->horizon + (size_t)y * width;
        uint32_t *a = opaque + (size_t)y * pitch, *b = cutout + (size_t)y * pitch;
        RRColor shade = rr_sky_gradient_color(g, palette[g->index], y);
        for (uint32_t x = 0; x < width; ++x) {
            bool graded = g->rows && row[x] == g->index;
            uint32_t color = rgb(graded ? &shade : &palette[row[x]]) | 0xff000000u;
            a[x] = color;
            b[x] = sky->open && y < sky->open[x] ? 0 : color;
        }
        for (uint32_t r = 1; r < repeats; ++r) {
            for (uint32_t x = 0; x < width; ++x) {
                a[r * width + x] = a[x];
                b[r * width + x] = b[x];
            }
        }
    }
}

static uint32_t premultiply(uint32_t argb)
{
    uint32_t a = argb >> 24;
    if (a == 255) return argb;
    if (!a) return 0;
    uint32_t r = ((argb >> 16 & 255) * a + 127) / 255, g = ((argb >> 8 & 255) * a + 127) / 255,
             b = ((argb & 255) * a + 127) / 255;
    return a << 24 | r << 16 | g << 8 | b;
}

static uint32_t texel(const RRRaceSkyArt *art, bool flip, int32_t x, int32_t y)
{
    x -= RR_SKY_ART_PAD;
    y -= RR_SKY_ART_PAD;
    if (x < 0 || y < 0 || x >= (int32_t)art->width || y >= (int32_t)art->height) return 0;
    return premultiply(art->argb[(size_t)y * art->width + (flip ? art->width - 1 - (uint32_t)x : (uint32_t)x)]);
}

static uint32_t mix(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t fx, uint32_t fy, uint32_t one)
{
    uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        uint32_t top = (a >> shift & 255) * (one - fx) + (b >> shift & 255) * fx;
        uint32_t bottom = (c >> shift & 255) * (one - fx) + (d >> shift & 255) * fx;
        uint32_t v = (top * (one - fy) + bottom * fy + one * one / 2) / (one * one);
        out |= (v > 255 ? 255 : v) << shift;
    }
    return out;
}

bool rr_sky_art_pixels(const RRRaceSkyArt *art, bool flip, uint32_t *out)
{
    if (!art || !art->argb || !art->width || !art->height) return false;
    uint32_t pitch = art->width + 2 * RR_SKY_ART_PAD, height = art->height + 2 * RR_SKY_ART_PAD;
    for (uint32_t y = 0; y < height; ++y)
        for (uint32_t x = 0; x < pitch; ++x) out[(size_t)y * pitch + x] = texel(art, flip, (int32_t)x, (int32_t)y);
    return true;
}

static uint32_t keep_connected(uint32_t *out, uint32_t width, uint32_t rows, const uint32_t *xrgb, uint32_t xrgb_pitch)
{
    uint32_t sky = 0;
    for (uint32_t x = 0; rows && x < width; ++x) sky += !(out[x] >> 24);
    for (uint32_t y = 1; y < rows; ++y) {
        uint32_t *row = out + (size_t)y * width;
        const uint32_t *above = row - width, *c = xrgb ? xrgb + (size_t)y * xrgb_pitch : NULL;
        for (uint32_t x = 0; x < width;) {
            if (row[x] >> 24) {
                ++x;
                continue;
            }
            uint32_t start = x;
            while (x < width && !(row[x] >> 24) && above[x] >> 24) ++x;
            if (x < width && !(row[x] >> 24)) {
                while (x < width && !(row[x] >> 24)) ++x;
                sky += x - start;
                continue;
            }
            for (uint32_t i = start; i < x; ++i) row[i] = c ? c[i] | 0xff000000u : 0xff000000u;
        }
    }
    return sky;
}

uint32_t rr_sky_foreground(const uint8_t *frame, int32_t frame_pitch, const uint32_t *xrgb, uint32_t xrgb_pitch,
                           const uint8_t *written, uint32_t written_pitch, uint32_t width, uint32_t rows,
                           uint32_t *out)
{
    for (uint32_t y = 0; y < rows; ++y) {
        const uint8_t *f = frame + (ptrdiff_t)y * frame_pitch, *w = written + (size_t)y * written_pitch;
        const uint32_t *c = xrgb + (size_t)y * xrgb_pitch;
        uint32_t *o = out + (size_t)y * width;
        for (uint32_t x = 0; x < width; ++x) o[x] = f[x] == w[x] ? 0 : (c[x] | 0xff000000u);
    }
    return keep_connected(out, width, rows, xrgb, xrgb_pitch);
}

bool rr_sky_tagged(uint32_t twin)
{
    uint32_t tag = twin >> 24;
    return tag == RR_TWIN_TAG_SKY || tag == RR_TWIN_TAG_CLOUD;
}

uint32_t rr_sky_foreground_twin(const uint32_t *twin, int32_t twin_pitch, const uint32_t *xrgb, uint32_t xrgb_pitch,
                                uint32_t width, uint32_t rows, uint32_t *out)
{
    uint32_t sky = 0;
    for (uint32_t y = 0; y < rows; ++y) {
        const uint32_t *t = twin + (ptrdiff_t)y * twin_pitch, *c = xrgb + (size_t)y * xrgb_pitch;
        uint32_t *o = out + (size_t)y * width;
        for (uint32_t x = 0; x < width; ++x) {
            bool open = rr_sky_tagged(t[x]);
            o[x] = open ? 0 : (c[x] | 0xff000000u);
            sky += open;
        }
    }
    return sky;
}

RRSkyRect rr_sky_cloud_rect(const RRRaceSkyCloud *cloud, const RRRaceSkyArt *art, RRSkyRect frame, float sx,
                            float sy)
{
    float tw = cloud->width / (float)art->width * RR_SKY_ART_PAD, th = cloud->height / (float)art->height * RR_SKY_ART_PAD;
    return (RRSkyRect){frame.x + (cloud->x - tw) * sx, frame.y + (cloud->y - th) * sy,
                       (cloud->width + 2 * tw) * sx, (cloud->height + 2 * th) * sy};
}

static int32_t snap(float v)
{
    return (int32_t)floorf(v + 0.5f);
}

bool rr_sky_clip(RRSkyRect target, RRSkyRect source, RRLayoutRect box, RRSkyQuad *out)
{
    if (!(target.width > 0) || !(target.height > 0) || !(source.width > 0) || !(source.height > 0)) return false;
    int32_t x0 = snap(target.x), y0 = snap(target.y), x1 = snap(target.x + target.width),
            y1 = snap(target.y + target.height);
    int32_t left = x0 > box.x ? x0 : box.x, top = y0 > box.y ? y0 : box.y;
    int32_t right = x1 < box.x + box.width ? x1 : box.x + box.width;
    int32_t bottom = y1 < box.y + box.height ? y1 : box.y + box.height;
    if (right <= left || bottom <= top) return false;
    float ux = source.width / target.width, uy = source.height / target.height;
    out->target = (RRLayoutRect){left, top, right - left, bottom - top};
    out->source = (RRSkyRect){source.x + ((float)left - target.x) * ux, source.y + ((float)top - target.y) * uy,
                              (float)(right - left) * ux, (float)(bottom - top) * uy};
    if (out->source.x < source.x) {
        out->source.width -= source.x - out->source.x;
        out->source.x = source.x;
    }
    if (out->source.y < source.y) {
        out->source.height -= source.y - out->source.y;
        out->source.y = source.y;
    }
    if (out->source.x + out->source.width > source.x + source.width)
        out->source.width = source.x + source.width - out->source.x;
    if (out->source.y + out->source.height > source.y + source.height)
        out->source.height = source.y + source.height - out->source.y;
    return out->source.width > 0 && out->source.height > 0;
}

uint64_t rr_sky_palette_key(const RRColor *palette)
{
    uint64_t key = 14695981039346656037ull;
    for (int i = 0; i < 256; ++i) key = (key ^ (rgb(&palette[i]) | (uint32_t)i << 24)) * 1099511628211ull;
    return key;
}

/* A texel position as its whole texel and 1/256ths past it, worked out once per column or row:
 * i686 rounds each floor and conversion through the x87 control word, too slow per pixel. */
static void split(float t, int32_t *whole, uint32_t *part)
{
    float f = floorf(t);
    *whole = (int32_t)f;
    *part = (uint32_t)((t - f) * 256.0f);
}

static uint32_t sample(const uint32_t *art, uint32_t width, uint32_t height, int32_t x0, int32_t y0, uint32_t fx,
                       uint32_t fy)
{
    uint32_t c[4];
    for (int i = 0; i < 4; ++i) {
        int32_t x = x0 + (i & 1), y = y0 + (i >> 1);
        c[i] = x < 0 || y < 0 || x >= (int32_t)width || y >= (int32_t)height ? 0 : art[(size_t)y * width + x];
    }
    return mix(c[0], c[1], c[2], c[3], fx, fy, 256);
}

static uint32_t over(uint32_t dst, uint32_t src, RRColor tint)
{
    uint32_t a = src >> 24, keep = 255 - a;
    uint32_t r = ((src >> 16 & 255) * tint.red + 127) / 255 + ((dst >> 16 & 255) * keep + 127) / 255;
    uint32_t g = ((src >> 8 & 255) * tint.green + 127) / 255 + ((dst >> 8 & 255) * keep + 127) / 255;
    uint32_t b = ((src & 255) * tint.blue + 127) / 255 + ((dst & 255) * keep + 127) / 255;
    return (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
}

static void finish(const RRRaceSky *sky, const uint32_t *const *art, uint32_t *xrgb, uint32_t xrgb_pitch,
                   uint32_t *scratch);
static void finish_crisp(const RRRaceSky *sky, const uint32_t *const *art, uint32_t *xrgb, uint32_t xrgb_pitch,
                         uint32_t *scratch, RRTwinCheck *check);

uint32_t rr_sky_compose(const RRRaceSky *sky, const RRColor *palette, const uint32_t *const *art, const uint8_t *frame,
                        int32_t frame_pitch, uint32_t *xrgb, uint32_t xrgb_pitch, uint32_t *scratch)
{
    uint32_t w = sky->width, rows = sky->rows, start = rr_sky_horizon_column(sky->pan, sky->horizon_width, 0);
    const RRRaceSkyGradient *g = &sky->gradient;
    for (uint32_t y = 0; y < rows; ++y) {
        const uint8_t *h = sky->horizon + (size_t)y * sky->horizon_width, *f = frame + (ptrdiff_t)y * frame_pitch;
        const uint8_t *wr = sky->written + (size_t)y * sky->written_pitch;
        uint32_t u = start, *out = scratch + (size_t)y * w;
        RRColor shade = rr_sky_gradient_color(g, palette[g->index], y);
        uint32_t graded = rgb(&shade);
        for (uint32_t x = 0; x < w; ++x) {
            out[x] = f[x] != wr[x] ? 0xff000000u : g->rows && h[u] == g->index ? graded : rgb(&palette[h[u]]);
            if (++u == sky->horizon_width) u = 0;
        }
    }
    uint32_t open = keep_connected(scratch, w, rows, NULL, 0);
    if (sky->crisp) finish_crisp(sky, art, xrgb, xrgb_pitch, scratch, NULL);
    else finish(sky, art, xrgb, xrgb_pitch, scratch);
    return open;
}

static void finish(const RRRaceSky *sky, const uint32_t *const *art, uint32_t *xrgb, uint32_t xrgb_pitch,
                   uint32_t *scratch)
{
    uint32_t w = sky->width, rows = sky->rows;
    uint32_t *limit = scratch + (size_t)w * rows, deepest = 0;
    uint32_t column[RR_SKY_MAX_WIDTH];
    for (uint32_t x = 0; sky->open && x < w; ++x) {
        limit[x] = sky->open[rr_sky_horizon_column(sky->pan, sky->horizon_width, x)];
        if (limit[x] > deepest) deepest = limit[x];
    }
    for (uint32_t i = 0; sky->open && art && i < sky->cloud_count; ++i) {
        const RRRaceSkyCloud *cloud = &sky->clouds[i];
        if (cloud->art >= sky->art_count || !(cloud->width > 0) || !(cloud->height > 0)) continue;
        const RRRaceSkyArt *a = &sky->art[cloud->art];
        const uint32_t *pixels = art[cloud->art * 2 + (cloud->flip ? 1 : 0)];
        if (!pixels || !a->width || !a->height) continue;
        uint32_t tw = a->width + 2 * RR_SKY_ART_PAD, th = a->height + 2 * RR_SKY_ART_PAD;
        RRSkyRect r = rr_sky_cloud_rect(cloud, a, (RRSkyRect){-(float)sky->x, -(float)sky->y, 0, 0}, 1.0f, 1.0f);
        float kx = (float)tw / r.width, ky = (float)th / r.height;
        int32_t x0 = (int32_t)floorf(r.x), y0 = (int32_t)floorf(r.y);
        int32_t x1 = (int32_t)ceilf(r.x + r.width), y1 = (int32_t)ceilf(r.y + r.height);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > (int32_t)w) x1 = (int32_t)w;
        if (y1 > (int32_t)deepest) y1 = (int32_t)deepest;
        if (y1 > (int32_t)rows) y1 = (int32_t)rows;
        for (int32_t x = x0; y0 < y1 && x < x1; ++x) {
            int32_t whole;
            uint32_t part;
            split(((float)x + 0.5f - r.x) * kx - 0.5f, &whole, &part);
            if (whole < -2) whole = -2;
            if (whole > (int32_t)tw) whole = (int32_t)tw;
            column[x] = (uint32_t)(whole + 2) << 8 | part;
        }
        for (int32_t y = y0; y < y1; ++y) {
            int32_t row;
            uint32_t row_part;
            split(((float)y + 0.5f - r.y) * ky - 0.5f, &row, &row_part);
            uint32_t *out = scratch + (size_t)y * w;
            for (int32_t x = x0; x < x1; ++x) {
                if ((uint32_t)y >= limit[x] || out[x] >> 24) continue;
                uint32_t c = sample(pixels, tw, th, (int32_t)(column[x] >> 8) - 2, row, column[x] & 255, row_part);
                if (c >> 24) out[x] = over(out[x], c, sky->art_tint);
            }
        }
    }
    for (uint32_t y = 0; y < rows; ++y) {
        uint32_t *dst = xrgb + (size_t)y * xrgb_pitch, *src = scratch + (size_t)y * w;
        for (uint32_t x = 0; x < w; ++x)
            if (!(src[x] >> 24)) dst[x] = src[x];
    }
}

static uint32_t covered(uint32_t dst, uint32_t src, RRColor tint)
{
    uint32_t keep = 255 - (src >> 24), out = 0;
    const uint8_t gain[3] = {tint.blue, tint.green, tint.red};
    for (int i = 0; i < 3; ++i) {
        uint32_t v = ((src >> i * 8 & 255) * gain[i] + 127) / 255 + ((dst >> i * 8 & 255) * keep + 127) / 255;
        out |= (v > 255 ? 255 : v) << i * 8;
    }
    return out;
}

static void finish_crisp(const RRRaceSky *sky, const uint32_t *const *art, uint32_t *xrgb, uint32_t xrgb_pitch,
                         uint32_t *scratch, RRTwinCheck *check)
{
    uint32_t w = sky->width, rows = sky->rows;
    uint32_t *limit = scratch + (size_t)w * rows, deepest = 0;
    int32_t column[RR_SKY_MAX_WIDTH];
    for (uint32_t x = 0; sky->open && x < w; ++x) {
        limit[x] = sky->open[rr_sky_horizon_column(sky->pan, sky->horizon_width, x)];
        if (limit[x] > deepest) deepest = limit[x];
    }
    for (uint32_t i = 0; sky->open && art && i < sky->cloud_count; ++i) {
        const RRRaceSkyCloud *cloud = &sky->clouds[i];
        if (cloud->art >= sky->art_count || !(cloud->width > 0) || !(cloud->height > 0)) continue;
        const RRRaceSkyArt *a = &sky->art[cloud->art];
        const uint32_t *pixels = art[cloud->art * 2 + (cloud->flip ? 1 : 0)];
        if (!pixels || !a->width || !a->height) continue;
        int32_t tw = (int32_t)(a->width + 2 * RR_SKY_ART_PAD), th = (int32_t)(a->height + 2 * RR_SKY_ART_PAD);
        RRSkyRect r = rr_sky_cloud_rect(cloud, a, (RRSkyRect){-(float)sky->x, -(float)sky->y, 0, 0}, 1.0f, 1.0f);
        float kx = (float)tw / r.width, ky = (float)th / r.height;
        int32_t x0 = (int32_t)floorf(r.x), y0 = (int32_t)floorf(r.y);
        int32_t x1 = (int32_t)ceilf(r.x + r.width), y1 = (int32_t)ceilf(r.y + r.height);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > (int32_t)w) x1 = (int32_t)w;
        if (y1 > (int32_t)deepest) y1 = (int32_t)deepest;
        if (y1 > (int32_t)rows) y1 = (int32_t)rows;
        for (int32_t x = x0; y0 < y1 && x < x1; ++x) column[x] = (int32_t)floorf(((float)x + 0.5f - r.x) * kx);
        for (int32_t y = y0; y < y1; ++y) {
            int32_t v = (int32_t)floorf(((float)y + 0.5f - r.y) * ky);
            uint32_t *out = scratch + (size_t)y * w;
            for (int32_t x = x0; x < x1; ++x) {
                if ((uint32_t)y >= limit[x] || out[x] >> 24) continue;
                int32_t u = column[x];
                uint32_t c = u < 0 || v < 0 || u >= tw || v >= th ? 0 : pixels[(size_t)v * (size_t)tw + (size_t)u];
                if (!(c >> 24)) continue;
                out[x] = covered(out[x], c, sky->art_tint);
                if (!check) continue;
                ++check->cloud_pixels;
                check->cloud_blended += c >> 24 != 255;
            }
        }
    }
    for (uint32_t y = 0; y < rows; ++y) {
        uint32_t *dst = xrgb + (size_t)y * xrgb_pitch, *src = scratch + (size_t)y * w;
        for (uint32_t x = 0; x < w; ++x)
            if (!(src[x] >> 24)) dst[x] = src[x];
    }
}

uint32_t rr_sky_compose_twin(const RRRaceSky *sky, const RRColor *palette, const uint32_t *const *art,
                             const uint32_t *twin, int32_t twin_pitch, uint32_t *xrgb, uint32_t xrgb_pitch,
                             uint32_t *scratch, RRTwinCheck *check)
{
    uint32_t w = sky->width, rows = sky->rows, start = rr_sky_horizon_column(sky->pan, sky->horizon_width, 0), open = 0;
    const RRRaceSkyGradient *g = &sky->gradient;
    for (uint32_t y = 0; y < rows; ++y) {
        const uint8_t *h = sky->horizon + (size_t)y * sky->horizon_width;
        const uint32_t *t = twin + (ptrdiff_t)y * twin_pitch;
        uint32_t u = start, *out = scratch + (size_t)y * w;
        RRColor shade = rr_sky_gradient_color(g, palette[g->index], y);
        uint32_t graded = rgb(&shade);
        for (uint32_t x = 0; x < w; ++x) {
            bool sky_pixel = rr_sky_tagged(t[x]);
            out[x] = !sky_pixel ? 0xff000000u : g->rows && h[u] == g->index ? graded : rgb(&palette[h[u]]);
            open += sky_pixel;
            if (++u == sky->horizon_width) u = 0;
        }
    }
    if (sky->crisp) finish_crisp(sky, art, xrgb, xrgb_pitch, scratch, check);
    else finish(sky, art, xrgb, xrgb_pitch, scratch);
    return open;
}

void rr_sky_check_tags(const RRRaceSky *sky, const uint8_t *frame, int32_t frame_pitch, const uint32_t *twin,
                       int32_t twin_pitch, const uint32_t *before, uint32_t before_pitch, const uint32_t *after,
                       uint32_t after_pitch, uint32_t *scratch, RRTwinCheck *check)
{
    uint32_t w = sky->width, rows = sky->rows;
    bool index_rule = sky->written && frame && scratch;
    if (index_rule)
        rr_sky_foreground(frame, frame_pitch, before, before_pitch, sky->written, sky->written_pitch, w, rows, scratch);
    ++check->sky_frames;
    for (uint32_t y = 0; y < rows; ++y) {
        const uint32_t *t = twin + (ptrdiff_t)y * twin_pitch, *b = before + (size_t)y * before_pitch;
        const uint32_t *a = after + (size_t)y * after_pitch, *m = index_rule ? scratch + (size_t)y * w : NULL;
        for (uint32_t x = 0; x < w; ++x) {
            bool tagged = rr_sky_tagged(t[x]);
            check->sky_pixels += tagged;
            check->sky_outside += !tagged && a[x] != b[x];
            if (!m) continue;
            bool indexed = !m[x];
            check->sky_gained += tagged && !indexed;
            check->sky_lost += !tagged && indexed;
        }
    }
}
