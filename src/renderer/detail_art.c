#include "detail_art.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct DetailFolder {
    const char *name;
    int x, y, width, height;
} DetailFolder;

static const DetailFolder folders[] = {{"Postcard", 243, 0, 397, 480}, {"Street", 146, 230, 258, 250}};

static bool same_text(const char *a, size_t length, const char *b)
{
    if (strlen(b) != length) return false;
    for (size_t i = 0; i < length; ++i)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    return true;
}

static const char *last_separator(const char *begin, const char *end)
{
    for (const char *p = end; p > begin; --p)
        if (p[-1] == '\\' || p[-1] == '/') return p - 1;
    return NULL;
}

static const DetailFolder *folder_of(const char *path, const char **folder, const char **name)
{
    if (!path) return NULL;
    const char *slash = last_separator(path, path + strlen(path));
    const char *parent = slash ? last_separator(path, slash) : NULL;
    const char *start = parent ? parent + 1 : path;
    if (!slash) return NULL;
    size_t stem = strcspn(slash + 1, "-.");
    if (same_text(slash + 1, stem, "BASE")) return NULL;
    for (size_t i = 0; i < sizeof folders / sizeof folders[0]; ++i)
        if (same_text(start, (size_t)(slash - start), folders[i].name)) {
            *folder = start;
            *name = slash + 1;
            return &folders[i];
        }
    return NULL;
}

bool rr_detail_art_is_detail(uint32_t width, uint32_t height)
{
    return width && height && (uint64_t)width * 3 < (uint64_t)height * 4;
}

static bool readable(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    fclose(file);
    return true;
}

static bool region_path(const char *path, char *rect, size_t size)
{
    const char *folder = NULL, *name = NULL;
    if (folder_of(path, &folder, &name) != &folders[1]) return false;
    const char *dot = strrchr(name, '.');
    if (!dot || !same_text(dot, strlen(dot), ".png")) return false;
    int n = snprintf(rect, size, "%.*s.rect", (int)(dot - path), path);
    return n > 0 && (size_t)n < size;
}

bool rr_detail_art_has_region(const char *path)
{
    char rect[1024];
    return region_path(path, rect, sizeof rect) && readable(rect);
}

static bool region_place(const char *path, uint32_t bw, uint32_t bh, uint32_t width, uint32_t height,
                         uint32_t *x, uint32_t *y)
{
    char rect[1024], line[96];
    if (!region_path(path, rect, sizeof rect)) return false;
    FILE *file = fopen(rect, "rb");
    if (!file) return false;
    bool loaded = fgets(line, sizeof line, file) != NULL;
    int extra;
    do { extra = fgetc(file); } while (extra != EOF && isspace((unsigned char)extra));
    fclose(file);
    if (!loaded || extra != EOF || strncmp(line, "RR95_REGION ", 12)) return false;
    char *p = line + 12;
    unsigned long values[5];
    for (int i = 0; i < 5; ++i) {
        while (isspace((unsigned char)*p)) ++p;
        if (!isdigit((unsigned char)*p)) return false;
        char *end;
        values[i] = strtoul(p, &end, 10);
        if (values[i] > 65536 || (*end && !isspace((unsigned char)*end))) return false;
        p = end;
    }
    while (isspace((unsigned char)*p)) ++p;
    if (*p || values[0] != 1 || values[3] != bw || values[4] != bh ||
        width > bw || height > bh || values[1] > bw - width || values[2] > bh - height) return false;
    *x = (uint32_t)values[1];
    *y = (uint32_t)values[2];
    return true;
}

bool rr_detail_art_is_postcard(const char *path)
{
    const char *folder = NULL, *name = NULL;
    const DetailFolder *rule = folder_of(path, &folder, &name);
    return rule == &folders[0];
}

bool rr_detail_art_is_postcard_left(const char *path)
{
    if (!path) return false;
    const char *slash = last_separator(path, path + strlen(path));
    const char *name = slash ? slash + 1 : path;
    return same_text(name, strcspn(name, "-."), "Postcard");
}

static bool png_dimensions(const char *path, uint32_t *width, uint32_t *height)
{
    static const uint8_t signature[16] = {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a,
                                         0, 0, 0, 13, 0x49, 0x48, 0x44, 0x52};
    uint8_t header[24];
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    size_t got = fread(header, 1, sizeof header, file);
    fclose(file);
    if (got != sizeof header || memcmp(header, signature, sizeof signature)) return false;
    *width = (uint32_t)header[16] << 24 | (uint32_t)header[17] << 16 | (uint32_t)header[18] << 8 | header[19];
    *height = (uint32_t)header[20] << 24 | (uint32_t)header[21] << 16 | (uint32_t)header[22] << 8 | header[23];
    return *width && *height && *width <= 65536 && *height <= 65536;
}

bool rr_detail_art_left_canvas(const char *path, uint32_t width, uint32_t height, uint32_t *canvas_width)
{
    if (!rr_detail_art_is_postcard_left(path) || !canvas_width || width > 65536) return false;
    const char *slash = last_separator(path, path + strlen(path));
    const char *name = slash ? slash + 1 : path;
    const char *suffix = name + strcspn(name, "-.");
    static const char *const scenes[] = {"Klub", "City"};
    for (size_t i = 0; i < sizeof scenes / sizeof scenes[0]; ++i) {
        char right[1024];
        int n = snprintf(right, sizeof right, "%.*sPostcard/%s%s", (int)(name - path), path, scenes[i], suffix);
        uint32_t rw, rh;
        if (n > 0 && (size_t)n < sizeof right && png_dimensions(right, &rw, &rh) && rh == height &&
            rr_detail_art_is_detail(rw, rh) && rw <= 65536 - width) {
            *canvas_width = width + rw;
            return true;
        }
    }
    return false;
}

bool rr_detail_art_size(const char *path, uint32_t *width, uint32_t *height)
{
    if (!path || !width || !height || !png_dimensions(path, width, height)) return false;
    if (!rr_detail_art_is_detail(*width, *height) && !rr_detail_art_has_region(path)) return true;
    if (rr_detail_art_is_postcard_left(path)) return rr_detail_art_left_canvas(path, *width, *height, width);
    char base[1024];
    uint32_t bw, bh;
    if (!rr_detail_art_base(path, base, sizeof base))
        return !rr_detail_art_is_postcard(path) && !rr_detail_art_has_region(path);
    return png_dimensions(base, &bw, &bh) && rr_detail_art_canvas(path, bw, bh, *width, *height, width, height);
}

bool rr_detail_art_base(const char *path, char *base, size_t base_size)
{
    const char *folder = NULL, *name = NULL;
    const DetailFolder *rule = folder_of(path, &folder, &name);
    if (!base || !rule) return false;
    static const char *const suffixes[] = {"-wide.png", ".png"};
    int prefix = (int)(folder - path), dir = (int)(name - path - 1), length = (int)(name - folder - 1);
    const char *suffix = name + strcspn(name, "-.");
    bool wide = same_text(suffix, strlen(suffix), "-wide.png");
    bool region = rule == &folders[1] && rr_detail_art_has_region(path);
    if (rule == &folders[0] || region) for (int i = 0; i < 2; ++i) {
        int suffix_index = region ? i : i ^ !wide;
        int n = snprintf(base, base_size, "%.*s%.*s%s", prefix, path, length, folder, suffixes[suffix_index]);
        uint32_t w, h;
        if (n > 0 && (size_t)n < base_size && png_dimensions(base, &w, &h) &&
            (region || rr_detail_art_is_detail(w, h))) return true;
    }
    if (rule == &folders[0]) return false;
    for (int i = 0; i < 4; ++i) {
        int suffix_index = i % 2;
        int n = i < 2 ? snprintf(base, base_size, "%.*s%cBASE%s", dir, path, path[dir], suffixes[suffix_index])
                      : snprintf(base, base_size, "%.*s%.*s%s", prefix, path, length, folder, suffixes[suffix_index]);
        if (n > 0 && (size_t)n < base_size && readable(base)) return true;
    }
    return false;
}

bool rr_detail_art_canvas(const char *path, uint32_t base_width, uint32_t base_height, uint32_t width,
                          uint32_t height, uint32_t *canvas_width, uint32_t *canvas_height)
{
    if (!canvas_width || !canvas_height || !base_width || !base_height || !width || !height) return false;
    if (rr_detail_art_is_postcard(path)) {
        if (!rr_detail_art_is_detail(base_width, base_height) || height != base_height ||
            base_width > 65536 || width > 65536 - base_width) return false;
        *canvas_width = base_width + width;
        *canvas_height = height;
        return true;
    }
    uint32_t x, y;
    if (!rr_detail_art_place(path, base_width, base_height, width, height, &x, &y)) return false;
    *canvas_width = base_width;
    *canvas_height = base_height;
    return true;
}

static long nearest(double value)
{
    return (long)floor(value + 0.5);
}

bool rr_detail_art_place(const char *path, uint32_t base_width, uint32_t base_height, uint32_t width,
                         uint32_t height, uint32_t *x, uint32_t *y)
{
    const char *folder = NULL, *name = NULL;
    const DetailFolder *rule = folder_of(path, &folder, &name);
    if (!rule || !x || !y || !base_height || !width || !height) return false;
    if (rr_detail_art_has_region(path)) return region_place(path, base_width, base_height, width, height, x, y);
    if (rule == &folders[0]) {
        uint32_t cw, ch;
        if (!rr_detail_art_canvas(path, base_width, base_height, width, height, &cw, &ch)) return false;
        *x = base_width;
        *y = 0;
        return true;
    }
    double scale = base_height / 480.0, left = (base_width - 640 * scale) / 2;
    long right = nearest(left + (rule->x + rule->width) * scale);
    long bottom = nearest((rule->y + rule->height) * scale);
    if (right > (long)base_width || bottom > (long)base_height || (long)width > right || (long)height > bottom)
        return false;
    *x = (uint32_t)(right - (long)width);
    *y = (uint32_t)(bottom - (long)height);
    return true;
}

void rr_detail_art_compose(uint8_t *rgba, const uint8_t *detail_rgba, size_t pixels)
{
    for (size_t p = 0; p < pixels; ++p, rgba += 4, detail_rgba += 4) {
        uint32_t a = detail_rgba[3];
        if (a == 0) continue;
        for (int c = 0; c < 3; ++c) {
            uint32_t t = rgba[c] * (255 - a) + detail_rgba[c] * a + 128;
            rgba[c] = (uint8_t)(((t >> 8) + t) >> 8);
        }
    }
}
