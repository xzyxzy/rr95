#include "side_blur.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SIGMA 3.5f
#define RADIUS 11
#define SATURATION 0.9f
#define SHADE 0.85f
#define SEAM_SHADE 0.92f
#define ZOOM 1.08f
#define SEAM 0.12f
#define VIGNETTE 0.12f
#define NOISE 64

static float kernel[RADIUS + 1];
static uint16_t noise[NOISE * NOISE];
static bool tables_ready;

static void init_tables(void)
{
    if (tables_ready) return;
    float sum = 0;
    for (int k = 0; k <= RADIUS; ++k) {
        kernel[k] = expf(-(float)(k * k) / (2.0f * SIGMA * SIGMA));
        sum += k ? 2.0f * kernel[k] : kernel[k];
    }
    for (int k = 0; k <= RADIUS; ++k) kernel[k] /= sum;
    for (int y = 0; y < NOISE; ++y) {
        for (int x = 0; x < NOISE; ++x) {
            double n = 0.06711056 * x + 0.00583715 * y;
            n = 52.9829189 * (n - floor(n));
            noise[y * NOISE + x] = (uint16_t)((n - floor(n)) * 65535.0);
        }
    }
    tables_ready = true;
}

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static void blur_pass(const float *in, float *out, uint32_t w, uint32_t h, bool vertical)
{
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            float r = 0, g = 0, b = 0;
            for (int k = -RADIUS; k <= RADIUS; ++k) {
                uint32_t sx = vertical ? x : (uint32_t)clampi((int)x + k, 0, (int)w - 1);
                uint32_t sy = vertical ? (uint32_t)clampi((int)y + k, 0, (int)h - 1) : y;
                const float *s = in + ((size_t)sy * w + sx) * 3;
                float q = kernel[k < 0 ? -k : k];
                r += q * s[0];
                g += q * s[1];
                b += q * s[2];
            }
            float *o = out + ((size_t)y * w + x) * 3;
            o[0] = r;
            o[1] = g;
            o[2] = b;
        }
    }
}

bool rr_side_blur_build(RRSideBlur *blur, const uint32_t *xrgb, uint32_t pitch, uint32_t width, uint32_t height)
{
    if (!blur || !xrgb || !width || !height || pitch < width) return false;
    init_tables();
    uint32_t h = height < RR_SIDE_BLUR_HEIGHT ? height : RR_SIDE_BLUR_HEIGHT;
    uint32_t w = (uint32_t)(((uint64_t)width * h * 2 + height) / ((uint64_t)height * 2));
    if (w < 1) w = 1;
    if (w > RR_SIDE_BLUR_MAX_WIDTH) w = RR_SIDE_BLUR_MAX_WIDTH;
    if (w > width) w = width;
    float *a = blur->work[0], *b = blur->work[1];
    for (uint32_t ty = 0; ty < h; ++ty) {
        uint32_t y0 = ty * height / h, y1 = (ty + 1) * height / h;
        for (uint32_t tx = 0; tx < w; ++tx) {
            uint32_t x0 = tx * width / w, x1 = (tx + 1) * width / w;
            uint32_t r = 0, g = 0, bl = 0;
            for (uint32_t y = y0; y < y1; ++y) {
                const uint32_t *row = xrgb + (size_t)y * pitch;
                for (uint32_t x = x0; x < x1; ++x) {
                    uint32_t v = row[x];
                    r += (v >> 16) & 0xff;
                    g += (v >> 8) & 0xff;
                    bl += v & 0xff;
                }
            }
            float n = 255.0f * (float)((y1 - y0) * (x1 - x0));
            float *o = a + ((size_t)ty * w + tx) * 3;
            o[0] = (float)r / n;
            o[1] = (float)g / n;
            o[2] = (float)bl / n;
        }
    }
    blur_pass(a, b, w, h, false);
    blur_pass(b, a, w, h, true);
    uint64_t signature = 14695981039346656037ull ^ ((uint64_t)w << 32 | h);
    for (size_t i = 0; i < (size_t)w * h; ++i) {
        const float *s = a + i * 3;
        float l = 0.2126f * s[0] + 0.7152f * s[1] + 0.0722f * s[2];
        for (int c = 0; c < 3; ++c) {
            float v = l + (s[c] - l) * SATURATION;
            v = v < 0 ? 0 : v > 1 ? 1 : v;
            uint16_t q = (uint16_t)(v * 65280.0f + 0.5f);
            blur->pixels[i * 3 + c] = q;
            signature = (signature ^ (uint32_t)(q >> 4)) * 1099511628211ull;
        }
    }
    bool changed = signature != blur->signature || w != blur->width || h != blur->height;
    blur->width = w;
    blur->height = h;
    blur->aspect = (float)width / (float)height;
    blur->signature = signature;
    return changed;
}

uint32_t rr_side_blur_fill_divisor(uint32_t output_width, uint32_t output_height)
{
    uint32_t longest = output_width > output_height ? output_width : output_height;
    uint32_t divisor = (longest + RR_SIDE_BLUR_FILL_MAX - 1) / RR_SIDE_BLUR_FILL_MAX;
    return divisor ? divisor : 1;
}

typedef struct Tap {
    int i0, i1, f;
} Tap;

static Tap tap(float position, uint32_t count)
{
    float p = position * (float)count - 0.5f;
    if (p < 0) p = 0;
    if (p > (float)(count - 1)) p = (float)(count - 1);
    int i = (int)p;
    Tap t = {i, i + 1 < (int)count ? i + 1 : i, (int)((p - (float)i) * 256.0f + 0.5f)};
    return t;
}

typedef struct Axis {
    Tap cover, edge;
    float distance, vignette;
    int weight, shade;
} Axis;

static float smooth(float distance, float seam)
{
    float t = distance >= seam ? 1.0f : distance / seam;
    return t * t * (3.0f - 2.0f * t);
}

static void axis(Axis *out, uint32_t count, uint32_t samples, float start, float length, float center,
                 float cover, float seam)
{
    float before = start, after = (float)count - start - length;
    for (uint32_t i = 0; i < count; ++i) {
        float at = (float)i + 0.5f;
        float clamped = fminf(fmaxf(at, start), start + length);
        float distance = at < start ? start - at : at > start + length ? at - start - length : 0;
        float room = at < start ? before : after;
        float t = room > 0 ? fminf(distance / room, 1.0f) : 0;
        float w = smooth(distance, seam);
        Axis *a = &out[i];
        a->cover = tap(0.5f + (at - center) / cover, samples);
        a->edge = tap((clamped - start) / length, samples);
        a->distance = distance;
        a->vignette = 1.0f - VIGNETTE * t * t;
        a->weight = (int)(w * 256.0f + 0.5f);
        a->shade = (int)((SEAM_SHADE + (SHADE - SEAM_SHADE) * w) * a->vignette * 256.0f + 0.5f);
    }
}

static void row_at(const RRSideBlur *blur, Tap t, int *out)
{
    const uint16_t *a = blur->pixels + (size_t)t.i0 * blur->width * 3;
    const uint16_t *b = blur->pixels + (size_t)t.i1 * blur->width * 3;
    for (uint32_t i = 0; i < blur->width * 3; ++i) out[i] = a[i] + (((int)b[i] - (int)a[i]) * t.f >> 8);
}

void rr_side_blur_render(const RRSideBlur *blur, uint32_t *pixels, uint32_t width, uint32_t height,
                         RRSideBlurRect picture)
{
    if (!blur || !pixels || !width || !height || !blur->width || !blur->height || picture.width <= 0 ||
        picture.height <= 0)
        return;
    init_tables();
    float cover_height = fmaxf((float)width / blur->aspect, (float)height) * ZOOM;
    float cover_width = cover_height * blur->aspect;
    float seam = SEAM * fminf(picture.width, picture.height);
    if (seam < 1) seam = 1;
    Axis *columns = malloc(sizeof *columns * width), *rows = malloc(sizeof *rows * height);
    if (columns && rows) {
        axis(columns, width, blur->width, picture.x, picture.width, picture.x + picture.width / 2, cover_width, seam);
        axis(rows, height, blur->height, picture.y, picture.height, picture.y + picture.height / 2, cover_height,
             seam);
        int cover_row[RR_SIDE_BLUR_MAX_WIDTH * 3], edge_row[RR_SIDE_BLUR_MAX_WIDTH * 3];
        int inner_left = (int)ceilf(picture.x) + 2, inner_right = (int)floorf(picture.x + picture.width) - 2;
        for (uint32_t y = 0; y < height; ++y) {
            const Axis *r = &rows[y];
            row_at(blur, r->cover, cover_row);
            row_at(blur, r->edge, edge_row);
            uint32_t *out = pixels + (size_t)y * width;
            const uint16_t *dither = noise + (y % NOISE) * NOISE;
            bool inside_rows = r->distance == 0 && inner_right > inner_left;
            for (uint32_t x = 0; x < width; ++x) {
                if (inside_rows && (int)x == inner_left) {
                    x = (uint32_t)inner_right - 1;
                    continue;
                }
                const Axis *col = &columns[x];
                int weight, shade;
                if (r->distance == 0) {
                    weight = col->weight;
                    shade = col->shade;
                } else if (col->distance == 0) {
                    weight = r->weight;
                    shade = r->shade;
                } else {
                    float w = smooth(sqrtf(col->distance * col->distance + r->distance * r->distance), seam);
                    weight = (int)(w * 256.0f + 0.5f);
                    shade = (int)((SEAM_SHADE + (SHADE - SEAM_SHADE) * w) * col->vignette * r->vignette * 256.0f +
                                  0.5f);
                }
                const int *c0 = cover_row + col->cover.i0 * 3, *c1 = cover_row + col->cover.i1 * 3;
                const int *e0 = edge_row + col->edge.i0 * 3, *e1 = edge_row + col->edge.i1 * 3;
                int n = dither[x % NOISE];
                uint32_t packed = 0xff000000u;
                for (int k = 0; k < 3; ++k) {
                    int c = c0[k] + ((c1[k] - c0[k]) * col->cover.f >> 8);
                    int e = e0[k] + ((e1[k] - e0[k]) * col->edge.f >> 8);
                    int v = ((e + ((c - e) * weight >> 8)) * shade + n) >> 16;
                    packed |= (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v) << (16 - 8 * k);
                }
                out[x] = packed;
            }
        }
    }
    free(columns);
    free(rows);
}
