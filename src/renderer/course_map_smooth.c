#include "course_map_smooth.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { LINE_R = 229, LINE_G = 225, LINE_B = 217, FAINT_V = 150, DOT_R = 251, DOT_G = 40, DOT_B = 0,
       RIVAL_R = 255, RIVAL_G = 205, RIVAL_B = 60, COP_R = 70, COP_G = 140, COP_B = 255, INK = 16 };

#define CORE_HALF 0.65f
#define HALO_WIDTH 1.0f
#define FAINT_HALF 0.4f
#define START_RADIUS 3.5f
#define FINISH_CELL 2.0f
#define RIVAL_RADIUS 1.3f
#define RIVAL_RING 0.8f
#define PLAYER_RADIUS 3.2f
#define PLAYER_RING 1.2f

static float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

static void over(uint32_t *dst, int r, int g, int b, float alpha)
{
    if (alpha <= 0.0f) return;
    if (alpha > 1.0f) alpha = 1.0f;
    uint32_t d = *dst;
    float keep = 1.0f - alpha;
    int a = (int)lroundf(255.0f * alpha + (float)(d >> 24) * keep);
    int rr = (int)lroundf((float)r * alpha + (float)((d >> 16) & 0xff) * keep);
    int gg = (int)lroundf((float)g * alpha + (float)((d >> 8) & 0xff) * keep);
    int bb = (int)lroundf((float)b * alpha + (float)(d & 0xff) * keep);
    *dst = (uint32_t)(a > 255 ? 255 : a) << 24 | (uint32_t)(rr > 255 ? 255 : rr) << 16 |
           (uint32_t)(gg > 255 ? 255 : gg) << 8 | (uint32_t)(bb > 255 ? 255 : bb);
}

int rr_course_map_smooth_size(const RRCourseMap *map, float scale, int *width, int *height)
{
    *width = (int)ceilf(map->box_w * scale) + 2 * RR_MAP_SMOOTH_PAD;
    *height = (int)ceilf(map->box_h * scale) + 2 * RR_MAP_SMOOTH_PAD;
    return *width * *height;
}

typedef struct Ink {
    uint8_t *core, *halo, *faint;
    int width, height;
    float core_half, halo_half, faint_half;
} Ink;

static void mark(uint8_t *plane, int width, int x, int y, float cover)
{
    uint8_t v = (uint8_t)lroundf(cover * 255.0f), *p = plane + (size_t)y * width + x;
    if (v > *p) *p = v;
}

static void capsule(const Ink *ink, float x0, float y0, float x1, float y1, bool bright)
{
    float reach = (bright ? ink->halo_half : ink->faint_half) + 1.0f;
    int left = (int)floorf(fminf(x0, x1) - reach), right = (int)ceilf(fmaxf(x0, x1) + reach);
    int top = (int)floorf(fminf(y0, y1) - reach), bottom = (int)ceilf(fmaxf(y0, y1) + reach);
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right >= ink->width) right = ink->width - 1;
    if (bottom >= ink->height) bottom = ink->height - 1;
    float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
    for (int y = top; y <= bottom; y++)
        for (int x = left; x <= right; x++) {
            float px = x + 0.5f - x0, py = y + 0.5f - y0, t = len2 > 0.0f ? (px * dx + py * dy) / len2 : 0.0f;
            t = clamp01(t);
            float ex = px - t * dx, ey = py - t * dy, d = sqrtf(ex * ex + ey * ey);
            if (bright) {
                float core = clamp01(ink->core_half + 0.5f - d), halo = clamp01(ink->halo_half + 0.5f - d);
                if (core > 0.0f) mark(ink->core, ink->width, x, y, core);
                if (halo > 0.0f) mark(ink->halo, ink->width, x, y, halo);
            } else {
                float faint = clamp01(ink->faint_half + 0.5f - d);
                if (faint > 0.0f) mark(ink->faint, ink->width, x, y, faint);
            }
        }
}

static RRMapPoint at(const RRCourseMap *map, float scale, RRMapPoint p)
{
    RRMapPoint b = rr_course_map_to_box(map, p);
    return (RRMapPoint){b.x * scale + RR_MAP_SMOOTH_PAD, b.y * scale + RR_MAP_SMOOTH_PAD};
}

static void ring(RRMapCanvas *c, float cx, float cy, float radius, float half, int r, int g, int b, float alpha)
{
    int x0 = (int)floorf(cx - radius - half - 1), x1 = (int)ceilf(cx + radius + half + 1);
    int y0 = (int)floorf(cy - radius - half - 1), y1 = (int)ceilf(cy + radius + half + 1);
    for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < c->height; y++)
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < c->width; x++) {
            float ex = x + 0.5f - cx, ey = y + 0.5f - cy, off = fabsf(sqrtf(ex * ex + ey * ey) - radius);
            over(&c->pixels[(size_t)y * c->width + x], r, g, b, alpha * clamp01(half + 0.5f - off));
        }
}

static void disc(RRMapCanvas *c, float cx, float cy, float radius, int r, int g, int b, float alpha)
{
    int x0 = (int)floorf(cx - radius - 1), x1 = (int)ceilf(cx + radius + 1);
    int y0 = (int)floorf(cy - radius - 1), y1 = (int)ceilf(cy + radius + 1);
    for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < c->height; y++)
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < c->width; x++) {
            float ex = x + 0.5f - cx, ey = y + 0.5f - cy;
            over(&c->pixels[(size_t)y * c->width + x], r, g, b, alpha * clamp01(radius + 0.5f - sqrtf(ex * ex + ey * ey)));
        }
}

static float inside(float p, float lo, float hi) { return clamp01(fminf(p + 0.5f - lo, hi - (p - 0.5f))); }

static void finish_flag(RRMapCanvas *c, float cx, float cy, float unit)
{
    float cell = FINISH_CELL * unit, half = 2.0f * cell, edge = unit;
    float l = cx - half, t = cy - half;
    int x0 = (int)floorf(l - edge - 1), x1 = (int)ceilf(cx + half + edge + 1);
    int y0 = (int)floorf(t - edge - 1), y1 = (int)ceilf(cy + half + edge + 1);
    for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < c->height; y++)
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < c->width; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float outer = inside(px, l - edge, cx + half + edge) * inside(py, t - edge, cy + half + edge);
            float in = inside(px, l, cx + half) * inside(py, t, cy + half);
            uint32_t *d = &c->pixels[(size_t)y * c->width + x];
            over(d, 0, 0, 0, 0.75f * (outer - in));
            if (in <= 0.0f) continue;
            int i = (int)floorf((px - l) / cell), j = (int)floorf((py - t) / cell);
            if (i < 0) i = 0;
            if (j < 0) j = 0;
            if ((i + j) & 1) over(d, INK, INK, INK, in);
            else over(d, LINE_R, LINE_G, LINE_B, in);
        }
}

bool rr_course_map_smooth_route(const RRCourseMap *map, float scale, float unit, RRMapCanvas *canvas)
{
    int w = canvas->width, h = canvas->height;
    size_t n = (size_t)w * h;
    uint8_t *planes = calloc(n, 3);
    if (!planes) return false;
    Ink ink = {planes, planes + n, planes + 2 * n, w, h, CORE_HALF * unit, (CORE_HALF + HALO_WIDTH) * unit,
               FAINT_HALF * unit};
    if (ink.core_half < 0.6f) ink.core_half = 0.6f;
    if (ink.halo_half < ink.core_half + 0.8f) ink.halo_half = ink.core_half + 0.8f;
    if (ink.faint_half < 0.45f) ink.faint_half = 0.45f;
    float from = map->route_from, to = map->route_to;
    for (int i = 0; i < map->leaf_count; i++) {
        const RRMapLeaf *leaf = &map->leaves[i];
        RRMapPoint last = {0, 0};
        int last_tone = 0;
        for (int t = 0; t <= leaf->tiles; t++) {
            float o = leaf->order + leaf->step * t;
            int tone = o >= from && o <= to ? 2 : 1;
            if (map->race_only && tone == 1) {
                last_tone = 0;
                continue;
            }
            RRMapPoint p = at(map, scale, map->points[leaf->first + t]);
            if (last_tone) {
                float dx = p.x - last.x, dy = p.y - last.y;
                if (dx * dx + dy * dy < 0.36f && t < leaf->tiles && tone == last_tone) continue;
                capsule(&ink, last.x, last.y, p.x, p.y, tone == 2 || last_tone == 2);
            } else {
                capsule(&ink, p.x, p.y, p.x, p.y, tone == 2);
            }
            last = p;
            last_tone = tone;
        }
    }
    memset(canvas->pixels, 0, n * sizeof *canvas->pixels);
    for (size_t k = 0; k < n; k++) {
        uint32_t *d = &canvas->pixels[k];
        if (ink.halo[k]) over(d, 0, 0, 0, 0.5f * ink.halo[k] / 255.0f);
        if (ink.faint[k]) over(d, FAINT_V, FAINT_V, FAINT_V, ink.faint[k] / 255.0f);
        if (ink.core[k]) over(d, LINE_R, LINE_G, LINE_B, ink.core[k] / 255.0f);
    }
    free(planes);
    RRMapPoint s = at(map, scale, rr_course_map_spot(map, map->start_leaf, (float)map->start_tile));
    ring(canvas, s.x, s.y, START_RADIUS * unit, 1.2f * unit, 0, 0, 0, 0.75f);
    ring(canvas, s.x, s.y, START_RADIUS * unit, 0.55f * unit, LINE_R, LINE_G, LINE_B, 1.0f);
    if (map->finish_leaf >= 0) {
        RRMapPoint f = at(map, scale, rr_course_map_spot(map, map->finish_leaf, (float)map->finish_tile));
        finish_flag(canvas, f.x, f.y, unit);
    }
    return true;
}

float rr_course_map_dot_radius(RRMapDot kind, float unit)
{
    float r = (kind == RR_MAP_DOT_PLAYER ? PLAYER_RADIUS : RIVAL_RADIUS) * unit;
    return r < 1.2f ? 1.2f : r;
}

void rr_course_map_smooth_dot(RRMapCanvas *canvas, float x, float y, float unit, RRMapDot kind)
{
    float cx = x + RR_MAP_SMOOTH_PAD, cy = y + RR_MAP_SMOOTH_PAD, r = rr_course_map_dot_radius(kind, unit);
    if (kind == RR_MAP_DOT_PLAYER) {
        disc(canvas, cx, cy, r + PLAYER_RING * unit, 0, 0, 0, 0.75f);
        disc(canvas, cx, cy, r, DOT_R, DOT_G, DOT_B, 1.0f);
    } else {
        float ring_w = RIVAL_RING * unit < 0.8f ? 0.8f : RIVAL_RING * unit;
        disc(canvas, cx, cy, r + ring_w, 0, 0, 0, 0.5f);
        if (kind == RR_MAP_DOT_COP) disc(canvas, cx, cy, r, COP_R, COP_G, COP_B, 1.0f);
        else disc(canvas, cx, cy, r, RIVAL_R, RIVAL_G, RIVAL_B, 1.0f);
    }
}
