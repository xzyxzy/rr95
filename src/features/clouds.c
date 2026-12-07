#include "clouds.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void shim_log(const char *format, ...);

enum {
    W = RR_CLOUDS_SKY_WIDTH, H = RR_CLOUDS_SKY_HEIGHT, HORIZON_Y = RR_CLOUDS_HORIZON_Y,
    PC_DESIGNS = 14, DDO_DESIGNS = 15, MAX_DESIGNS = 16, BIG_W = 128, BIG_H = 64, LIL_W = 64, LIL_H = 32,
    PER_640 = 18, MIN_CLOUDS = 8, EDGE_MARGIN = 24, PAN_JUMP = 96, MAX_VIEW = 4096
};

#define Z_FAR_MIN 3.4f
#define Z_FAR_MAX 4.6f
#define Z_START_MIN 0.7f
#define Z_BACK_MAX 5.0f
#define S_GONE 4.5f
#define LIL_BELOW 0.5f
#define DRIFT_PER_TICK 0.00045f
#define PER_MPH_TICK 0.000022f
#define WIND_MIN 0.012f
#define WIND_MAX 0.03f
#define LIFT_MIN 90.0f
#define LIFT_MAX 130.0f
#define TURN_NEAR_EXTRA 0.5f

static const char *const words[RR_CLOUDS_COUNT] = {"original", "moving", "3do"};

typedef struct Design {
    uint8_t big[BIG_H][BIG_W];
    uint8_t lil[LIL_H][LIL_W];
    uint32_t argb[BIG_H * BIG_W], lil_argb[LIL_H * LIL_W];
    int big_w, big_h;
    bool has_lil;
    float unit;
    int left, top, right, bottom;
} Design;

typedef struct Cloud {
    float z, x, lift;
    int design, flip;
} Cloud;

static RRClouds setting = RR_CLOUDS_MOVING, mode = RR_CLOUDS_ORIGINAL;
static RRSettings *store;
static RRCloudsFiles stored_files;
static bool have_files;
static Design designs[MAX_DESIGNS];
static int design_count;
static bool cloud_color[256], tint_color[256];
static uint8_t reference[1024];
static bool have_reference;
static RRRaceSkyArt sky_art[MAX_DESIGNS * 2];
static uint64_t art_generation;
static RRRaceSkyCloud placed[RR_CLOUDS_MAX];
static int placed_count;

static void publish_art(void);

static uint8_t pano[H][W];
static uint8_t ground[H][W], cand[H][W], mask_a[H][W], mask_b[H][W];
static int stack_cells[H * W];
static short skyline[W];
static bool course_ready, fresh;
static char course_name[32], field_course[32];

static Cloud clouds[RR_CLOUDS_MAX];
static int count;
static double last_ticks;
static int last_pan;
static float wind;
static uint32_t seed = 1;
static int limit[MAX_VIEW];

static float rnd(void)
{
    seed = seed * 1664525u + 1013904223u;
    return (float)((seed >> 8) & 0xFFFFFF) / 16777216.0f;
}

static int rnd_int(int n)
{
    int v = (int)(rnd() * n);
    return v < n ? v : n - 1;
}

static bool read_exact(const char *folder, const char *relative, void *buffer, size_t size)
{
    char path[1024];
    snprintf(path, sizeof path, "%s\\%s", folder ? folder : "", relative);
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    bool ok = fread(buffer, 1, size, file) == size && fgetc(file) == EOF;
    fclose(file);
    return ok;
}

static void find_box(Design *d)
{
    d->left = d->big_w;
    d->top = d->big_h;
    d->right = d->bottom = 0;
    for (int y = 0; y < d->big_h; ++y)
        for (int x = 0; x < d->big_w; ++x) {
            if (!d->big[y][x]) continue;
            if (x < d->left) d->left = x;
            if (y < d->top) d->top = y;
            if (x + 1 > d->right) d->right = x + 1;
            if (y + 1 > d->bottom) d->bottom = y + 1;
        }
    if (d->right <= d->left) {
        d->left = d->top = 0;
        d->right = d->big_w;
        d->bottom = d->big_h;
    }
    if (d->left > 0) d->left--;
    if (d->top > 0) d->top--;
    if (d->right < d->big_w) d->right++;
    if (d->bottom < d->big_h) d->bottom++;
}

static bool load_pc_art(const char *game_folder, char *why, size_t why_size)
{
    static uint8_t big[256][512], lil[128][256];
    if (!read_exact(game_folder, "IMAGES\\BIGCLOUD.BOB", big, sizeof big) ||
        !read_exact(game_folder, "IMAGES\\LILCLOUD.BOB", lil, sizeof lil)) {
        snprintf(why, why_size, "IMAGES\\BIGCLOUD.BOB or LILCLOUD.BOB is missing or the wrong size");
        return false;
    }
    memset(cloud_color, 0, sizeof cloud_color);
    for (int c = 0; c < PC_DESIGNS; ++c) {
        Design *d = &designs[c];
        int bx = (c % 4) * BIG_W, by = (c / 4) * BIG_H, lx = (c % 4) * LIL_W, ly = (c / 4) * LIL_H;
        for (int y = 0; y < BIG_H; ++y) {
            memcpy(d->big[y], &big[by + y][bx], BIG_W);
            for (int x = 0; x < BIG_W; ++x)
                if (d->big[y][x]) cloud_color[d->big[y][x]] = true;
        }
        for (int y = 0; y < LIL_H; ++y) memcpy(d->lil[y], &lil[ly + y][lx], LIL_W);
        d->big_w = BIG_W;
        d->big_h = BIG_H;
        d->has_lil = true;
        d->unit = 1.0f;
        find_box(d);
    }
    design_count = PC_DESIGNS;
    return true;
}

static uint8_t nearest(const uint8_t *palette, int r, int g, int b)
{
    int best = 1, best_error = 1 << 30;
    for (int i = 1; i < 256; ++i) {
        int er = palette[i * 4] - r, eg = palette[i * 4 + 1] - g, eb = palette[i * 4 + 2] - b;
        int error = er * er * 3 + eg * eg * 4 + eb * eb * 2;
        if (error < best_error) {
            best_error = error;
            best = i;
        }
    }
    return (uint8_t)best;
}

static bool load_3do_art(const RRCloudsFiles *files, char *why, size_t why_size)
{
    static Design loaded[DDO_DESIGNS];
    uint8_t palette[1024];
    if (!files->load_image) {
        snprintf(why, why_size, "no picture loader");
        return false;
    }
    if (!read_exact(files->game_folder, "DATA\\PALETTE.RAW", palette, sizeof palette)) {
        snprintf(why, why_size, "DATA\\PALETTE.RAW could not be read");
        return false;
    }
    for (int c = 0; c < DDO_DESIGNS; ++c) {
        char path[1024];
        uint32_t width = 0, height = 0;
        uint8_t *rgba = NULL;
        snprintf(path, sizeof path, "%scloud%02d.png", files->art_folder ? files->art_folder : "", c);
        if (!files->load_image(files->context, path, &width, &height, &rgba) || !rgba) {
            snprintf(why, why_size, "%s is missing or unreadable", path);
            return false;
        }
        if (!width || !height || width > BIG_W || height > BIG_H) {
            snprintf(why, why_size, "%s is %ux%u, more than %dx%d", path, (unsigned)width, (unsigned)height, BIG_W, BIG_H);
            if (files->free_image) files->free_image(files->context, rgba);
            return false;
        }
        Design *d = &loaded[c];
        memset(d, 0, sizeof *d);
        d->big_w = (int)width;
        d->big_h = (int)height;
        d->unit = 2.0f;
        for (uint32_t y = 0; y < height; ++y)
            for (uint32_t x = 0; x < width; ++x) {
                const uint8_t *p = rgba + (y * width + x) * 4;
                d->big[y][x] = p[3] >= 128 ? nearest(palette, p[0], p[1], p[2]) : 0;
                d->argb[y * width + x] = (uint32_t)p[3] << 24 | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
            }
        if (files->free_image) files->free_image(files->context, rgba);
        find_box(d);
    }
    memcpy(designs, loaded, sizeof loaded);
    memcpy(reference, palette, sizeof reference);
    have_reference = true;
    design_count = DDO_DESIGNS;
    return true;
}

static RRStatus put(RRSettingsKey *key, RRClouds choice)
{
    return rr_feature_value_put(key, "RR95Clouds", (uint32_t)choice, false);
}

static RRStatus read_setting(RRSettings *settings, RRClouds *out)
{
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return status;
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, "RR95Clouds", RR_CLOUDS_COUNT, &stored);
    *out = RR_CLOUDS_MOVING;
    if (found == RR_ERROR_NOT_FOUND) status = put(key, *out);
    else if (found == RR_OK) *out = (RRClouds)stored;
    else shim_log("clouds: unreadable setting, using moving clouds");
    rr_settings_close_key(key);
    return status == RR_OK ? rr_settings_flush(settings) : status;
}

static void apply(const RRCloudsFiles *files)
{
    char why[1200];
    mode = RR_CLOUDS_ORIGINAL;
    design_count = 0;
    course_ready = false;
    memset(cloud_color, 0, sizeof cloud_color);
    have_reference = false;
    publish_art();
    if (setting == RR_CLOUDS_ORIGINAL) {
        shim_log("clouds: original, painted into the horizon as shipped");
        return;
    }
    if (!load_pc_art(files->game_folder, why, sizeof why)) {
        shim_log("clouds: %s, so the clouds stay as painted in the horizon", why);
        return;
    }
    mode = RR_CLOUDS_MOVING;
    have_reference = read_exact(files->game_folder, "DATA\\PALETTE.RAW", reference, sizeof reference);
    if (setting == RR_CLOUDS_3DO) {
        if (load_3do_art(files, why, sizeof why)) mode = RR_CLOUDS_3DO;
        else shim_log("clouds: 3do chosen but %s, using moving clouds with the PC pictures", why);
    }
    publish_art();
    shim_log("clouds: %s, %d cloud pictures%s%s", words[mode], design_count,
             mode == RR_CLOUDS_3DO ? " from " : "", mode == RR_CLOUDS_3DO ? files->art_folder : "");
}

bool rr95_clouds_startup(RRSettings *settings, const RRCloudsFiles *files)
{
    setting = RR_CLOUDS_MOVING;
    mode = RR_CLOUDS_ORIGINAL;
    design_count = 0;
    course_ready = false;
    memset(cloud_color, 0, sizeof cloud_color);
    have_reference = false;
    publish_art();
    store = NULL;
    have_files = false;
    if (!settings || !files) return false;
    if (read_setting(settings, &setting) != RR_OK) return false;
    store = settings;
    stored_files = *files;
    have_files = true;
    apply(files);
    return true;
}

static bool pc_art_present(const char *game_folder)
{
    static uint8_t big[256][512], lil[128][256];
    return read_exact(game_folder, "IMAGES\\BIGCLOUD.BOB", big, sizeof big) &&
           read_exact(game_folder, "IMAGES\\LILCLOUD.BOB", lil, sizeof lil);
}

bool rr95_clouds_available(RRClouds choice)
{
    if (choice == RR_CLOUDS_ORIGINAL) return true;
    if ((choice != RR_CLOUDS_MOVING && choice != RR_CLOUDS_3DO) || !have_files ||
        !pc_art_present(stored_files.game_folder))
        return false;
    if (choice == RR_CLOUDS_MOVING) return true;
    if (!stored_files.load_image) return false;
    for (int c = 0; c < DDO_DESIGNS; ++c) {
        char path[1024];
        uint32_t width = 0, height = 0;
        uint8_t *rgba = NULL;
        snprintf(path, sizeof path, "%scloud%02d.png", stored_files.art_folder ? stored_files.art_folder : "", c);
        if (!stored_files.load_image(stored_files.context, path, &width, &height, &rgba) || !rgba) return false;
        if (stored_files.free_image) stored_files.free_image(stored_files.context, rgba);
        if (!width || !height || width > BIG_W || height > BIG_H) return false;
    }
    return true;
}

bool rr95_clouds_select(RRClouds choice)
{
    if (!store || !have_files || choice < 0 || choice >= RR_CLOUDS_COUNT || !rr95_clouds_available(choice))
        return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put(key, choice);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) put(key, setting);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    setting = choice;
    apply(&stored_files);
    return true;
}

static uint32_t reference_argb(uint8_t index)
{
    const uint8_t *p = &reference[index * 4];
    return index ? 0xff000000u | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2] : 0;
}

static void publish_art(void)
{
    memset(sky_art, 0, sizeof sky_art);
    memset(tint_color, 0, sizeof tint_color);
    art_generation++;
    if (!have_reference) return;
    for (int c = 0; c < design_count; ++c) {
        Design *d = &designs[c];
        for (int y = 0; y < d->big_h; ++y)
            for (int x = 0; x < d->big_w; ++x) {
                tint_color[d->big[y][x]] = true;
                if (mode != RR_CLOUDS_3DO) d->argb[y * d->big_w + x] = reference_argb(d->big[y][x]);
            }
        for (int y = 0; d->has_lil && y < LIL_H; ++y)
            for (int x = 0; x < LIL_W; ++x) d->lil_argb[y * LIL_W + x] = reference_argb(d->lil[y][x]);
        sky_art[c * 2] = (RRRaceSkyArt){(uint32_t)d->big_w, (uint32_t)d->big_h, d->argb};
        if (d->has_lil) sky_art[c * 2 + 1] = (RRRaceSkyArt){LIL_W, LIL_H, d->lil_argb};
    }
    tint_color[0] = false;
}

RRClouds rr95_clouds_setting(void) { return setting; }
RRClouds rr95_clouds_mode(void) { return mode; }
int rr95_clouds_designs(void) { return design_count; }
void rr95_clouds_seed(uint32_t value) { seed = value ? value : 1; }
bool rr95_clouds_ready(void) { return course_ready; }
int rr95_clouds_count(void) { return count; }

static void erode_or_dilate(uint8_t (*src)[W], uint8_t (*dst)[W], int r, int grow)
{
    static uint8_t tmp[H][W];
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            int v = grow ? 0 : 1;
            for (int d = -r; d <= r; ++d) {
                int xx = (x + d + W) % W;
                if (grow) v |= src[y][xx];
                else v &= src[y][xx];
            }
            tmp[y][x] = (uint8_t)v;
        }
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            int v = grow ? 0 : 1;
            for (int d = -r; d <= r; ++d) {
                int yy = y + d, s = yy >= 0 && yy < H ? tmp[yy][x] : 0;
                if (grow) v |= s;
                else v &= s;
            }
            dst[y][x] = (uint8_t)v;
        }
}

static uint8_t main_color(const uint8_t (*sky)[W], int row)
{
    int n[256] = {0}, best = 0;
    for (int x = 0; x < W; ++x) n[sky[row][x]]++;
    for (int i = 1; i < 256; ++i)
        if (n[i] > n[best]) best = i;
    return (uint8_t)(n[best] * 2 >= W ? best : 0);
}

static void find_ground(uint8_t (*sky)[W], uint8_t color)
{
    int sp = 0;
    memset(ground, 0, sizeof ground);
    for (int x = 0; x < W; ++x)
        if (sky[H - 1][x] != color) {
            ground[H - 1][x] = 1;
            stack_cells[sp++] = (H - 1) * W + x;
        }
    while (sp) {
        int p = stack_cells[--sp], y = p / W, x = p % W;
        for (int dy = -1; dy <= 1; ++dy) {
            int yy = y + dy;
            if (yy < 0 || yy >= H) continue;
            for (int dx = -1; dx <= 1; ++dx) {
                int xx = (x + dx + W) % W;
                if (!ground[yy][xx] && sky[yy][xx] != color) {
                    ground[yy][xx] = 1;
                    stack_cells[sp++] = yy * W + xx;
                }
            }
        }
    }
}

bool rr95_clouds_clean(uint8_t *pixels, const bool colors[256], short *line, RRCloudsCleaned *out)
{
    uint8_t (*sky)[W] = (uint8_t (*)[W])pixels;
    RRCloudsCleaned result = {0};
    uint8_t color = main_color((const uint8_t (*)[W])sky, 0);
    result.sky = color;
    if (!color || !colors[color]) {
        if (out) *out = result;
        return false;
    }
    find_ground(sky, color);
    for (int x = 0; x < W; ++x) {
        int open = 1;
        for (int y = 0; y < H; ++y) {
            uint8_t v = sky[y][x];
            cand[y][x] = 0;
            if (v == color) open = 1;
            else if (ground[y][x]) {
                open = open && colors[v];
                cand[y][x] = (uint8_t)open;
            } else open = 1;
        }
    }
    erode_or_dilate(cand, mask_a, 2, 0);
    erode_or_dilate(mask_a, mask_b, 2, 1);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) mask_b[y][x] &= cand[y][x];
    erode_or_dilate(mask_b, mask_a, 2, 1);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) mask_b[y][x] = (uint8_t)(ground[y][x] && !colors[sky[y][x]]);
    erode_or_dilate(mask_b, mask_b, 2, 1);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            uint8_t v = sky[y][x];
            if (v == color) continue;
            if (!ground[y][x]) {
                sky[y][x] = color;
                result.floating++;
            } else if (cand[y][x] && (mask_a[y][x] || !mask_b[y][x])) {
                sky[y][x] = color;
                result.ridge++;
            }
        }
    result.top = H;
    for (int x = 0; x < W; ++x) {
        int y = 0;
        while (y < H && sky[y][x] == color) y++;
        if (line) line[x] = (short)y;
        if (y < result.top) result.top = y;
        if (y > result.bottom) result.bottom = y;
    }
    if (out) *out = result;
    return true;
}

static void name_from(const char *path)
{
    const char *base = path ? path : "";
    for (const char *p = base; *p; ++p)
        if (*p == '/' || *p == '\\') base = p + 1;
    const char *dot = strrchr(base, '.');
    size_t n = dot ? (size_t)(dot - base) : strlen(base);
    if (n >= sizeof course_name) n = sizeof course_name - 1;
    memcpy(course_name, base, n);
    course_name[n] = 0;
}

static void unpack_half(const uint8_t *pixels)
{
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) pano[y][x] = pixels[(y / 2) * (W / 2) + x / 2];
}

static void pack_half(uint8_t *pixels, uint8_t color)
{
    for (int y = 0; y < H / 2; ++y)
        for (int x = 0; x < W / 2; ++x) {
            int open = (pano[2 * y][2 * x] == color) + (pano[2 * y][2 * x + 1] == color) +
                       (pano[2 * y + 1][2 * x] == color) + (pano[2 * y + 1][2 * x + 1] == color);
            if (open >= 2) pixels[y * (W / 2) + x] = color;
        }
}

bool rr95_clouds_new_sky(const char *path, uint8_t *pixels, int width, int height)
{
    course_ready = false;
    if (mode == RR_CLOUDS_ORIGINAL || !pixels) return false;
    name_from(path);
    bool half = width == W / 2 && height == H / 2;
    if (!half && (width != W || height != H)) {
        shim_log("clouds: %s horizon is %dx%d, not %dx%d or %dx%d, no clouds this race", course_name, width, height,
                 W, H, W / 2, H / 2);
        return false;
    }
    if (half) unpack_half(pixels);
    else memcpy(pano, pixels, sizeof pano);
    RRCloudsCleaned cleaned;
    if (!rr95_clouds_clean(&pano[0][0], cloud_color, skyline, &cleaned)) {
        shim_log("clouds: %s horizon has no open sky along its top row, no clouds this race", course_name);
        return false;
    }
    if (half) pack_half(pixels, (uint8_t)cleaned.sky);
    else memcpy(pixels, pano, sizeof pano);
    course_ready = true;
    if (strcmp(field_course, course_name)) fresh = true;
    shim_log("clouds: %s horizon cleaned, %d painted cloud pixels removed (%d floating, %d against the scenery), "
             "sky color %d, skyline rows %d-%d", course_name, cleaned.floating + cleaned.ridge, cleaned.floating,
             cleaned.ridge, cleaned.sky, cleaned.top, cleaned.bottom);
    return true;
}

static float mph_from(int speed)
{
    float mph = (float)((speed >> 12) + (speed >> 7) + (speed >> 9));
    if (mph < -60.0f) mph = -60.0f;
    if (mph > 250.0f) mph = 250.0f;
    return mph;
}

static void place(Cloud *c, int view_width, float z_min, float z_max)
{
    c->z = z_min + rnd() * (z_max - z_min);
    float s = 1.0f / c->z;
    c->x = (rnd() * 2.0f - 1.0f) * (view_width * 0.5f + 90.0f) / s;
    c->lift = LIFT_MIN + rnd() * (LIFT_MAX - LIFT_MIN);
    c->design = rnd_int(design_count);
    c->flip = rnd() < 0.5f;
}

int rr95_clouds_wanted(int view_width)
{
    int n = (view_width * PER_640 + 320) / 640;
    if (n < MIN_CLOUDS) n = MIN_CLOUDS;
    if (n > RR_CLOUDS_MAX) n = RR_CLOUDS_MAX;
    return n;
}

static void start_field(int view_width, int pan, double ticks)
{
    count = rr95_clouds_wanted(view_width);
    for (int i = 0; i < count; ++i) place(&clouds[i], view_width, Z_START_MIN, Z_FAR_MAX);
    wind = (WIND_MIN + rnd() * (WIND_MAX - WIND_MIN)) * (rnd() < 0.5f ? -1.0f : 1.0f);
    last_pan = pan;
    last_ticks = ticks;
    fresh = false;
    memcpy(field_course, course_name, sizeof field_course);
    shim_log("clouds: %d %s clouds over a %d wide view on %s, wind %.3f", count, words[mode], view_width, course_name,
             wind);
}

static void step(int view_width, double ticks, int dpan, int pan_jump, float mph)
{
    float dz = ticks * (DRIFT_PER_TICK + mph * PER_MPH_TICK), half = view_width * 0.5f;
    int want = rr95_clouds_wanted(view_width);
    while (count < want) place(&clouds[count++], view_width, Z_FAR_MIN, Z_FAR_MAX);
    if (count > want) count = want;
    for (int i = 0; i < count; ++i) {
        Cloud *c = &clouds[i];
        const Design *d = &designs[c->design];
        c->z -= dz;
        if (c->z > Z_BACK_MAX) c->z = Z_BACK_MAX;
        if (c->z <= 1.0f / S_GONE) {
            place(c, view_width, Z_FAR_MIN, Z_FAR_MAX);
            continue;
        }
        float s = 1.0f / c->z;
        float nearness = (s - 0.25f) / 1.25f;
        if (nearness < 0.0f) nearness = 0.0f;
        if (nearness > 1.0f) nearness = 1.0f;
        float shift = (float)dpan * ((dpan > pan_jump || dpan < -pan_jump) ? 1.0f : 1.0f + TURN_NEAR_EXTRA * nearness);
        c->x += shift / s + wind * ticks;
        float lateral = shift + wind * ticks * s;
        float hw = (d->right - d->left) * d->unit * s * 0.5f, hh = (d->bottom - d->top) * d->unit * s * 0.5f;
        float sx = half + c->x * s, sy = HORIZON_Y - c->lift * s;
        if (sy + hh < 0.0f) {
            place(c, view_width, Z_FAR_MIN, Z_FAR_MAX);
            continue;
        }
        if (sx + hw < -EDGE_MARGIN) {
            if (lateral < 0.0f) c->x = (view_width + EDGE_MARGIN + hw - 1.0f - half) / s;
            else place(c, view_width, Z_FAR_MIN, Z_FAR_MAX);
        } else if (sx - hw > view_width + EDGE_MARGIN) {
            if (lateral > 0.0f) c->x = (-EDGE_MARGIN - hw + 1.0f - half) / s;
            else place(c, view_width, Z_FAR_MIN, Z_FAR_MAX);
        }
    }
}

static int draw_one(const Cloud *c, const RRCloudsView *v, int top, RRRect *dirty)
{
    const Design *d = &designs[c->design];
    float s = 1.0f / c->z;
    bool lil = d->has_lil && s < LIL_BELOW;
    const uint8_t *art = lil ? &d->lil[0][0] : &d->big[0][0];
    int stride = lil ? LIL_W : BIG_W;
    int sx0 = lil ? d->left / 2 : d->left, sy0 = lil ? d->top / 2 : d->top;
    int sw = lil ? (d->right + 1) / 2 - sx0 : d->right - d->left;
    int sh = lil ? (d->bottom + 1) / 2 - sy0 : d->bottom - d->top;
    float unit = lil ? d->unit * 2.0f : d->unit, k = (float)v->wrap / W;
    float mx = c->x * s * k, my = (HORIZON_Y - c->lift * s) * k;
    int dw = (int)(sw * unit * s * k + 0.5f), dh = (int)(sh * unit * s * k + 0.5f);
    if (dw < 2 || dh < 1) return 0;
    if (placed_count < RR_CLOUDS_MAX) {
        int aw = lil ? LIL_W : d->big_w, ah = lil ? LIL_H : d->big_h;
        float z = unit * s * k, bx = sx0 + sw * 0.5f, by = sy0 + sh * 0.5f;
        float cx = v->x + v->width * 0.5f + mx, cy = v->y + my;
        placed[placed_count++] = (RRRaceSkyCloud){cx - (c->flip ? aw - bx : bx) * z, cy - by * z, aw * z, ah * z,
                                                  (uint32_t)(c->design * 2 + lil), c->flip != 0};
    }
    int x0 = (int)(v->width * 0.5f + mx - dw * 0.5f + 0.5f) + v->x;
    int y0 = (int)(my - dh * 0.5f + 0.5f) + v->y;
    int x1 = x0 + dw, y1 = y0 + dh, drawn = 0;
    int xa = x0 < v->x ? v->x : x0, xb = x1 > v->x + v->width ? v->x + v->width : x1;
    int ya = y0 < top ? top : y0;
    int horizon = v->y + HORIZON_Y * v->wrap / W;
    if (y1 > horizon) y1 = horizon;
    if (y1 > v->surface_height) y1 = v->surface_height;
    if (xa >= xb || ya >= y1) return 0;
    /* Every scanline of this cloud samples the same source columns, even when clipped or flipped. */
    uint8_t columns[MAX_VIEW];
    for (int x = xa; x < xb; ++x) {
        int u = (int)(((long long)(x - x0) * 2 + 1) * sw / (2LL * dw));
        columns[x - xa] = (uint8_t)(sx0 + (c->flip ? sw - 1 - u : u));
    }
    for (int y = ya; y < y1; ++y) {
        int row = sy0 + (int)(((long long)(y - y0) * 2 + 1) * sh / (2LL * dh));
        const uint8_t *src = art + (ptrdiff_t)row * stride;
        uint8_t *dst = v->bits + (ptrdiff_t)y * v->pitch;
        for (int x = xa; x < xb; ++x) {
            if (y >= limit[x - v->x]) continue;
            uint8_t pixel = src[columns[x - xa]];
            if (!pixel) continue;
            dst[x] = pixel;
            drawn = 1;
        }
    }
    if (drawn && dirty) *dirty = (RRRect){xa, ya, (uint32_t)(xb - xa), (uint32_t)(y1 - ya)};
    return drawn;
}

int rr95_clouds_draw(const RRCloudsView *v, RRRect dirty[RR_CLOUDS_MAX])
{
    placed_count = 0;
    if (!course_ready || mode == RR_CLOUDS_ORIGINAL || !design_count || !v || !v->bits || v->wrap <= 0) return 0;
    int view_width = v->width;
    if (view_width > MAX_VIEW) view_width = MAX_VIEW;
    if (view_width <= 0 || v->x < 0 || v->x + view_width > v->surface_width) return 0;
    int field_width = view_width * W / v->wrap, wrap = W;
    if (fresh || v->ticks < last_ticks) start_field(field_width, v->pan, v->ticks);
    double dt = v->ticks - last_ticks;
    if (dt > 10) dt = 2;
    last_ticks = v->ticks;
    int dpan = (v->pan - last_pan) * W / v->wrap;
    if (dpan > wrap / 2) dpan -= wrap;
    if (dpan < -wrap / 2) dpan += wrap;
    last_pan = v->pan;
    float mph = mph_from(v->speed);
    step(field_width, dt, dpan, PAN_JUMP * wrap / W, mph);
    for (int x = 0; x < view_width; ++x) {
        int u = ((x - v->pan) % v->wrap + v->wrap) % v->wrap * W / v->wrap, lim = skyline[u];
        if (lim > HORIZON_Y) lim = HORIZON_Y;
        limit[x] = v->y + lim * v->wrap / W;
    }
    int order[RR_CLOUDS_MAX], drawn = 0;
    for (int i = 0; i < count; ++i) {
        int j = i;
        while (j > 0 && clouds[order[j - 1]].z < clouds[i].z) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = i;
    }
    RRCloudsView clipped = *v;
    clipped.width = view_width;
    int top = v->y < 0 ? 0 : v->y;
    for (int k = 0; k < count; ++k) drawn += draw_one(&clouds[order[k]], &clipped, top, dirty ? &dirty[drawn] : NULL);
    return drawn;
}

const RRRaceSkyCloud *rr95_clouds_placed(int *count)
{
    if (count) *count = placed_count;
    return placed;
}

const RRRaceSkyArt *rr95_clouds_sky_art(int *count, uint64_t *generation)
{
    if (count) *count = mode == RR_CLOUDS_ORIGINAL || !have_reference ? 0 : design_count * 2;
    if (generation) *generation = art_generation;
    return sky_art;
}

const short *rr95_clouds_skyline(void)
{
    return course_ready ? skyline : NULL;
}

const short *rr95_clouds_skyline_half(const short *line, short *out)
{
    if (!line || !out) return NULL;
    for (int x = 0; x < W / 2; ++x) out[x] = (short)((line[2 * x] < line[2 * x + 1] ? line[2 * x] : line[2 * x + 1]) / 2);
    return out;
}

RRColor rr95_clouds_tint(const RRColor live[256])
{
    RRColor tint = {255, 255, 255, 255};
    if (mode == RR_CLOUDS_ORIGINAL || !have_reference || !live) return tint;
    unsigned long have[3] = {0}, want[3] = {0};
    for (int i = 1; i < 256; ++i) {
        if (!tint_color[i]) continue;
        have[0] += live[i].red;
        have[1] += live[i].green;
        have[2] += live[i].blue;
        for (int k = 0; k < 3; ++k) want[k] += reference[i * 4 + k];
    }
    uint8_t *out[3] = {&tint.red, &tint.green, &tint.blue};
    for (int k = 0; k < 3; ++k)
        if (want[k]) *out[k] = (uint8_t)(have[k] >= want[k] ? 255 : (have[k] * 255 + want[k] / 2) / want[k]);
    return tint;
}
