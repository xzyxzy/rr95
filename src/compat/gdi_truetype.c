#include "gdi_truetype.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint16_t u16(const TtFont *font, uint32_t at)
{
    if ((size_t)at + 2 > font->size) return 0;
    return (uint16_t)(font->data[at] << 8 | font->data[at + 1]);
}

static int16_t s16(const TtFont *font, uint32_t at) { return (int16_t)u16(font, at); }

static uint32_t u32(const TtFont *font, uint32_t at)
{
    if ((size_t)at + 4 > font->size) return 0;
    return (uint32_t)font->data[at] << 24 | (uint32_t)font->data[at + 1] << 16 | (uint32_t)font->data[at + 2] << 8 |
           font->data[at + 3];
}

static bool find_table(const TtFont *font, const char *tag, uint32_t *offset, uint32_t *length)
{
    uint16_t count = u16(font, 4);
    if ((size_t)12 + (size_t)count * 16 > font->size) return false;
    for (uint16_t i = 0; i < count; ++i) {
        uint32_t record = 12 + (uint32_t)i * 16;
        if (memcmp(font->data + record, tag, 4)) continue;
        uint32_t at = u32(font, record + 8), size = u32(font, record + 12);
        if (at > font->size || size > font->size - at) return false;
        *offset = at;
        *length = size;
        return true;
    }
    return false;
}

static void read_name(const TtFont *font, uint32_t table, uint32_t length, uint16_t wanted, char *out, size_t size)
{
    out[0] = 0;
    if (length < 6) return;
    uint16_t count = u16(font, table + 2), strings = u16(font, table + 4);
    if ((size_t)6 + (size_t)count * 12 > length) return;
    int best = -1;
    for (uint16_t i = 0; i < count; ++i) {
        uint32_t record = table + 6 + (uint32_t)i * 12;
        uint16_t platform = u16(font, record), encoding = u16(font, record + 2), language = u16(font, record + 4);
        uint16_t id = u16(font, record + 6), bytes = u16(font, record + 8), at = u16(font, record + 10);
        if (id != wanted || (size_t)strings + at + bytes > length) continue;
        int score = platform == 3 && (encoding == 1 || encoding == 0) ? (language == 0x409 ? 3 : 2) : platform == 1 ? 1 : 0;
        if (score <= best) continue;
        best = score;
        const uint8_t *text = font->data + table + strings + at;
        size_t n = 0;
        if (platform == 3) {
            for (uint16_t j = 0; j + 1 < bytes && n + 1 < size; j += 2) {
                uint16_t c = (uint16_t)(text[j] << 8 | text[j + 1]);
                out[n++] = c < 256 ? (char)c : '?';
            }
        } else {
            for (uint16_t j = 0; j < bytes && n + 1 < size; ++j) out[n++] = (char)text[j];
        }
        out[n] = 0;
    }
}

static uint32_t pick_cmap(const TtFont *font, uint32_t table, uint32_t length, bool *symbol)
{
    if (length < 4) return 0;
    uint16_t count = u16(font, table + 2);
    if ((size_t)4 + (size_t)count * 8 > length) return 0;
    uint32_t unicode = 0, symbol_table = 0;
    for (uint16_t i = 0; i < count; ++i) {
        uint32_t record = table + 4 + (uint32_t)i * 8;
        uint16_t platform = u16(font, record), encoding = u16(font, record + 2);
        uint32_t at = u32(font, record + 4);
        if (at >= length || u16(font, table + at) != 4) continue;
        if (platform == 3 && encoding == 1) unicode = table + at;
        if (platform == 3 && encoding == 0) symbol_table = table + at;
    }
    *symbol = !unicode && symbol_table;
    return unicode ? unicode : symbol_table;
}

bool tt_open(TtFont *font, const uint8_t *data, size_t size)
{
    memset(font, 0, sizeof *font);
    font->data = data;
    font->size = size;
    if (!data || size < 12 || (u32(font, 0) != 0x00010000 && u32(font, 0) != 0x74727565)) return false;
    uint32_t head, head_size, hhea, hhea_size, maxp, maxp_size, cmap, cmap_size, os2, os2_size, name, name_size;
    if (!find_table(font, "head", &head, &head_size) || head_size < 54 || !find_table(font, "hhea", &hhea, &hhea_size) ||
        hhea_size < 36 || !find_table(font, "maxp", &maxp, &maxp_size) || maxp_size < 6 ||
        !find_table(font, "loca", &font->loca, &font->loca_size) || !find_table(font, "glyf", &font->glyf, &font->glyf_size) ||
        !find_table(font, "hmtx", &font->hmtx, &font->hmtx_size) || !find_table(font, "cmap", &cmap, &cmap_size))
        return false;
    font->units_per_em = u16(font, head + 18);
    font->loca_format = s16(font, head + 50);
    font->italic = (u16(font, head + 44) & 2) != 0;
    font->hhea_ascender = s16(font, hhea + 4);
    font->hhea_descender = s16(font, hhea + 6);
    font->hhea_line_gap = s16(font, hhea + 8);
    font->advance_max = u16(font, hhea + 10);
    font->num_hmetrics = u16(font, hhea + 34);
    font->num_glyphs = u16(font, maxp + 4);
    if (font->units_per_em < 16 || !font->num_glyphs || !font->num_hmetrics ||
        (size_t)font->num_hmetrics * 4 > font->hmtx_size || (font->loca_format != 0 && font->loca_format != 1) ||
        (size_t)(font->num_glyphs + 1) * (font->loca_format ? 4 : 2) > font->loca_size)
        return false;
    font->win_ascent = (uint16_t)font->hhea_ascender;
    font->win_descent = (uint16_t)(-font->hhea_descender);
    font->weight_class = 400;
    if (find_table(font, "OS/2", &os2, &os2_size) && os2_size >= 78) {
        font->x_avg_char_width = s16(font, os2 + 2);
        font->weight_class = u16(font, os2 + 4);
        if (font->weight_class >= 1 && font->weight_class <= 9) font->weight_class *= 100;
        if ((u16(font, os2 + 62) & 0x20) && font->weight_class < 600) font->weight_class = 700;
        font->win_ascent = u16(font, os2 + 74);
        font->win_descent = u16(font, os2 + 76);
        if (u16(font, os2 + 62) & 1) font->italic = true;
    }
    font->cmap_table = pick_cmap(font, cmap, cmap_size, &font->symbol);
    if (!font->cmap_table) return false;
    if (find_table(font, "hdmx", &font->hdmx, &font->hdmx_size) && font->hdmx_size < 8) font->hdmx = 0;
    uint32_t gpos, gpos_size, kern, kern_size;
    font->positioning = find_table(font, "GPOS", &gpos, &gpos_size);
    if (find_table(font, "kern", &kern, &kern_size) && kern_size >= 18 && u16(font, kern) == 0 && u16(font, kern + 2) >= 1) {
        uint16_t length = u16(font, kern + 6), coverage = u16(font, kern + 8), pairs = u16(font, kern + 10);
        if ((coverage >> 8) == 0 && (coverage & 1) && length <= kern_size - 4 && (uint32_t)pairs * 6 + 14 <= length) {
            font->kern_pairs = kern + 18;
            font->kern_count = pairs;
        }
    }
    if (find_table(font, "name", &name, &name_size)) {
        read_name(font, name, name_size, 1, font->family, sizeof font->family);
        read_name(font, name, name_size, 2, font->subfamily, sizeof font->subfamily);
    }
    return true;
}

static const uint16_t cp1252[32] = {0x20ac, 0,      0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
                                    0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017d, 0,
                                    0,      0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
                                    0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0,      0x017e, 0x0178};

static uint16_t lookup(const TtFont *font, uint32_t code)
{
    uint32_t table = font->cmap_table;
    uint16_t segments = u16(font, table + 6) / 2;
    uint32_t ends = table + 14, starts = ends + segments * 2u + 2, deltas = starts + segments * 2u,
             ranges = deltas + segments * 2u;
    if ((size_t)ranges + segments * 2u > font->size) return 0;
    for (uint16_t i = 0; i < segments; ++i) {
        uint16_t end = u16(font, ends + i * 2u);
        if (code > end) continue;
        uint16_t start = u16(font, starts + i * 2u);
        if (code < start) return 0;
        uint16_t delta = u16(font, deltas + i * 2u), range = u16(font, ranges + i * 2u);
        if (!range) return (uint16_t)(code + delta);
        uint32_t at = ranges + i * 2u + range + (code - start) * 2u;
        uint16_t glyph = u16(font, at);
        return glyph ? (uint16_t)(glyph + delta) : 0;
    }
    return 0;
}

uint16_t tt_glyph(const TtFont *font, uint8_t ansi)
{
    uint16_t glyph;
    if (font->symbol) {
        glyph = lookup(font, 0xf000u + ansi);
        if (!glyph) glyph = lookup(font, ansi);
    } else {
        uint32_t code = ansi >= 0x80 && ansi < 0xa0 ? cp1252[ansi - 0x80] : ansi;
        glyph = code ? lookup(font, code) : 0;
    }
    return glyph < font->num_glyphs ? glyph : 0;
}

int tt_advance(const TtFont *font, uint16_t glyph)
{
    uint16_t index = glyph < font->num_hmetrics ? glyph : (uint16_t)(font->num_hmetrics - 1);
    return u16(font, font->hmtx + index * 4u);
}

int tt_kerning(const TtFont *font, uint16_t left, uint16_t right)
{
    uint32_t key = (uint32_t)left << 16 | right;
    int lo = 0, hi = (int)font->kern_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        uint32_t at = font->kern_pairs + (uint32_t)mid * 6;
        uint32_t pair = (uint32_t)u16(font, at) << 16 | u16(font, at + 2);
        if (pair == key) return s16(font, at + 4);
        if (pair < key) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

bool tt_has_device_advances(const TtFont *font, int ppem)
{
    return tt_device_advance(font, 0, ppem) >= 0;
}

int tt_device_advance(const TtFont *font, uint16_t glyph, int ppem)
{
    if (!font->hdmx || glyph >= font->num_glyphs) return -1;
    int16_t count = s16(font, font->hdmx + 2);
    uint32_t record = u32(font, font->hdmx + 4);
    if (count <= 0 || record < (uint32_t)font->num_glyphs + 2 || (uint64_t)count * record + 8 > font->hdmx_size)
        return -1;
    for (int16_t i = 0; i < count; ++i) {
        uint32_t at = font->hdmx + 8 + (uint32_t)i * record;
        if (font->data[at] == ppem) return font->data[at + 2 + glyph];
    }
    return -1;
}

static bool add_edge(TtOutline *out, double x0, double y0, double x1, double y1)
{
    if (y0 == y1) return true;
    if (out->count == out->capacity) {
        int capacity = out->capacity ? out->capacity * 2 : 64;
        TtEdge *grown = realloc(out->edges, (size_t)capacity * sizeof *grown);
        if (!grown) return false;
        out->edges = grown;
        out->capacity = capacity;
    }
    out->edges[out->count++] = (TtEdge){(float)x0, (float)y0, (float)x1, (float)y1};
    return true;
}

typedef struct Transform {
    double xx, xy, yx, yy, dx, dy;
} Transform;

typedef struct Point {
    double x, y;
    bool on;
} Point;

static bool quad(TtOutline *out, double px, double py, double cx, double cy, double qx, double qy)
{
    double length = fabs(px - cx) + fabs(py - cy) + fabs(cx - qx) + fabs(cy - qy);
    int steps = (int)ceil(sqrt(length * 4)) + 1;
    double x0 = px, y0 = py;
    for (int s = 1; s <= steps; ++s) {
        double u = (double)s / steps, a = (1 - u) * (1 - u), b = 2 * u * (1 - u), c = u * u;
        double x1 = a * px + b * cx + c * qx, y1 = a * py + b * cy + c * qy;
        if (!add_edge(out, x0, y0, x1, y1)) return false;
        x0 = x1;
        y0 = y1;
    }
    return true;
}

static bool emit_contour(TtOutline *out, const Point *points, int count, const Transform *t)
{
    if (count < 2) return true;
    Point *mapped = malloc(sizeof *mapped * (size_t)count);
    if (!mapped) return false;
    for (int i = 0; i < count; ++i) {
        mapped[i].x = points[i].x * t->xx + points[i].y * t->yx + t->dx;
        mapped[i].y = points[i].x * t->xy + points[i].y * t->yy + t->dy;
        mapped[i].on = points[i].on;
    }
    int first = 0;
    while (first < count && !mapped[first].on) ++first;
    double sx, sy;
    int total = count;
    if (first == count) {
        sx = (mapped[0].x + mapped[1].x) / 2;
        sy = (mapped[0].y + mapped[1].y) / 2;
        first = 0;
        total = count + 1;
    } else {
        sx = mapped[first].x;
        sy = mapped[first].y;
    }
    double px = sx, py = sy, cx = 0, cy = 0;
    bool control = false, ok = true;
    for (int n = 1; ok && n <= total; ++n) {
        const Point *p = &mapped[(first + n) % count];
        double qx = n == total ? sx : p->x, qy = n == total ? sy : p->y;
        bool on = n == total || p->on;
        if (!on) {
            if (control) {
                double mx = (cx + qx) / 2, my = (cy + qy) / 2;
                ok = quad(out, px, py, cx, cy, mx, my);
                px = mx;
                py = my;
            }
            cx = qx;
            cy = qy;
            control = true;
            continue;
        }
        ok = control ? quad(out, px, py, cx, cy, qx, qy) : add_edge(out, px, py, qx, qy);
        control = false;
        px = qx;
        py = qy;
    }
    free(mapped);
    return ok;
}

static bool glyph_range(const TtFont *font, uint16_t glyph, uint32_t *start, uint32_t *end)
{
    if (glyph >= font->num_glyphs) return false;
    if (font->loca_format) {
        *start = u32(font, font->loca + glyph * 4u);
        *end = u32(font, font->loca + glyph * 4u + 4);
    } else {
        *start = u16(font, font->loca + glyph * 2u) * 2u;
        *end = u16(font, font->loca + glyph * 2u + 2) * 2u;
    }
    return *start <= *end && *end <= font->glyf_size;
}

static bool load_glyph(const TtFont *font, uint16_t glyph, const Transform *t, TtOutline *out, int depth)
{
    uint32_t start, end;
    if (depth > 8 || !glyph_range(font, glyph, &start, &end)) return depth == 0 && glyph < font->num_glyphs;
    if (start == end) return true;
    uint32_t at = font->glyf + start, limit = font->glyf + end;
    if (end - start < 10) return false;
    int16_t contours = s16(font, at);
    if (contours < 0) {
        uint32_t p = at + 10;
        for (;;) {
            if (p + 4 > limit) return false;
            uint16_t flags = u16(font, p), component = u16(font, p + 2);
            p += 4;
            double ox, oy;
            if (flags & 1) {
                if (p + 4 > limit) return false;
                ox = s16(font, p);
                oy = s16(font, p + 2);
                p += 4;
            } else {
                if (p + 2 > limit) return false;
                ox = (int8_t)font->data[p];
                oy = (int8_t)font->data[p + 1];
                p += 2;
            }
            if (!(flags & 2)) ox = oy = 0;
            double a = 1, b = 0, c = 0, d = 1;
            if (flags & 8) {
                if (p + 2 > limit) return false;
                a = d = s16(font, p) / 16384.0;
                p += 2;
            } else if (flags & 0x40) {
                if (p + 4 > limit) return false;
                a = s16(font, p) / 16384.0;
                d = s16(font, p + 2) / 16384.0;
                p += 4;
            } else if (flags & 0x80) {
                if (p + 8 > limit) return false;
                a = s16(font, p) / 16384.0;
                b = s16(font, p + 2) / 16384.0;
                c = s16(font, p + 4) / 16384.0;
                d = s16(font, p + 6) / 16384.0;
                p += 8;
            }
            Transform inner = {a * t->xx + b * t->yx, a * t->xy + b * t->yy, c * t->xx + d * t->yx, c * t->xy + d * t->yy,
                               ox * t->xx + oy * t->yx + t->dx, ox * t->xy + oy * t->yy + t->dy};
            if (!load_glyph(font, component, &inner, out, depth + 1)) return false;
            if (!(flags & 0x20)) break;
        }
        return true;
    }
    uint32_t ends = at + 10;
    if (ends + contours * 2u + 2 > limit) return false;
    int points = contours ? u16(font, ends + (contours - 1) * 2u) + 1 : 0;
    uint16_t instructions = u16(font, ends + contours * 2u);
    uint32_t p = ends + contours * 2u + 2 + instructions;
    if (p > limit || points > 0xffff) return false;
    uint8_t *flags = malloc((size_t)(points ? points : 1));
    Point *list = malloc(sizeof *list * (size_t)(points ? points : 1));
    bool ok = flags && list;
    for (int i = 0; ok && i < points;) {
        if (p >= limit) { ok = false; break; }
        uint8_t f = font->data[p++];
        flags[i++] = f;
        if (f & 8) {
            if (p >= limit) { ok = false; break; }
            uint8_t repeat = font->data[p++];
            while (repeat-- && i < points) flags[i++] = f;
        }
    }
    int32_t value = 0;
    for (int i = 0; ok && i < points; ++i) {
        uint8_t f = flags[i];
        if (f & 2) {
            if (p >= limit) { ok = false; break; }
            value += f & 16 ? font->data[p] : -font->data[p];
            ++p;
        } else if (!(f & 16)) {
            if (p + 2 > limit) { ok = false; break; }
            value += s16(font, p);
            p += 2;
        }
        list[i].x = value;
        list[i].on = f & 1;
    }
    value = 0;
    for (int i = 0; ok && i < points; ++i) {
        uint8_t f = flags[i];
        if (f & 4) {
            if (p >= limit) { ok = false; break; }
            value += f & 32 ? font->data[p] : -font->data[p];
            ++p;
        } else if (!(f & 32)) {
            if (p + 2 > limit) { ok = false; break; }
            value += s16(font, p);
            p += 2;
        }
        list[i].y = value;
    }
    int first = 0;
    for (int c = 0; ok && c < contours; ++c) {
        int last = u16(font, ends + c * 2u);
        if (last < first || last >= points) { ok = false; break; }
        ok = emit_contour(out, list + first, last - first + 1, t);
        first = last + 1;
    }
    free(flags);
    free(list);
    return ok;
}

bool tt_outline(const TtFont *font, uint16_t glyph, double scale_x, double scale_y, double skew, TtOutline *out)
{
    Transform t = {scale_x, 0, skew * scale_y, -scale_y, 0, 0};
    return load_glyph(font, glyph, &t, out, 0);
}

void tt_outline_free(TtOutline *outline)
{
    free(outline->edges);
    memset(outline, 0, sizeof *outline);
}

typedef struct Crossing {
    float x;
    int winding;
} Crossing;

static int cmp_crossing(const void *a, const void *b)
{
    float x = ((const Crossing *)a)->x, y = ((const Crossing *)b)->x;
    return x < y ? -1 : x > y;
}

static int crossings_at(const TtOutline *outline, double offset, double at, bool columns, Crossing *list)
{
    int n = 0;
    for (int i = 0; i < outline->count; ++i) {
        const TtEdge *e = &outline->edges[i];
        double a0 = columns ? e->x0 : e->y0, a1 = columns ? e->x1 : e->y1;
        double b0 = columns ? e->y0 : e->x0, b1 = columns ? e->y1 : e->x1;
        a0 += offset;
        a1 += offset;
        if (a0 == a1) continue;
        int winding = a1 > a0 ? 1 : -1;
        double lo = a0 < a1 ? a0 : a1, hi = a0 < a1 ? a1 : a0;
        if (at < lo || at >= hi) continue;
        list[n].x = (float)(b0 + (b1 - b0) * (at - a0) / (a1 - a0));
        list[n].winding = winding;
        ++n;
    }
    qsort(list, (size_t)n, sizeof *list, cmp_crossing);
    return n;
}

void tt_rasterize(const TtOutline *outline, double dx, double dy, int width, int height, int samples, uint8_t *cells)
{
    memset(cells, 0, (size_t)width * (size_t)height);
    if (!outline->count || width <= 0 || height <= 0) return;
    Crossing *list = malloc(sizeof *list * (size_t)outline->count);
    if (!list) return;
    for (int row = 0; row < height; ++row) {
        for (int k = 0; k < samples; ++k) {
            double y = row + (k + 0.5) / samples;
            int n = crossings_at(outline, dy, y, false, list);
            int winding = 0;
            for (int i = 0; i + 1 < n; ++i) {
                winding += list[i].winding;
                if (!winding) continue;
                double xa = list[i].x + dx, xb = list[i + 1].x + dx;
                int first = (int)ceil(xa * samples - 0.5), last = (int)ceil(xb * samples - 0.5);
                if (first < 0) first = 0;
                if (last > width * samples) last = width * samples;
                for (int s = first; s < last; ++s) ++cells[(size_t)row * width + s / samples];
                if (samples == 1 && first >= last) {
                    int x = (int)floor((xa + xb) / 2);
                    if (x >= 0 && x < width) cells[(size_t)row * width + x] = 1;
                }
            }
        }
    }
    if (samples == 1) {
        for (int col = 0; col < width; ++col) {
            int n = crossings_at(outline, dx, col + 0.5, true, list);
            int winding = 0;
            for (int i = 0; i + 1 < n; ++i) {
                winding += list[i].winding;
                if (!winding) continue;
                double ya = list[i].x + dy, yb = list[i + 1].x + dy;
                if (ceil(ya - 0.5) < ceil(yb - 0.5)) continue;
                int y = (int)floor((ya + yb) / 2);
                if (y >= 0 && y < height) cells[(size_t)y * width + col] = 1;
            }
        }
        for (size_t i = 0; i < (size_t)width * height; ++i) cells[i] = cells[i] ? 1 : 0;
    }
    free(list);
}
