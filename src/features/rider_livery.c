#include "rider_livery.h"

#include <windows.h>
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const uint32_t rr95_livery_swatches[RR_LIVERY_SWATCHES] = {
    0xf5f5f5, 0xd2c8be, 0xb4b4b8, 0x78787c, 0x404044, 0x161618, 0x997554,
    0xe61e1e, 0xaa0c0c, 0x6e0810, 0x721626, 0x964614, 0xc8a028, 0xaa8c28, 0x6e501e,
    0x593a1a, 0x6e8c1e, 0x509907, 0x289632, 0x1a6428, 0x59591a, 0x145a5a, 0x418cd8,
    0x2d6399, 0x2d3f99, 0x1e2864, 0x545f99, 0x765499, 0x50288c, 0x441a59, 0x8c286e
};
const uint8_t rr95_livery_part_first[RR_LIVERY_PARTS] = {2, 9, 15, 21};
const uint8_t rr95_livery_part_count[RR_LIVERY_PARTS] = {3, 5, 5, 4};

static const char *const part_words[RR_LIVERY_PARTS] = {"helmet", "stripe", "suit", "bike"};
static const char *const source_words[RR_PAINT_COLOR] = {"scheme", "pc", "fixed", "saturn"};

static float linear(unsigned value)
{
    float u = value / 255.0f;
    return u > 0.04045f ? powf((u + 0.055f) / 1.055f, 2.4f) : u / 12.92f;
}

static unsigned encode(float value)
{
    if (value <= 0) return 0;
    if (value >= 1) return 255;
    float u = value > 0.0031308f ? 1.055f * powf(value, 1 / 2.4f) - 0.055f : 12.92f * value;
    return (unsigned)lroundf(u * 255);
}

static float luminance(const uint8_t rgb[3])
{
    return 0.2126f * linear(rgb[0]) + 0.7152f * linear(rgb[1]) + 0.0722f * linear(rgb[2]);
}

static float lab_curve(float t)
{
    return t > 0.008856f ? cbrtf(t) : 7.787f * t + 16.0f / 116;
}

static void to_lab(unsigned r, unsigned g, unsigned b, float out[3])
{
    float lr = linear(r), lg = linear(g), lb = linear(b);
    float x = lab_curve((0.4124f * lr + 0.3576f * lg + 0.1805f * lb) / 0.9505f);
    float y = lab_curve(0.2126f * lr + 0.7152f * lg + 0.0722f * lb);
    float z = lab_curve((0.0193f * lr + 0.1192f * lg + 0.9505f * lb) / 1.089f);
    out[0] = 116 * y - 16;
    out[1] = 500 * (x - y);
    out[2] = 200 * (y - z);
}

static int compare_float(const void *a, const void *b)
{
    float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

static void build_tones(RRLiveryContext *context, const RRSkinRows *pc)
{
    for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
        float reference[RR_LIVERY_ROWS];
        int first = rr95_livery_part_first[part], count = rr95_livery_part_count[part];
        for (int row = 0; row < RR_LIVERY_ROWS; ++row) {
            float sum = 0;
            for (int shade = 2; shade < 6; ++shade)
                for (int k = 0; k < count; ++k)
                    sum += luminance(context->rgb[(*pc)[row][shade * RR_LIVERY_SHADE_STEP + first + k]]);
            reference[row] = sum / (4 * count);
        }
        for (int shade = 0; shade < RR_LIVERY_SHADES; ++shade)
            for (int k = 0; k < count; ++k) {
                int cell = shade * RR_LIVERY_SHADE_STEP + first + k;
                float values[RR_LIVERY_ROWS];
                int used = 0;
                for (int row = 0; row < RR_LIVERY_ROWS; ++row)
                    if (reference[row] > 0.003f)
                        values[used++] = luminance(context->rgb[(*pc)[row][cell]]) / reference[row];
                if (!used) {
                    context->tone[cell] = 0;
                    continue;
                }
                qsort(values, (size_t)used, sizeof *values, compare_float);
                context->tone[cell] = used % 2 ? values[used / 2] : (values[used / 2 - 1] + values[used / 2]) / 2;
            }
    }
}

bool rr95_livery_context_init(RRLiveryContext *context, const RRSkinRows *pc, const RRSkinRows *fixed,
                              const RRSkinRows *saturn, const uint8_t palette[1024])
{
    memset(context, 0, sizeof *context);
    if (!pc || !fixed || !saturn || !palette) return false;
    context->sets[RR_PAINT_PC] = pc;
    context->sets[RR_PAINT_FIXED] = fixed;
    context->sets[RR_PAINT_SATURN] = saturn;
    for (int i = 0; i < 256; ++i) {
        memcpy(context->rgb[i], palette + i * 4, 3);
        to_lab(context->rgb[i][0], context->rgb[i][1], context->rgb[i][2], context->lab[i]);
    }
    bool used[256] = {false};
    for (int row = 0; row < RR_LIVERY_ROWS; ++row)
        for (int i = 0; i < 256; ++i) used[(*pc)[row][i]] = true;
    for (int i = 1; i < 256; ++i)
        if (used[i]) context->candidates[context->candidate_count++] = (uint8_t)i;
    if (!context->candidate_count) return false;
    build_tones(context, pc);
    context->ready = true;
    return true;
}

static uint8_t nearest_rgb(const RRLiveryContext *context, unsigned r, unsigned g, unsigned b)
{
    float lab[3], best = INFINITY;
    uint8_t index = context->candidates[0];
    to_lab(r, g, b, lab);
    for (int i = 0; i < context->candidate_count; ++i) {
        const float *c = context->lab[context->candidates[i]];
        float d = (c[0] - lab[0]) * (c[0] - lab[0]) + (c[1] - lab[1]) * (c[1] - lab[1]) +
                  (c[2] - lab[2]) * (c[2] - lab[2]);
        if (d < best) {
            best = d;
            index = context->candidates[i];
        }
    }
    return index;
}

uint8_t rr95_livery_nearest(const RRLiveryContext *context, uint32_t rgb)
{
    return nearest_rgb(context, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}

static float brightness_scale(int brightness)
{
    return powf(1.25f, (float)brightness);
}

static uint32_t lit_rgb(float r, float g, float b)
{
    float top = fmaxf(r, fmaxf(g, b));
    if (top > 1) {
        float white = fminf(1, (top - 1) / top * 0.8f);
        r = r / top * (1 - white) + white;
        g = g / top * (1 - white) + white;
        b = b / top * (1 - white) + white;
    }
    return encode(r) << 16 | encode(g) << 8 | encode(b);
}

static uint8_t lit(const RRLiveryContext *context, float r, float g, float b)
{
    uint32_t rgb = lit_rgb(r, g, b);
    return nearest_rgb(context, rgb >> 16, (rgb >> 8) & 255, rgb & 255);
}

uint32_t rr95_livery_true_shade(uint32_t rgb, float tone)
{
    return lit_rgb(linear((rgb >> 16) & 255) * tone, linear((rgb >> 8) & 255) * tone, linear(rgb & 255) * tone);
}

uint32_t rr95_livery_hsv_rgb(float hue, float saturation, float value)
{
    hue = fmodf(hue, 360.0f);
    if (hue < 0) hue += 360.0f;
    saturation = fminf(1, fmaxf(0, saturation));
    value = fminf(1, fmaxf(0, value));
    float c = value * saturation, x = c * (1 - fabsf(fmodf(hue / 60.0f, 2) - 1)), m = value - c, r = 0, g = 0, b = 0;
    if (hue < 60) r = c, g = x;
    else if (hue < 120) r = x, g = c;
    else if (hue < 180) g = c, b = x;
    else if (hue < 240) g = x, b = c;
    else if (hue < 300) r = x, b = c;
    else r = c, b = x;
    return (uint32_t)lroundf((r + m) * 255) << 16 | (uint32_t)lroundf((g + m) * 255) << 8 |
           (uint32_t)lroundf((b + m) * 255);
}

void rr95_livery_rgb_hsv(uint32_t rgb, float *hue, float *saturation, float *value)
{
    int r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
    int top = r > g ? (r > b ? r : b) : (g > b ? g : b), low = r < g ? (r < b ? r : b) : (g < b ? g : b);
    float delta = (float)(top - low), h = 0;
    if (delta > 0) {
        if (top == r) h = 60.0f * (g - b) / delta;
        else if (top == g) h = 60.0f * (b - r) / delta + 120.0f;
        else h = 60.0f * (r - g) / delta + 240.0f;
        if (h < 0) h += 360.0f;
    }
    if (hue) *hue = h;
    if (saturation) *saturation = top ? delta / top : 0;
    if (value) *value = top / 255.0f;
}

static uint8_t colored(const RRLiveryContext *context, uint32_t rgb, float tone)
{
    uint32_t shade = rr95_livery_true_shade(rgb, tone);
    return nearest_rgb(context, shade >> 16, (shade >> 8) & 255, shade & 255);
}

static uint8_t scaled(const RRLiveryContext *context, uint8_t index, float scale)
{
    const uint8_t *c = context->rgb[index];
    return lit(context, linear(c[0]) * scale, linear(c[1]) * scale, linear(c[2]) * scale);
}

uint32_t rr95_livery_shade(const RRLiveryContext *context, uint32_t rgb, float tone)
{
    uint8_t index = colored(context, rgb, tone);
    const uint8_t *c = context->rgb[index];
    return (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
}

static void paint_part(const RRLiveryContext *context, const RRPartPaint *paint, int part, const RRSkinRows *current,
                       int own_row, uint8_t out[256])
{
    int first = rr95_livery_part_first[part], count = rr95_livery_part_count[part];
    float scale = brightness_scale(paint->brightness);
    const RRSkinRows *table = paint->source == RR_PAINT_CURRENT ? current :
                              paint->source < RR_PAINT_COLOR ? context->sets[paint->source] : NULL;
    int row = paint->row < RR_LIVERY_ROWS ? paint->row : own_row;
    for (int shade = 0; shade < RR_LIVERY_SHADES; ++shade)
        for (int k = 0; k < count; ++k) {
            int cell = shade * RR_LIVERY_SHADE_STEP + first + k;
            if (paint->source == RR_PAINT_COLOR) out[cell] = colored(context, paint->rgb, context->tone[cell] * scale);
            else if (table) out[cell] = paint->brightness ? scaled(context, (*table)[row][cell],
                                                                   scale) : (*table)[row][cell];
        }
}

void rr95_livery_build(const RRLiveryContext *context, const RRLivery *livery, const RRSkinRows *current, int own_row,
                       uint8_t out[256])
{
    if (own_row < 0 || own_row >= RR_LIVERY_ROWS) own_row = 0;
    memcpy(out, (*current)[own_row], 256);
    if (!context || !context->ready || !livery) return;
    for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
        const RRPartPaint *paint = &livery->parts[part];
        if (paint->source == RR_PAINT_CURRENT && paint->row == RR_LIVERY_OWN_ROW && !paint->brightness) continue;
        if (part == RR_LIVERY_STRIPE && livery->stripe_off) continue;
        paint_part(context, paint, part, current, own_row, out);
    }
    if (!livery->stripe_off) return;
    int stripe = rr95_livery_part_first[RR_LIVERY_STRIPE], suit = rr95_livery_part_first[RR_LIVERY_SUIT];
    for (int shade = 0; shade < RR_LIVERY_SHADES; ++shade)
        for (int k = 0; k < rr95_livery_part_count[RR_LIVERY_STRIPE]; ++k)
            out[shade * RR_LIVERY_SHADE_STEP + stripe + k] = out[shade * RR_LIVERY_SHADE_STEP + suit + k];
}

bool rr95_livery_true_colors(const RRLiveryContext *context, const RRLivery *livery, uint32_t out[256])
{
    memset(out, 0, 256 * sizeof *out);
    if (!context || !context->ready || !livery) return false;
    bool any = false;
    for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
        int from = part == RR_LIVERY_STRIPE && livery->stripe_off ? RR_LIVERY_SUIT : part;
        const RRPartPaint *paint = &livery->parts[from];
        if (paint->source != RR_PAINT_COLOR) continue;
        int first = rr95_livery_part_first[part], source = rr95_livery_part_first[from];
        float scale = brightness_scale(paint->brightness);
        for (int shade = 0; shade < RR_LIVERY_SHADES; ++shade)
            for (int k = 0; k < rr95_livery_part_count[part]; ++k) {
                int cell = shade * RR_LIVERY_SHADE_STEP + source + k;
                out[shade * RR_LIVERY_SHADE_STEP + first + k] =
                    RR_LIVERY_TRUE | rr95_livery_true_shade(paint->rgb, context->tone[cell] * scale);
            }
        any = true;
    }
    return any;
}

void rr95_livery_original(RRLivery *livery)
{
    memset(livery, 0, sizeof *livery);
    for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
        livery->parts[part].source = RR_PAINT_CURRENT;
        livery->parts[part].row = RR_LIVERY_OWN_ROW;
    }
}

void rr95_livery_scheme(RRLivery *livery, RRPaintSource source, uint8_t row)
{
    rr95_livery_original(livery);
    for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
        livery->parts[part].source = (uint8_t)source;
        livery->parts[part].row = row;
    }
}

static uint32_t next_random(uint32_t *seed)
{
    *seed = *seed * 1664525u + 1013904223u;
    return *seed >> 8;
}

void rr95_livery_random(RRLivery *livery, uint32_t *seed)
{
    rr95_livery_original(livery);
    for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
        livery->parts[part].source = RR_PAINT_COLOR;
        livery->parts[part].rgb = rr95_livery_swatches[next_random(seed) % RR_LIVERY_SWATCHES];
    }
    livery->stripe_off = next_random(seed) % 4 == 0;
}

static bool same_part(const RRPartPaint *a, const RRPartPaint *b)
{
    if (a->source != b->source || a->brightness != b->brightness) return false;
    return a->source == RR_PAINT_COLOR ? a->rgb == b->rgb : a->row == b->row;
}

bool rr95_livery_same(const RRLivery *a, const RRLivery *b)
{
    if (a->stripe_off != b->stripe_off) return false;
    for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
        if (part == RR_LIVERY_STRIPE && a->stripe_off) continue;
        if (!same_part(&a->parts[part], &b->parts[part])) return false;
    }
    return true;
}

bool rr95_livery_in_use(const RRLivery *livery)
{
    return !livery->off && !rr95_livery_is_original(livery);
}

bool rr95_livery_is_original(const RRLivery *livery)
{
    RRLivery original;
    rr95_livery_original(&original);
    return rr95_livery_same(livery, &original);
}

static size_t append(char *out, size_t capacity, size_t used, const char *format, ...)
{
    if (used >= capacity) return used;
    va_list args;
    va_start(args, format);
    int written = vsnprintf(out + used, capacity - used, format, args);
    va_end(args);
    if (written < 0) return capacity;
    return used + (size_t)written;
}

size_t rr95_livery_format(const RRLivery *livery, bool with_name, char *out, size_t capacity)
{
    if (!capacity) return 0;
    *out = 0;
    size_t used = 0;
    if (with_name && livery->name[0]) used = append(out, capacity, used, "%s: ", livery->name);
    for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
        const RRPartPaint *paint = &livery->parts[part];
        used = append(out, capacity, used, "%s%s ", part ? ", " : "", part_words[part]);
        if (paint->source == RR_PAINT_COLOR) used = append(out, capacity, used, "%06x",
                                                           (unsigned)(paint->rgb & 0xffffff));
        else if (paint->source == RR_PAINT_CURRENT && paint->row == RR_LIVERY_OWN_ROW) used = append(out, capacity,
                                                                                                     used, "own");
        else if (paint->row == RR_LIVERY_OWN_ROW) used = append(out, capacity, used, "%s own",
                                                                source_words[paint->source]);
        else used = append(out, capacity, used, "%s %d", source_words[paint->source], paint->row + 1);
        if (paint->brightness) used = append(out, capacity, used, " %+d", paint->brightness);
    }
    if (livery->stripe_off) used = append(out, capacity, used, ", stripe off");
    if (livery->off && !rr95_livery_is_original(livery)) used = append(out, capacity, used, ", custom off");
    return used < capacity ? used : capacity - 1;
}

static const char *skip_spaces(const char *p)
{
    while (*p == ' ' || *p == '\t') ++p;
    return p;
}

static bool word(const char **cursor, const char *expected)
{
    const char *p = skip_spaces(*cursor);
    size_t length = strlen(expected);
    if (_strnicmp(p, expected, length) || isalnum((unsigned char)p[length])) return false;
    *cursor = p + length;
    return true;
}

static bool parse_paint(const char **cursor, RRPartPaint *paint)
{
    memset(paint, 0, sizeof *paint);
    const char *p = skip_spaces(*cursor);
    if (word(&p, "own")) {
        paint->source = RR_PAINT_CURRENT;
        paint->row = RR_LIVERY_OWN_ROW;
    } else {
        int source = -1;
        for (int i = 0; i < RR_PAINT_COLOR && source < 0; ++i)
            if (word(&p, source_words[i])) source = i;
        if (source >= 0) {
            paint->source = (uint8_t)source;
            if (word(&p, "own")) {
                paint->row = RR_LIVERY_OWN_ROW;
            } else {
                char *end;
                long row = strtol(skip_spaces(p), &end, 10);
                if (end == skip_spaces(p) || row < 1 || row > RR_LIVERY_ROWS) return false;
                paint->row = (uint8_t)(row - 1);
                p = end;
            }
        } else {
            p = skip_spaces(p);
            for (int i = 0; i < 6; ++i)
                if (!isxdigit((unsigned char)p[i])) return false;
            if (isalnum((unsigned char)p[6])) return false;
            char digits[7];
            memcpy(digits, p, 6);
            digits[6] = 0;
            paint->source = RR_PAINT_COLOR;
            paint->rgb = (uint32_t)strtoul(digits, NULL, 16);
            p += 6;
        }
    }
    p = skip_spaces(p);
    if (*p == '+' || *p == '-') {
        char *end;
        long value = strtol(p, &end, 10);
        if (end == p + 1 || value < -RR_LIVERY_BRIGHTNESS || value > RR_LIVERY_BRIGHTNESS) return false;
        paint->brightness = (int8_t)value;
        p = end;
    }
    *cursor = p;
    return true;
}

bool rr95_livery_parse(const char *text, RRLivery *out)
{
    if (!text) return false;
    RRLivery livery;
    rr95_livery_original(&livery);
    const char *p = skip_spaces(text);
    const char *colon = strchr(p, ':');
    if (colon) {
        size_t length = (size_t)(colon - p);
        while (length && (p[length - 1] == ' ' || p[length - 1] == '\t')) --length;
        if (length >= sizeof livery.name) length = sizeof livery.name - 1;
        memcpy(livery.name, p, length);
        livery.name[length] = 0;
        rr95_livery_clean_name(livery.name);
        p = colon + 1;
    }
    bool seen[RR_LIVERY_PARTS] = {false}, switched = false;
    for (;;) {
        p = skip_spaces(p);
        if (!*p || *p == '\r' || *p == '\n') break;
        const char *flag = p;
        if (word(&flag, "custom")) {
            if (word(&flag, "off")) livery.off = true;
            else if (word(&flag, "on")) livery.off = false;
            else return false;
            switched = true;
            p = skip_spaces(flag);
            if (*p == ',') ++p;
            else if (*p && *p != '\r' && *p != '\n') return false;
            continue;
        }
        flag = p;
        bool off = word(&flag, "stripe") && word(&flag, "off");
        flag = off ? flag : p;
        bool matched = !off && word(&flag, "stripe") && word(&flag, "matches");
        if (matched && !word(&flag, "suit")) return false;
        if (off || matched) {
            livery.stripe_off = true;
            p = flag;
        } else {
            p = skip_spaces(p);
            int part = -1;
            for (int i = 0; i < RR_LIVERY_PARTS && part < 0; ++i) {
                const char *q = p;
                if (word(&q, part_words[i])) {
                    part = i;
                    p = q;
                }
            }
            if (part < 0 || seen[part] || !parse_paint(&p, &livery.parts[part])) return false;
            seen[part] = true;
        }
        p = skip_spaces(p);
        if (*p == ',') ++p;
        else if (*p && *p != '\r' && *p != '\n') return false;
    }
    if (!switched) livery.off = rr95_livery_is_original(&livery);
    *out = livery;
    return true;
}

void rr95_livery_clean_name(char *name)
{
    char *write = name;
    for (const char *read = name; *read; ++read) {
        unsigned char c = (unsigned char)*read;
        if (c < 32 || c == ':' || c == ',' || c == ';' || c == '#' || c == '"' || c == '\\') continue;
        if (c == ' ' && (write == name || write[-1] == ' ')) continue;
        *write++ = (char)c;
    }
    while (write > name && write[-1] == ' ') --write;
    *write = 0;
}

bool rr95_livery_read_file(const char *path, RRLivery *out)
{
    FILE *file = path ? fopen(path, "rb") : NULL;
    if (!file) return false;
    char line[RR_LIVERY_TEXT * 2];
    size_t size = fread(line, 1, sizeof line - 1, file);
    fclose(file);
    if (!size || memchr(line, 0, size)) return false;
    line[size] = 0;
    char *end = strpbrk(line, "\r\n");
    if (end) *end = 0;
    else if (size == sizeof line - 1) return false;
    return rr95_livery_parse(line, out);
}

bool rr95_livery_write_file(const char *path, const RRLivery *livery)
{
    char text[RR_LIVERY_TEXT], temporary[1024];
    if (!path || snprintf(temporary, sizeof temporary, "%s.tmp", path) >= (int)sizeof temporary) return false;
    rr95_livery_format(livery, false, text, sizeof text);
    FILE *file = fopen(temporary, "wb");
    if (!file) return false;
    bool ok = fprintf(file, "%s\r\n", text) > 0;
    ok = fclose(file) == 0 && ok;
    if (ok) ok = MoveFileExA(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) remove(temporary);
    return ok;
}
