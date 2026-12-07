#include "../src/features/rider_colors.h"
#include "../src/features/bike_colors.h"
#include "../src/features/save_slots.h"
#include "../src/compat/rider_colors_bridge.h"
#include "../src/settings/settings_schema.h"
#include <windows.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "../src/game/SKINTAB.H"

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
void shim_log(const char *format, ...) { (void)format; }

BYTE g_abLocalPlayer[32];
DWORD g_dwGameMode;
char g_szSaveFilePath[MAX_PATH];

static char root[MAX_PATH];
static uint8_t palette[1024];

static void path_in(char *out, size_t size, const char *name)
{
    snprintf(out, size, "%s\\%s", root, name);
}

static void make_palette(void)
{
    for (int i = 0; i < 256; ++i) {
        int r = i % 6, g = i / 6 % 6, b = i / 36 % 6;
        if (i >= 216) r = g = b = i - 216;
        palette[i * 4] = (uint8_t)(i >= 216 ? (i - 216) * 6 : r * 51);
        palette[i * 4 + 1] = (uint8_t)(i >= 216 ? (i - 216) * 6 : g * 51);
        palette[i * 4 + 2] = (uint8_t)(i >= 216 ? (i - 216) * 6 : b * 51);
    }
}

static bool write_bytes(const char *path, const void *bytes, size_t size)
{
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    bool ok = fwrite(bytes, 1, size, file) == size;
    return fclose(file) == 0 && ok;
}

static bool file_has(const char *path, const char *text)
{
    char buffer[16384] = {0};
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    size_t bytes = fread(buffer, 1, sizeof buffer - 1, file);
    fclose(file);
    buffer[bytes] = 0;
    return strstr(buffer, text) != NULL;
}

static bool exists(const char *path)
{
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

static void notify_saved(void)
{
    rr95_rider_colors_saved(g_szSaveFilePath);
}

static int in_part(int value)
{
    int sub = value % RR_LIVERY_SHADE_STEP;
    for (int part = 0; part < RR_LIVERY_PARTS; ++part)
        if (sub >= rr95_livery_part_first[part] && sub < rr95_livery_part_first[part] + rr95_livery_part_count[part])
            return part;
    return -1;
}

static float luma(const RRLiveryContext *context, uint8_t index)
{
    const uint8_t *c = context->rgb[index];
    return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
}

static bool candidate(const RRLiveryContext *context, uint8_t index)
{
    for (int i = 0; i < context->candidate_count; ++i)
        if (context->candidates[i] == index) return true;
    return false;
}

static void test_text(void)
{
    RRLivery livery, back;
    rr95_livery_original(&livery);
    char text[RR_LIVERY_TEXT];
    rr95_livery_format(&livery, false, text, sizeof text);
    CHECK(!strcmp(text, "helmet own, stripe own, suit own, bike own"));
    CHECK(rr95_livery_parse(text, &back) && rr95_livery_is_original(&back));
    CHECK(rr95_livery_parse("", &back) && rr95_livery_is_original(&back));

    livery.parts[RR_LIVERY_HELMET] = (RRPartPaint){RR_PAINT_COLOR, 0, 2, 0xc81e1e};
    livery.parts[RR_LIVERY_SUIT] = (RRPartPaint){RR_PAINT_SATURN, RR_LIVERY_OWN_ROW, -1, 0};
    livery.parts[RR_LIVERY_BIKE] = (RRPartPaint){RR_PAINT_PC, 6, 0, 0};
    livery.stripe_off = true;
    snprintf(livery.name, sizeof livery.name, "Red Devil");
    rr95_livery_format(&livery, true, text, sizeof text);
    CHECK(!strcmp(text, "Red Devil: helmet c81e1e +2, stripe own, suit saturn own -1, bike pc 7, stripe off"));
    CHECK(rr95_livery_parse(text, &back) && rr95_livery_same(&livery, &back) && !strcmp(back.name, "Red Devil"));
    CHECK(rr95_livery_parse("helmet c81e1e +2, stripe own, suit saturn own -1, bike pc 7, stripe matches suit",
                            &back) &&
          rr95_livery_same(&livery, &back) && back.stripe_off);
    CHECK(rr95_livery_parse("Stripe Off, helmet c81e1e +2, suit saturn own -1, bike pc 7", &back) &&
          rr95_livery_same(&livery, &back));
    CHECK(rr95_livery_parse("stripe 289632, stripe off", &back) && back.stripe_off &&
          back.parts[RR_LIVERY_STRIPE].rgb == 0x289632);
    CHECK(rr95_livery_parse("helmet c81e1e", &back) && !back.off && rr95_livery_in_use(&back));
    CHECK(rr95_livery_parse("helmet own, bike own", &back) && back.off && !rr95_livery_in_use(&back));
    CHECK(rr95_livery_parse("", &back) && back.off);
    CHECK(rr95_livery_parse("helmet c81e1e, custom off", &back) && back.off && !rr95_livery_in_use(&back) &&
          back.parts[RR_LIVERY_HELMET].rgb == 0xc81e1e);
    CHECK(rr95_livery_parse("Custom On, helmet own", &back) && !back.off && !rr95_livery_in_use(&back));
    rr95_livery_format(&back, false, text, sizeof text);
    CHECK(!strstr(text, "custom"));
    CHECK(rr95_livery_parse("helmet c81e1e, custom off", &back));
    rr95_livery_format(&back, false, text, sizeof text);
    CHECK(!strcmp(text, "helmet c81e1e, stripe own, suit own, bike own, custom off"));
    RRLivery toggled = back;
    toggled.off = false;
    rr95_livery_format(&toggled, false, text, sizeof text);
    CHECK(!strstr(text, "custom") && rr95_livery_parse(text, &back) && !back.off);
    CHECK(!rr95_livery_parse("custom maybe", &back) && !rr95_livery_parse("custom off helmet own", &back));
    CHECK(rr95_livery_parse("HELMET  C81E1E+2 , Bike Fixed 15", &back));
    CHECK(back.parts[RR_LIVERY_HELMET].source == RR_PAINT_COLOR && back.parts[RR_LIVERY_HELMET].rgb == 0xc81e1e &&
          back.parts[RR_LIVERY_HELMET].brightness == 2);
    CHECK(back.parts[RR_LIVERY_BIKE].source == RR_PAINT_FIXED && back.parts[RR_LIVERY_BIKE].row == 14);
    CHECK(back.parts[RR_LIVERY_SUIT].source == RR_PAINT_CURRENT && back.parts[RR_LIVERY_SUIT].row == RR_LIVERY_OWN_ROW);
    static const char *const bad[] = {"helmet", "helmet red", "helmet pc 16", "helmet pc 0", "helmet own +4",
                                      "helmet own, helmet own", "wheel own", "helmet 12345", "helmet 1234567",
                                      "stripe matches", "stripe matches bike", "stripe on", "helmet own; suit own"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        rr95_livery_original(&back);
        back.parts[0].brightness = 1;
        CHECK(!rr95_livery_parse(bad[i], &back) && back.parts[0].brightness == 1);
    }
    char name[RR_LIVERY_NAME] = "  My, \"Bike\": #1;  ";
    rr95_livery_clean_name(name);
    CHECK(!strcmp(name, "My Bike 1"));
}

static void test_ramps(const RRLiveryContext *context, const RRSkinRows *pc)
{
    CHECK(context->ready && context->candidate_count > 8);
    for (int i = 0; i < context->candidate_count; ++i) CHECK(context->candidates[i] != 0);
    RRLivery livery;
    uint8_t out[256];
    rr95_livery_original(&livery);
    for (int row = 0; row < RR_LIVERY_ROWS; ++row) {
        rr95_livery_build(context, &livery, pc, row, out);
        CHECK(!memcmp(out, (*pc)[row], 256));
    }

    livery.parts[RR_LIVERY_SUIT] = (RRPartPaint){RR_PAINT_COLOR, 0, 0, 0xe61e1e};
    rr95_livery_build(context, &livery, pc, 6, out);
    int reddish = 0, cells = 0;
    for (int v = 0; v < 256; ++v) {
        if (in_part(v) != RR_LIVERY_SUIT) {
            CHECK(out[v] == (*pc)[6][v]);
            continue;
        }
        CHECK(candidate(context, out[v]));
        const uint8_t *c = context->rgb[out[v]];
        if (context->tone[v] > 0.4f && context->tone[v] < 1.6f) {
            ++cells;
            reddish += c[0] > c[1] + 20 && c[0] > c[2] + 20;
        }
    }
    CHECK(cells > 0 && reddish == cells);

    float total[2 * RR_LIVERY_BRIGHTNESS + 1] = {0};
    for (int level = -RR_LIVERY_BRIGHTNESS; level <= RR_LIVERY_BRIGHTNESS; ++level) {
        livery.parts[RR_LIVERY_SUIT].brightness = (int8_t)level;
        rr95_livery_build(context, &livery, pc, 6, out);
        for (int v = 0; v < 256; ++v)
            if (in_part(v) == RR_LIVERY_SUIT) total[level + RR_LIVERY_BRIGHTNESS] += luma(context, out[v]);
    }
    for (int i = 1; i < 2 * RR_LIVERY_BRIGHTNESS + 1; ++i) CHECK(total[i] >= total[i - 1]);
    CHECK(total[2 * RR_LIVERY_BRIGHTNESS] > total[0]);

    livery.parts[RR_LIVERY_SUIT].brightness = 0;
    livery.parts[RR_LIVERY_HELMET] = (RRPartPaint){RR_PAINT_CURRENT, RR_LIVERY_OWN_ROW, 2, 0};
    rr95_livery_build(context, &livery, pc, 6, out);
    float own = 0, bright = 0;
    for (int v = 0; v < 256; ++v)
        if (in_part(v) == RR_LIVERY_HELMET) {
            own += luma(context, (*pc)[6][v]);
            bright += luma(context, out[v]);
        }
    CHECK(bright > own);

    float dark = luma(context, rr95_livery_nearest(context, rr95_livery_shade(context, 0x2d6399, 0.3f)));
    float light = luma(context, rr95_livery_nearest(context, rr95_livery_shade(context, 0x2d6399, 1.6f)));
    CHECK(light > dark);
    for (int i = 0; i < RR_LIVERY_SWATCHES; ++i) {
        uint32_t shown = rr95_livery_shade(context, rr95_livery_swatches[i], 1.0f);
        uint8_t index = rr95_livery_nearest(context, shown);
        const uint8_t *c = context->rgb[index];
        CHECK(candidate(context, index) && shown == ((uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2]));
    }
}

static void test_stripe(const RRLiveryContext *context, const RRSkinRows *pc)
{
    RRLivery livery;
    uint8_t out[256];
    rr95_livery_original(&livery);
    livery.parts[RR_LIVERY_STRIPE] = (RRPartPaint){RR_PAINT_COLOR, 0, 0, 0x289632};
    livery.parts[RR_LIVERY_SUIT] = (RRPartPaint){RR_PAINT_COLOR, 0, 1, 0x2d3f99};
    livery.stripe_off = true;
    rr95_livery_build(context, &livery, pc, 3, out);
    for (int shade = 0; shade < RR_LIVERY_SHADES; ++shade)
        for (int k = 0; k < 5; ++k)
            CHECK(out[shade * 32 + 9 + k] == out[shade * 32 + 15 + k]);
    livery.parts[RR_LIVERY_SUIT] = (RRPartPaint){RR_PAINT_CURRENT, RR_LIVERY_OWN_ROW, 0, 0};
    rr95_livery_build(context, &livery, pc, 3, out);
    for (int shade = 0; shade < RR_LIVERY_SHADES; ++shade)
        for (int k = 0; k < 5; ++k)
            CHECK(out[shade * 32 + 9 + k] == (*pc)[3][shade * 32 + 15 + k]);
    RRLivery other = livery;
    other.parts[RR_LIVERY_STRIPE].rgb = 0xe61e1e;
    CHECK(rr95_livery_same(&livery, &other));
    other.stripe_off = false;
    CHECK(!rr95_livery_same(&livery, &other));
}

static float srgb_linear(unsigned value)
{
    double u = value / 255.0;
    return (float)(u > 0.04045 ? pow((u + 0.055) / 1.055, 2.4) : u / 12.92);
}

static unsigned srgb_encode(double value)
{
    if (value <= 0) return 0;
    if (value >= 1) return 255;
    double u = value > 0.0031308 ? 1.055 * pow(value, 1 / 2.4) - 0.055 : 12.92 * value;
    return (unsigned)lround(u * 255);
}

static int channel_gap(uint32_t a, uint32_t b)
{
    int worst = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        int d = abs((int)((a >> shift) & 255) - (int)((b >> shift) & 255));
        if (d > worst) worst = d;
    }
    return worst;
}

static float true_luma(uint32_t rgb)
{
    return 0.2126f * srgb_linear(rgb >> 16 & 255) + 0.7152f * srgb_linear(rgb >> 8 & 255) +
           0.0722f * srgb_linear(rgb & 255);
}

/* The exact shades a free color stands for: the color itself at the base shade, scaled in linear light by the
 * stock shade's brightness, whited out past full, and snapped by the 8-bit row to exactly the palette index
 * nearest to it. Parts that are not a free color have none. */
static void test_true_colors(const RRLiveryContext *context, const RRSkinRows *pc)
{
    static const uint32_t funky[] = {0xff1493, 0x39ff14, 0x00e5ff, 0xff6a00, 0x8a2be2, 0xffff00, 0x000000, 0xffffff};
    for (size_t i = 0; i < sizeof funky / sizeof funky[0]; ++i) CHECK(rr95_livery_true_shade(funky[i], 1.0f) == funky[i]);
    for (int i = 0; i < RR_LIVERY_SWATCHES; ++i)
        CHECK(rr95_livery_true_shade(rr95_livery_swatches[i], 1.0f) == rr95_livery_swatches[i]);
    static const float tones[] = {0.05f, 0.3f, 0.55f, 0.8f, 0.97f};
    int worst = 0;
    for (size_t i = 0; i < sizeof funky / sizeof funky[0]; ++i)
        for (size_t t = 0; t < sizeof tones / sizeof tones[0]; ++t) {
            uint32_t want = srgb_encode(srgb_linear(funky[i] >> 16 & 255) * tones[t]) << 16 |
                            srgb_encode(srgb_linear(funky[i] >> 8 & 255) * tones[t]) << 8 |
                            srgb_encode(srgb_linear(funky[i] & 255) * tones[t]);
            int gap = channel_gap(rr95_livery_true_shade(funky[i], tones[t]), want);
            if (gap > worst) worst = gap;
        }
    CHECK(worst <= 1);
    uint32_t bright = rr95_livery_true_shade(0xff6a00, 1.6f);
    CHECK((bright >> 16) == 255 && (bright >> 8 & 255) > 0x6a && (bright & 255) > 0);
    CHECK(rr95_livery_true_shade(0xffffff, 3.0f) == 0xffffff && rr95_livery_true_shade(0x123456, 0.0f) == 0);

    uint32_t colors[256];
    uint8_t out[256];
    RRLivery livery;
    rr95_livery_original(&livery);
    memset(colors, 0x77, sizeof colors);
    CHECK(!rr95_livery_true_colors(context, &livery, colors));
    for (int v = 0; v < 256; ++v) CHECK(colors[v] == 0);
    rr95_livery_scheme(&livery, RR_PAINT_SATURN, 4);
    livery.parts[RR_LIVERY_HELMET].brightness = 2;
    CHECK(!rr95_livery_true_colors(context, &livery, colors));
    CHECK(!rr95_livery_true_colors(NULL, &livery, colors) && !rr95_livery_true_colors(context, NULL, colors));

    rr95_livery_original(&livery);
    livery.parts[RR_LIVERY_HELMET] = (RRPartPaint){RR_PAINT_COLOR, 0, 0, 0xff1493};
    livery.parts[RR_LIVERY_STRIPE] = (RRPartPaint){RR_PAINT_COLOR, 0, 0, 0x00e5ff};
    livery.parts[RR_LIVERY_SUIT] = (RRPartPaint){RR_PAINT_COLOR, 0, -1, 0x39ff14};
    livery.parts[RR_LIVERY_BIKE] = (RRPartPaint){RR_PAINT_PC, 3, 0, 0};
    CHECK(rr95_livery_true_colors(context, &livery, colors));
    rr95_livery_build(context, &livery, pc, 6, out);
    static const uint32_t chosen[RR_LIVERY_PARTS] = {0xff1493, 0x00e5ff, 0x39ff14, 0};
    static const float scale[RR_LIVERY_PARTS] = {1, 1, 0.8f, 1};
    int painted = 0;
    for (int v = 0; v < 256; ++v) {
        int part = in_part(v);
        if (part < 0 || part == RR_LIVERY_BIKE) {
            CHECK(colors[v] == 0);
            continue;
        }
        ++painted;
        CHECK((colors[v] & 0xff000000u) == RR_LIVERY_TRUE);
        uint32_t rgb = colors[v] & 0xffffff;
        CHECK(rgb == rr95_livery_true_shade(chosen[part], context->tone[v] * scale[part]));
        CHECK(out[v] == rr95_livery_nearest(context, rgb));
        if (fabsf(context->tone[v] * scale[part] - 1.0f) < 0.001f) CHECK(rgb == chosen[part]);
    }
    CHECK(painted == 8 * (3 + 5 + 5));
    for (int part = 0; part < RR_LIVERY_BIKE; ++part)
        for (int k = 0; k < rr95_livery_part_count[part]; ++k)
            for (int a = 0; a < RR_LIVERY_SHADES; ++a)
                for (int b = 0; b < RR_LIVERY_SHADES; ++b) {
                    int ca = a * RR_LIVERY_SHADE_STEP + rr95_livery_part_first[part] + k;
                    int cb = b * RR_LIVERY_SHADE_STEP + rr95_livery_part_first[part] + k;
                    if (context->tone[ca] < context->tone[cb])
                        CHECK(true_luma(colors[ca] & 0xffffff) <= true_luma(colors[cb] & 0xffffff) + 1e-6f);
                }

    livery.parts[RR_LIVERY_SUIT].brightness = 0;
    livery.stripe_off = true;
    CHECK(rr95_livery_true_colors(context, &livery, colors));
    for (int shade = 0; shade < RR_LIVERY_SHADES; ++shade)
        for (int k = 0; k < 5; ++k)
            CHECK(colors[shade * 32 + 9 + k] == colors[shade * 32 + 15 + k] && colors[shade * 32 + 9 + k]);
    livery.parts[RR_LIVERY_SUIT] = (RRPartPaint){RR_PAINT_FIXED, 2, 0, 0};
    CHECK(rr95_livery_true_colors(context, &livery, colors));
    for (int v = 0; v < 256; ++v) CHECK(!colors[v] == (in_part(v) != RR_LIVERY_HELMET));
}

static void test_presets(const RRLiveryContext *context, const RRSkinRows *pc, const RRSkinRows *fixed,
                         const RRSkinRows *saturn)
{
    RRLivery livery;
    uint8_t out[256];
    for (int row = 0; row < RR_LIVERY_ROWS; ++row) {
        rr95_livery_scheme(&livery, RR_PAINT_CURRENT, (uint8_t)row);
        rr95_livery_build(context, &livery, pc, 2, out);
        for (int v = 0; v < 256; ++v) CHECK(out[v] == (in_part(v) >= 0 ? (*pc)[row][v] : (*pc)[2][v]));
    }
    rr95_livery_scheme(&livery, RR_PAINT_SATURN, RR_LIVERY_OWN_ROW);
    rr95_livery_build(context, &livery, pc, 9, out);
    for (int v = 0; v < 256; ++v) CHECK(out[v] == (in_part(v) >= 0 ? (*saturn)[9][v] : (*pc)[9][v]));
    rr95_livery_scheme(&livery, RR_PAINT_FIXED, RR_LIVERY_OWN_ROW);
    rr95_livery_build(context, &livery, pc, 1, out);
    for (int v = 0; v < 256; ++v) CHECK(out[v] == (in_part(v) >= 0 ? (*fixed)[1][v] : (*pc)[1][v]));
    rr95_livery_scheme(&livery, RR_PAINT_PC, 4);
    rr95_livery_build(context, &livery, fixed, 1, out);
    for (int v = 0; v < 256; ++v) CHECK(out[v] == (in_part(v) >= 0 ? (*pc)[4][v] : (*fixed)[1][v]));

    uint32_t seed = 7, again = 7;
    RRLivery a, b;
    rr95_livery_random(&a, &seed);
    rr95_livery_random(&b, &again);
    CHECK(rr95_livery_same(&a, &b) && !rr95_livery_is_original(&a));
    int distinct = 0;
    for (int i = 0; i < 20; ++i) {
        rr95_livery_random(&b, &seed);
        for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
            bool listed = false;
            for (int s = 0; s < RR_LIVERY_SWATCHES; ++s) listed |= b.parts[part].rgb == rr95_livery_swatches[s];
            CHECK(b.parts[part].source == RR_PAINT_COLOR && listed);
        }
        distinct += !rr95_livery_same(&a, &b);
    }
    CHECK(distinct >= 18);
}

static RRSettings *open_store(const char *path)
{
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    return store;
}

static void test_game(const char *ini)
{
    char data[MAX_PATH], folder[MAX_PATH];
    path_in(data, sizeof data, "data");
    snprintf(folder, sizeof folder, "%s\\DATA", data);
    CreateDirectoryA(data, NULL);
    CreateDirectoryA(folder, NULL);
    strcat(folder, "\\PALETTE.RAW");
    CHECK(write_bytes(folder, palette, sizeof palette));
    DeleteFileA(ini);

    static uint8_t shipped[15][256], before[15][256];
    memcpy(shipped, g_abRiderSkinRemap, sizeof shipped);
    RRSettings *store = open_store(ini);
    CHECK(!rr95_rider_colors_startup(NULL, data) && !rr95_rider_colors_available());
    CHECK(rr95_bike_colors_startup(store) && rr95_rider_colors_startup(store, data) && rr95_rider_colors_available());
    CHECK(rr_settings_flush(store) == RR_OK && file_has(ini, "rider_colors = true"));
    CHECK(file_has(ini, "rider_colors_auto_spin = true") && rr95_rider_colors_auto_spin());
    CHECK(rr95_rider_colors_set_auto_spin(false) && !rr95_rider_colors_auto_spin());
    CHECK(file_has(ini, "rider_colors_auto_spin = false"));
    CHECK(rr95_bike_colors_startup(store) && rr95_rider_colors_startup(store, data) && !rr95_rider_colors_auto_spin());
    CHECK(rr95_rider_colors_set_auto_spin(true) && rr95_rider_colors_auto_spin());
    RRLivery fresh;
    rr95_rider_colors_current(&fresh);
    CHECK(fresh.off && !rr95_livery_in_use(&fresh));
    CHECK(!strcmp(rr95_rider_colors_row_text(), "Custom Rider: Off"));

    memcpy(before, g_abRiderSkinRemap, sizeof before);
    CHECK(!rr95_rider_colors_apply_row(5));
    CHECK(!memcmp(before, g_abRiderSkinRemap, sizeof before));
    rr95_rider_colors_restore_row();
    CHECK(!memcmp(before, g_abRiderSkinRemap, sizeof before));

    RRLivery livery, read;
    rr95_livery_original(&livery);
    livery.parts[RR_LIVERY_HELMET] = (RRPartPaint){RR_PAINT_COLOR, 0, 1, 0xe61e1e};
    livery.parts[RR_LIVERY_BIKE] = (RRPartPaint){RR_PAINT_CURRENT, 11, 0, 0};
    livery.off = true;
    CHECK(rr95_rider_colors_choose(&livery));
    CHECK(file_has(ini, "rider_livery = helmet e61e1e +1, stripe own, suit own, bike scheme 12, custom off"));
    CHECK(!strcmp(rr95_rider_colors_row_text(), "Custom Rider: Off"));
    memcpy(before, g_abRiderSkinRemap, sizeof before);
    CHECK(!rr95_rider_colors_apply_row(2) && !memcmp(before, g_abRiderSkinRemap, sizeof before));
    CHECK(rr95_bike_colors_startup(store) && rr95_rider_colors_startup(store, data));
    rr95_rider_colors_current(&read);
    CHECK(read.off && rr95_livery_same(&read, &livery) && !rr95_rider_colors_apply_row(2));
    livery.off = false;
    CHECK(rr95_rider_colors_choose(&livery));
    CHECK(file_has(ini, "rider_livery = helmet e61e1e +1, stripe own, suit own, bike scheme 12 "));
    CHECK(!strcmp(rr95_rider_colors_row_text(), "Custom Rider: On"));
    const uint32_t *true_colors = NULL;
    CHECK(rr95_rider_colors_true_row(&true_colors) == -1 && !true_colors);
    for (int row = 0; row < RR_LIVERY_ROWS; ++row) {
        CHECK(rr95_rider_colors_apply_row(row));
        CHECK(rr95_rider_colors_true_row(&true_colors) == row && true_colors);
        for (int v = 0; v < 256; ++v) CHECK(!true_colors[v] == (in_part(v) != RR_LIVERY_HELMET));
        for (int other = 0; other < RR_LIVERY_ROWS; ++other)
            if (other != row) CHECK(!memcmp(before[other], g_abRiderSkinRemap[other], 256));
        CHECK(memcmp(before[row], g_abRiderSkinRemap[row], 256));
        for (int v = 0; v < 256; ++v)
            if (in_part(v) == RR_LIVERY_BIKE) CHECK(g_abRiderSkinRemap[row][v] == before[11][v]);
            else if (in_part(v) < 0) CHECK(g_abRiderSkinRemap[row][v] == before[row][v]);
        rr95_rider_colors_restore_row();
        CHECK(!memcmp(before, g_abRiderSkinRemap, sizeof before) && rr95_rider_colors_true_row(NULL) == -1);
    }
    CHECK(rr95_rider_colors_apply_row(3) && rr95_rider_colors_apply_row(4));
    rr95_rider_colors_restore_row();
    CHECK(!memcmp(before, g_abRiderSkinRemap, sizeof before));
    CHECK(!rr95_rider_colors_apply_row(-1) && !rr95_rider_colors_apply_row(15));

    CHECK(rr95_bike_colors_select(RR_BIKE_COLORS_SATURN));
    memcpy(before, g_abRiderSkinRemap, sizeof before);
    CHECK(rr95_rider_colors_apply_row(0));
    for (int v = 0; v < 256; ++v)
        if (in_part(v) == RR_LIVERY_BIKE) CHECK(g_abRiderSkinRemap[0][v] == rr95_saturn_bike_colors[11][v]);
    rr95_rider_colors_restore_row();
    CHECK(!memcmp(before, g_abRiderSkinRemap, sizeof before));
    CHECK(rr95_bike_colors_select(RR_BIKE_COLORS_ORIGINAL));

    rr_settings_close(store);
    store = open_store(ini);
    CHECK(rr95_bike_colors_startup(store) && rr95_rider_colors_startup(store, data));
    rr95_rider_colors_current(&read);
    CHECK(rr95_livery_same(&read, &livery));

    for (int slot = 0; slot < RR95_LIVERY_SLOTS; ++slot) CHECK(!rr95_rider_colors_slot(slot, &read));
    snprintf(livery.name, sizeof livery.name, "Fire, Bird");
    CHECK(rr95_rider_colors_store_slot(2, &livery));
    RRLivery unnamed = livery;
    unnamed.name[0] = 0;
    CHECK(rr95_rider_colors_store_slot(7, &unnamed));
    CHECK(!rr95_rider_colors_store_slot(8, &livery) && !rr95_rider_colors_store_slot(-1, &livery));
    rr_settings_close(store);
    CHECK(file_has(ini, "livery_3 = Fire Bird: helmet e61e1e +1"));
    CHECK(file_has(ini, "livery_8 = Outfit 8: helmet"));
    store = open_store(ini);
    CHECK(rr95_bike_colors_startup(store) && rr95_rider_colors_startup(store, data));
    CHECK(rr95_rider_colors_slot(2, &read) && rr95_livery_same(&read, &livery) && !strcmp(read.name, "Fire Bird"));
    CHECK(rr95_rider_colors_slot(7, &read) && !strcmp(read.name, "Outfit 8"));
    CHECK(!rr95_rider_colors_slot(0, &read));
    CHECK(rr95_rider_colors_clear_slot(2) && !rr95_rider_colors_slot(2, &read));
    CHECK(rr95_rider_colors_clear_slot(2));

    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    const char *junk = "helmet sparkly";
    CHECK(rr_settings_set(key, "RR95RiderLivery", RR_SETTING_STRING, junk, strlen(junk) + 1) == RR_OK);
    rr_settings_close_key(key);
    CHECK(rr95_bike_colors_startup(store) && rr95_rider_colors_startup(store, data));
    rr95_rider_colors_current(&read);
    CHECK(rr95_livery_is_original(&read));
    CHECK(rr95_rider_colors_choose(&livery));

    char save[MAX_PATH], sidecar[MAX_PATH], other[MAX_PATH];
    path_in(save, sizeof save, "career.RRS");
    CHECK(rr95_save_livery_path(save, sidecar, sizeof sidecar));
    path_in(other, sizeof other, "career.livery");
    CHECK(!strcmp(sidecar, other));
    CHECK(rr95_save_livery_path("C:\\a.b\\noext", other, sizeof other) && !strcmp(other, "C:\\a.b\\noext.livery"));
    CHECK(rr95_save_livery_path("test.livery", other, sizeof other) && strcmp(other, "test.livery"));
    uint8_t bytes[RR95_SAVE_BYTES] = {0};
    CHECK(write_bytes(save, bytes, sizeof bytes));
    DeleteFileA(sidecar);

    g_dwGameMode = 2;
    snprintf(g_szSaveFilePath, sizeof g_szSaveFilePath, "%s", save);
    CHECK(!rr95_rider_colors_for_career());
    rr95_rider_colors_loaded(save);
    CHECK(rr95_rider_colors_for_career());
    rr95_rider_colors_current(&read);
    CHECK(rr95_livery_same(&read, &livery));
    RRLivery stock;
    rr95_livery_original(&stock);
    stock.off = true;
    CHECK(rr95_rider_colors_choose(&stock));
    CHECK(rr95_livery_read_file(sidecar, &read) && read.off && rr95_livery_is_original(&read));
    RRLivery career;
    rr95_livery_original(&career);
    career.parts[RR_LIVERY_SUIT] = (RRPartPaint){RR_PAINT_COLOR, 0, -2, 0x50288c};
    career.off = true;
    CHECK(rr95_rider_colors_choose(&career));
    CHECK(exists(sidecar) && rr95_livery_read_file(sidecar, &read) && read.off && rr95_livery_same(&read, &career));
    CHECK(!strcmp(rr95_rider_colors_row_text(), "Custom Rider: Off") && !rr95_rider_colors_apply_row(1));
    career.off = false;
    CHECK(rr95_rider_colors_choose(&career));
    CHECK(exists(sidecar) && rr95_livery_read_file(sidecar, &read) && !read.off && rr95_livery_same(&read, &career));
    CHECK(!strcmp(rr95_rider_colors_row_text(), "Custom Rider: On") && rr95_rider_colors_apply_row(1));
    rr95_rider_colors_restore_row();
    CHECK(file_has(ini, "rider_livery = helmet e61e1e +1"));
    uint8_t original_bytes[RR95_SAVE_BYTES];
    FILE *file = fopen(save, "rb");
    CHECK(file && fread(original_bytes, 1, sizeof original_bytes, file) == sizeof original_bytes && fgetc(file) == EOF);
    if (file) fclose(file);
    CHECK(!memcmp(original_bytes, bytes, sizeof bytes));

    g_dwGameMode = 1;
    rr95_rider_colors_current(&read);
    CHECK(rr95_livery_same(&read, &livery));
    g_dwGameMode = 2;
    snprintf(g_szSaveFilePath, sizeof g_szSaveFilePath, "%s", "");
    rr95_rider_colors_current(&read);
    CHECK(rr95_livery_same(&read, &livery));

    char second[MAX_PATH], second_sidecar[MAX_PATH];
    path_in(second, sizeof second, "second.RRS");
    CHECK(rr95_save_livery_path(second, second_sidecar, sizeof second_sidecar));
    DeleteFileA(second_sidecar);
    snprintf(g_szSaveFilePath, sizeof g_szSaveFilePath, "%s", second);
    rr95_rider_colors_saved(second);
    CHECK(exists(second_sidecar) && rr95_livery_read_file(second_sidecar, &read) && rr95_livery_same(&read, &livery));
    snprintf(g_szSaveFilePath, sizeof g_szSaveFilePath, "%s", save);
    rr95_rider_colors_loaded(save);
    rr95_rider_colors_current(&read);
    CHECK(rr95_livery_same(&read, &career));

    /* The save dialog sets the destination before invoking SaveGameData. */
    bool from_career = rr95_rider_colors_for_career();
    CHECK(from_career);
    snprintf(g_szSaveFilePath, sizeof g_szSaveFilePath, "%s", second);
    rr95_rider_colors_save_as(from_career, notify_saved);
    CHECK(rr95_livery_read_file(second_sidecar, &read) && rr95_livery_same(&read, &career) && !read.off);
    CHECK(rr95_livery_read_file(sidecar, &read) && rr95_livery_same(&read, &career));

    char disc_save[MAX_PATH], disc_livery[MAX_PATH];
    snprintf(disc_save, sizeof disc_save, "%s\\Disc.RRS", data);
    CHECK(rr95_save_livery_path(disc_save, disc_livery, sizeof disc_livery));
    CHECK(write_bytes(disc_save, bytes, sizeof bytes));
    DeleteFileA(disc_livery);
    snprintf(g_szSaveFilePath, sizeof g_szSaveFilePath, "%s", disc_save);
    rr95_rider_colors_loaded(disc_save);
    CHECK(!rr95_rider_colors_choose(&career) && !exists(disc_livery));

    char backup[MAX_PATH], backup_sidecar[MAX_PATH];
    path_in(backup, sizeof backup, "backup\\career.RRS");
    path_in(backup_sidecar, sizeof backup_sidecar, "backup\\career.livery");
    CHECK(rr95_save_backup(save));
    CHECK(exists(backup) && exists(backup_sidecar) && exists(sidecar));
    CHECK(rr95_livery_read_file(backup_sidecar, &read) && rr95_livery_same(&read, &career));
    DeleteFileA(sidecar);
    CHECK(rr95_save_backup(save) && exists(backup) && !exists(backup_sidecar));
    CHECK(rr95_livery_write_file(sidecar, &career));
    HANDLE held = CreateFileA(sidecar, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    CHECK(held != INVALID_HANDLE_VALUE);
    if (held != INVALID_HANDLE_VALUE) {
        CHECK(!rr95_save_delete(save) && exists(save) && exists(sidecar));
        CloseHandle(held);
    }
    CHECK(rr95_save_delete(save));
    CHECK(!exists(save) && !exists(sidecar) && exists(backup) && exists(backup_sidecar));

    char game[MAX_PATH], game_save[MAX_PATH], game_sidecar[MAX_PATH], saves[MAX_PATH], imported[MAX_PATH],
        imported_sidecar[MAX_PATH];
    path_in(game, sizeof game, "game");
    path_in(saves, sizeof saves, "saves");
    CreateDirectoryA(game, NULL);
    snprintf(game_save, sizeof game_save, "%s\\Old.RRS", game);
    snprintf(game_sidecar, sizeof game_sidecar, "%s\\Old.livery", game);
    CHECK(write_bytes(game_save, bytes, sizeof bytes) && rr95_livery_write_file(game_sidecar, &career));
    SetFileAttributesA(game_sidecar, FILE_ATTRIBUTE_READONLY);
    CHECK(rr95_save_import(game_save, saves, imported, sizeof imported));
    CHECK(rr95_save_livery_path(imported, imported_sidecar, sizeof imported_sidecar));
    CHECK(exists(imported_sidecar) && rr95_livery_read_file(imported_sidecar, &read) && rr95_livery_same(&read,
                                                                                                         &career));
    CHECK(!(GetFileAttributesA(imported_sidecar) & FILE_ATTRIBUTE_READONLY));
    SetFileAttributesA(game_sidecar, FILE_ATTRIBUTE_NORMAL);
    DeleteFileA(imported_sidecar);
    CHECK(rr95_save_import(game_save, saves, imported, sizeof imported) && exists(imported_sidecar));
    CHECK(rr95_livery_write_file(imported_sidecar, &livery));
    char separate[MAX_PATH];
    CHECK(rr95_save_import(game_save, saves, separate, sizeof separate) && strcmp(separate, imported));
    CHECK(rr95_livery_read_file(imported_sidecar, &read) && rr95_livery_same(&read, &livery));
    CHECK(rr95_save_livery_path(separate, other, sizeof other));
    CHECK(rr95_livery_read_file(other, &read) && rr95_livery_same(&read, &career));
    DeleteFileA(separate);
    DeleteFileA(other);
    DeleteFileA(imported_sidecar);

    g_dwGameMode = 0;
    rr_settings_close(store);
    memcpy(g_abRiderSkinRemap, shipped, sizeof shipped);
}

static void test_disabled(const char *ini)
{
    char data[MAX_PATH];
    path_in(data, sizeof data, "data");
    FILE *file = fopen(ini, "wb");
    CHECK(file != NULL);
    if (file) {
        fputs("[Features]\r\nrider_colors = false\r\n[Player]\r\nrider_livery = helmet e61e1e\r\n", file);
        fclose(file);
    }
    RRSettings *store = open_store(ini);
    static uint8_t before[15][256];
    memcpy(before, g_abRiderSkinRemap, sizeof before);
    CHECK(rr95_bike_colors_startup(store) && rr95_rider_colors_startup(store, data) && !rr95_rider_colors_available());
    CHECK(!rr95_rider_colors_apply_row(2) && !memcmp(before, g_abRiderSkinRemap, sizeof before));
    rr_settings_close(store);
    char missing[MAX_PATH];
    path_in(missing, sizeof missing, "nothing");
    store = open_store(ini);
    CHECK(rr95_bike_colors_startup(store));
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    uint8_t on = 1;
    CHECK(rr_settings_set(key, "RR95RiderColors", RR_SETTING_BINARY, &on, 1) == RR_OK);
    rr_settings_close_key(key);
    CHECK(rr95_rider_colors_startup(store, missing) && !rr95_rider_colors_available());
    rr_settings_close(store);
}

static uint32_t fuzz_state = 0x9e3779b9u;

static uint32_t fuzz_next(void)
{
    fuzz_state ^= fuzz_state << 13;
    fuzz_state ^= fuzz_state >> 17;
    fuzz_state ^= fuzz_state << 5;
    return fuzz_state;
}

static bool sane(const RRLivery *livery)
{
    if (!memchr(livery->name, 0, sizeof livery->name)) return false;
    for (const char *c = livery->name; *c; ++c)
        if ((unsigned char)*c < 32 || strchr(":,;#\"\\", *c)) return false;
    for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
        const RRPartPaint *paint = &livery->parts[part];
        if (paint->source >= RR_PAINT_SOURCES || paint->brightness < -RR_LIVERY_BRIGHTNESS ||
            paint->brightness > RR_LIVERY_BRIGHTNESS)
            return false;
        if (paint->source == RR_PAINT_COLOR ? paint->rgb > 0xffffff :
                                              paint->row >= RR_LIVERY_ROWS && paint->row != RR_LIVERY_OWN_ROW)
            return false;
    }
    return true;
}

static bool check_parsed(const RRLiveryContext *context, const RRLivery *livery)
{
    bool ok = sane(livery);
    char text[RR_LIVERY_TEXT];
    size_t used = rr95_livery_format(livery, true, text, sizeof text);
    RRLivery back;
    ok = ok && used + 1 < sizeof text && rr95_livery_parse(text, &back) && rr95_livery_same(&back, livery) &&
         !strcmp(back.name, livery->name) && rr95_livery_in_use(&back) == rr95_livery_in_use(livery);
    uint8_t row[256];
    rr95_livery_build(context, livery, (const RRSkinRows *)g_abRiderSkinRemap, 0, row);
    return ok;
}

static int fuzz_parse(const RRLiveryContext *context, const char *text, int *accepted)
{
    RRLivery out, sentinel;
    memset(&sentinel, 0x5a, sizeof sentinel);
    out = sentinel;
    if (!rr95_livery_parse(text, &out)) return memcmp(&out, &sentinel, sizeof out) ? 1 : 0;
    ++*accepted;
    return check_parsed(context, &out) ? 0 : 1;
}

static int fuzz_file(const RRLiveryContext *context, const char *path, const void *bytes, size_t size, int *accepted)
{
    if (!write_bytes(path, bytes, size)) return 1;
    RRLivery out, sentinel;
    memset(&sentinel, 0x5a, sizeof sentinel);
    out = sentinel;
    if (!rr95_livery_read_file(path, &out)) return memcmp(&out, &sentinel, sizeof out) ? 1 : 0;
    ++*accepted;
    return check_parsed(context, &out) ? 0 : 1;
}

static void test_robust(const RRLiveryContext *context)
{
    static const char *const good[] = {
        "Red Devil: helmet c81e1e +2, stripe own, suit saturn own -1, bike pc 7, stripe off",
        "helmet e61e1e +1, stripe own, suit own, bike scheme 12, custom off",
        "Night Rider: helmet 161618 -3, stripe fixed 15 +3, suit scheme own, bike saturn 1, stripe matches suit",
        "Custom On, helmet own, stripe own, suit own, bike own"};
    int bad = 0, accepted = 0;
    char text[1024];
    for (size_t i = 0; i < sizeof good / sizeof good[0]; ++i) {
        size_t length = strlen(good[i]);
        for (size_t cut = 0; cut <= length; ++cut) {
            memcpy(text, good[i], cut);
            text[cut] = 0;
            bad += fuzz_parse(context, text, &accepted);
        }
        for (size_t at = 0; at < length; ++at) {
            snprintf(text, sizeof text, "%s", good[i]);
            for (int c = 1; c < 256; c += 7) {
                text[at] = (char)c;
                bad += fuzz_parse(context, text, &accepted);
            }
        }
    }
    CHECK(bad == 0 && accepted > 0);

    static const char *const nasty[] = {
        ":", "::::", " : ", ":helmet own", "a:b:c:d", ",", ",,,,", "   ", "\t\t", "\r\n", "\n helmet own",
        "helmet own,", "helmet own,,suit own", "helmet pc 99999999999999999999", "helmet pc -99999999999",
        "helmet pc 4294967297", "helmet pc 18446744073709551617", "helmet own +99999999999", "helmet own -",
        "helmet own +", "helmet own +-3", "helmet own - 3", "helmet own +3+3", "helmet pc 0x5", "helmet pc -1",
        "helmet scheme", "helmet scheme own own", "helmet c81e1", "helmet c81e1e1e", "helmet gggggg",
        "helmet c81e1e +3 +3", "custom", "custom on off", "custom off, custom on, helmet own", "stripe",
        "stripe off off",
        "helmet own, stripe off, stripe off", "\x7f\x7f\x7f", "\x01helmet own", "helmet\x01own", "\xff\xfe\xfd",
        "This name is far longer than twenty four characters and keeps going on: helmet own",
        "\x01\x02\x03: helmet c81e1e", "       : helmet c81e1e", "#;\"\\: helmet c81e1e"};
    bad = 0;
    for (size_t i = 0; i < sizeof nasty / sizeof nasty[0]; ++i) bad += fuzz_parse(context, nasty[i], &accepted);
    RRLivery out;
    CHECK(bad == 0 && !rr95_livery_parse(NULL, &out));
    CHECK(rr95_livery_parse("This name is far longer than twenty four characters and keeps going on: helmet own",
                            &out) && strlen(out.name) == RR_LIVERY_NAME - 1);
    CHECK(rr95_livery_parse("       : helmet c81e1e", &out) && !out.name[0] && out.parts[0].rgb == 0xc81e1e);

    static const char *const vocabulary[] = {
        "helmet", "stripe", "suit", "bike", "own", "pc", "fixed", "saturn", "scheme", "custom", "on", "off",
        "matches", "c81e1e", "FFFFFF", "000000", "15", "1", "0", "16", "+3", "-3", "+4", "-", "+", ",", ":", " ",
        "\t", "\r", "\n", "Red Devil", "99999999999", "-1", "#", ";", "\x01", "\xff"};
    enum { WORDS = sizeof vocabulary / sizeof vocabulary[0] };
    bad = 0;
    for (int round = 0; round < 40000; ++round) {
        size_t used = 0;
        int count = (int)(fuzz_next() % 24);
        for (int k = 0; k < count; ++k) {
            const char *piece = vocabulary[fuzz_next() % WORDS];
            size_t length = strlen(piece);
            if (used + length + 1 >= sizeof text) break;
            memcpy(text + used, piece, length);
            used += length;
        }
        text[used] = 0;
        bad += fuzz_parse(context, text, &accepted);
    }
    for (int round = 0; round < 20000; ++round) {
        size_t length = fuzz_next() % (sizeof text - 1);
        for (size_t k = 0; k < length; ++k) text[k] = (char)(fuzz_next() % 255 + 1);
        text[length] = 0;
        bad += fuzz_parse(context, text, &accepted);
    }
    CHECK(bad == 0);

    char path[MAX_PATH], folder[MAX_PATH];
    path_in(path, sizeof path, "fuzz.livery");
    path_in(folder, sizeof folder, "fuzz-folder");
    CreateDirectoryA(folder, NULL);
    memset(&out, 0x5a, sizeof out);
    RRLivery sentinel = out;
    CHECK(write_bytes(path, "", 0) && !rr95_livery_read_file(path, &out) && !memcmp(&out, &sentinel, sizeof out));
    CHECK(!rr95_livery_read_file(NULL, &out) && !rr95_livery_read_file(folder, &out));
    char missing[MAX_PATH];
    path_in(missing, sizeof missing, "no-such.livery");
    CHECK(!rr95_livery_read_file(missing, &out) && !memcmp(&out, &sentinel, sizeof out));
    CHECK(write_bytes(path, "helmet c81e1e\0, suit own\r\n", 26) && !rr95_livery_read_file(path, &out));
    CHECK(write_bytes(path, "\0helmet c81e1e\r\n", 16) && !rr95_livery_read_file(path, &out));
    CHECK(write_bytes(path, "helmet c81e1e\r\n\0\0\0", 18) && !rr95_livery_read_file(path, &out));
    CHECK(write_bytes(path, "helmet c81e1e", 13) && rr95_livery_read_file(path, &out) && out.parts[0].rgb == 0xc81e1e);
    CHECK(write_bytes(path, "helmet c81e1e\rsuit own", 22) && rr95_livery_read_file(path, &out) &&
          out.parts[RR_LIVERY_SUIT].source == RR_PAINT_CURRENT);
    static char huge[5000];
    memset(huge, 'a', sizeof huge);
    CHECK(write_bytes(path, huge, sizeof huge) && !rr95_livery_read_file(path, &out));
    for (size_t k = 0; k + 12 <= sizeof huge; k += 12) memcpy(huge + k, "helmet own, ", 12);
    CHECK(write_bytes(path, huge, sizeof huge) && !rr95_livery_read_file(path, &out));

    RRLivery livery;
    rr95_livery_original(&livery);
    livery.parts[RR_LIVERY_HELMET] = (RRPartPaint){RR_PAINT_COLOR, 0, 2, 0xc81e1e};
    livery.parts[RR_LIVERY_SUIT] = (RRPartPaint){RR_PAINT_SATURN, RR_LIVERY_OWN_ROW, -1, 0};
    livery.parts[RR_LIVERY_BIKE] = (RRPartPaint){RR_PAINT_FIXED, 14, 3, 0};
    livery.stripe_off = true;
    livery.off = true;
    CHECK(rr95_livery_write_file(path, &livery));
    char whole[RR_LIVERY_TEXT * 2];
    FILE *file = fopen(path, "rb");
    size_t size = file ? fread(whole, 1, sizeof whole, file) : 0;
    if (file) fclose(file);
    CHECK(size > 2 && rr95_livery_read_file(path, &out) && rr95_livery_same(&out, &livery) && out.off);
    bad = 0;
    int read_back = 0;
    for (size_t cut = 0; cut <= size; ++cut) bad += fuzz_file(context, path, whole, cut, &read_back);
    for (int round = 0; round < 300; ++round) {
        char bytes[700];
        size_t length = fuzz_next() % sizeof bytes;
        for (size_t k = 0; k < length; ++k) bytes[k] = (char)fuzz_next();
        if (round % 3 == 0 && length > size) {
            memcpy(bytes, whole, size);
            bytes[fuzz_next() % size] = (char)fuzz_next();
        }
        bad += fuzz_file(context, path, bytes, length, &read_back);
    }
    CHECK(bad == 0 && read_back > 0);
    DeleteFileA(path);
    RemoveDirectoryA(folder);
}

static void test_hsv(void)
{
    int worst = 0;
    unsigned exact = 0;
    for (uint32_t rgb = 0; rgb < 0x1000000u; ++rgb) {
        float h, sat, v;
        rr95_livery_rgb_hsv(rgb, &h, &sat, &v);
        uint32_t back = rr95_livery_hsv_rgb(h, sat, v);
        int gap = channel_gap(back, rgb);
        if (gap > worst) worst = gap;
        exact += back == rgb;
    }
    CHECK(worst <= 1);
    CHECK(exact == 0x1000000u);

    float h, sat, v;
    rr95_livery_rgb_hsv(0xff1493, &h, &sat, &v);
    CHECK(fabsf(h - 327.57f) < 0.01f && fabsf(sat - 235.0f / 255) < 1e-5f && v == 1.0f);
    CHECK(rr95_livery_hsv_rgb(h, sat, v) == 0xff1493);
    static const struct { float h, s, v; uint32_t rgb; } known[] = {
        {0, 1, 1, 0xff0000}, {60, 1, 1, 0xffff00}, {120, 1, 1, 0x00ff00}, {180, 1, 1, 0x00ffff},
        {240, 1, 1, 0x0000ff}, {300, 1, 1, 0xff00ff}, {360, 1, 1, 0xff0000}, {-60, 1, 1, 0xff00ff},
        {200, 0, 0.5f, 0x808080}, {90, 0.7f, 0, 0x000000}, {30, 2, 1, 0xff8000}, {30, -1, 1, 0xffffff}};
    for (size_t i = 0; i < sizeof known / sizeof known[0]; ++i)
        CHECK(rr95_livery_hsv_rgb(known[i].h, known[i].s, known[i].v) == known[i].rgb);
    rr95_livery_rgb_hsv(0x808080, &h, &sat, &v);
    CHECK(h == 0 && sat == 0 && fabsf(v - 128.0f / 255) < 1e-6f);
    rr95_livery_rgb_hsv(0x123456, NULL, NULL, NULL);

    int hue_worst = 0, settle = 0;
    for (int hi = 0; hi < 720; ++hi)
        for (int si = 0; si <= 64; ++si)
            for (int vi = 0; vi <= 64; ++vi) {
                float hue = hi * 0.5f, s0 = si / 64.0f, v0 = vi / 64.0f;
                uint32_t rgb = rr95_livery_hsv_rgb(hue, s0, v0);
                rr95_livery_rgb_hsv(rgb, &h, &sat, &v);
                settle += rr95_livery_hsv_rgb(h, sat, v) != rgb;
                CHECK(fabsf(v - v0) <= 0.5f / 255 + 1e-6f);
                if (vi >= 32 && si >= 32) {
                    float d = fabsf(h - hue);
                    if (d > 180) d = 360 - d;
                    if (d * 10 > hue_worst) hue_worst = (int)(d * 10);
                }
            }
    CHECK(settle == 0);
    CHECK(hue_worst <= 15);
}

static void test_free_saves(const char *ini)
{
    char data[MAX_PATH], sidecar[MAX_PATH];
    path_in(data, sizeof data, "data");
    path_in(sidecar, sizeof sidecar, "free.livery");
    DeleteFileA(ini);
    static uint8_t shipped[15][256];
    memcpy(shipped, g_abRiderSkinRemap, sizeof shipped);
    RRSettings *store = open_store(ini);
    CHECK(rr95_bike_colors_startup(store) && rr95_rider_colors_startup(store, data));
    RRLivery livery, read;
    rr95_livery_original(&livery);
    livery.parts[RR_LIVERY_HELMET] = (RRPartPaint){RR_PAINT_COLOR, 0, 0, 0xff1493};
    livery.parts[RR_LIVERY_STRIPE] = (RRPartPaint){RR_PAINT_COLOR, 0, 2, rr95_livery_hsv_rgb(200.5f, 0.37f, 0.61f)};
    livery.parts[RR_LIVERY_SUIT] = (RRPartPaint){RR_PAINT_COLOR, 0, -3, 0x010203};
    livery.parts[RR_LIVERY_BIKE] = (RRPartPaint){RR_PAINT_COLOR, 0, 0, 0xfffffe};
    livery.off = false;
    char text[RR_LIVERY_TEXT], want[RR_LIVERY_TEXT];
    snprintf(want, sizeof want, "helmet ff1493, stripe %06x +2, suit 010203 -3, bike fffffe",
             (unsigned)livery.parts[RR_LIVERY_STRIPE].rgb);
    rr95_livery_format(&livery, false, text, sizeof text);
    CHECK(!strcmp(text, want));
    CHECK(rr95_livery_parse(text, &read) && rr95_livery_same(&read, &livery));
    CHECK(rr95_rider_colors_choose(&livery));
    char line[RR_LIVERY_TEXT + 32];
    snprintf(line, sizeof line, "rider_livery = %s", want);
    CHECK(file_has(ini, line));
    rr_settings_close(store);
    store = open_store(ini);
    CHECK(rr95_bike_colors_startup(store) && rr95_rider_colors_startup(store, data));
    rr95_rider_colors_current(&read);
    CHECK(rr95_livery_same(&read, &livery) && !read.off);
    CHECK(rr95_rider_colors_store_slot(3, &livery) && rr95_rider_colors_slot(3, &read) &&
          rr95_livery_same(&read, &livery));
    CHECK(rr95_livery_write_file(sidecar, &livery) && rr95_livery_read_file(sidecar, &read) &&
          rr95_livery_same(&read, &livery));
    for (int i = 0; i < 2000; ++i) {
        uint32_t rgb = rr95_livery_hsv_rgb((fuzz_next() % 36000) / 100.0f, (fuzz_next() % 1001) / 1000.0f,
                                           (fuzz_next() % 1001) / 1000.0f);
        livery.parts[RR_LIVERY_HELMET].rgb = rgb;
        rr95_livery_format(&livery, false, text, sizeof text);
        CHECK(rr95_livery_parse(text, &read) && read.parts[RR_LIVERY_HELMET].rgb == rgb);
    }

    const RRLiveryContext *context = rr95_rider_colors_context();
    livery.parts[RR_LIVERY_HELMET].rgb = 0xff1493;
    CHECK(rr95_rider_colors_choose(&livery) && rr95_rider_colors_apply_row(4));
    const uint32_t *exact = NULL;
    CHECK(rr95_rider_colors_true_row(&exact) == 4 && exact);
    int helmet = 0;
    for (int v = 0; v < 256; ++v) {
        if (in_part(v) != RR_LIVERY_HELMET) continue;
        ++helmet;
        uint32_t rgb = exact[v] & 0xffffff;
        CHECK(rgb == rr95_livery_true_shade(0xff1493, context->tone[v]));
        CHECK(g_abRiderSkinRemap[4][v] == rr95_livery_nearest(context, rgb));
    }
    CHECK(helmet == 8 * 3);
    rr95_rider_colors_restore_row();
    CHECK(rr95_rider_colors_clear_slot(3));
    DeleteFileA(sidecar);
    rr_settings_close(store);
    memcpy(g_abRiderSkinRemap, shipped, sizeof shipped);
}

static void test_garbage_settings(const char *ini)
{
    char data[MAX_PATH];
    path_in(data, sizeof data, "data");
    static char line[600];
    memset(line, 'x', sizeof line - 1);
    line[sizeof line - 1] = 0;
    FILE *file = fopen(ini, "wb");
    CHECK(file != NULL);
    if (file) {
        fprintf(file, "[Player]\r\nrider_livery = helmet c81e1e +9, suit\r\nlivery_1 = :::\r\nlivery_2 = %s\r\n"
                      "livery_3 = helmet 12345\r\nlivery_4 = Good: helmet c81e1e\r\nlivery_5 =\r\n"
                      "livery_6 = \x01\x02\xff\r\nlivery_7 = Bad Name, really: helmet pc 99\r\n"
                      "livery_8 = helmet c81e1e\r\n",
                line);
        fclose(file);
    }
    RRSettings *store = open_store(ini);
    CHECK(rr95_bike_colors_startup(store) && rr95_rider_colors_startup(store, data) && rr95_rider_colors_available());
    RRLivery current, slot;
    rr95_rider_colors_current(&current);
    CHECK(sane(&current) && current.off && rr95_livery_is_original(&current));
    static uint8_t before[15][256];
    memcpy(before, g_abRiderSkinRemap, sizeof before);
    CHECK(!rr95_rider_colors_apply_row(2) && !memcmp(before, g_abRiderSkinRemap, sizeof before));
    int readable = 0;
    for (int i = -2; i < RR95_LIVERY_SLOTS + 2; ++i) {
        memset(&slot, 0, sizeof slot);
        if (rr95_rider_colors_slot(i, &slot)) {
            ++readable;
            CHECK(sane(&slot));
        }
    }
    CHECK(readable == 2 && rr95_rider_colors_slot(3, &slot) && !strcmp(slot.name, "Good"));
    CHECK(!rr95_rider_colors_slot(4, &slot) && rr95_rider_colors_slot(7, &slot) && !strcmp(slot.name, "Outfit 8"));
    rr_settings_close(store);
}

static void test_spin(void)
{
    static const int frames[2 * RR95_SPIN_STEPS + 1] = {18, 13, 7, 3, 7, 13, 18};
    static const int delays[2 * RR95_SPIN_STEPS + 1] = {800, 470, 350, 350, 350, 470, 800};
    for (int angle = -RR95_SPIN_STEPS; angle <= RR95_SPIN_STEPS; ++angle) {
        bool mirror = !(angle < 0);
        CHECK(rr95_rider_colors_spin_frame(angle, &mirror) == frames[angle + RR95_SPIN_STEPS]);
        CHECK(mirror == (angle < 0));
        CHECK(rr95_rider_colors_spin_delay(angle) == delays[angle + RR95_SPIN_STEPS]);
    }
    bool mirror = false;
    CHECK(RR95_SPIN_STEPS == 3 && RR95_SPIN_OPENING == RR95_SPIN_STEPS);
    CHECK(rr95_rider_colors_spin_frame(RR95_SPIN_OPENING, &mirror) == 18 && !mirror);
    CHECK(rr95_rider_colors_spin_frame(-99, &mirror) == 18 && mirror);
    CHECK(rr95_rider_colors_spin_frame(99, &mirror) == 18 && !mirror && rr95_rider_colors_spin_frame(0, NULL) == 3);
    CHECK(rr95_rider_colors_spin_delay(99) == 800 && rr95_rider_colors_spin_delay(-99) == 800);
    int sweep = 0;
    for (int angle = -RR95_SPIN_STEPS; angle <= RR95_SPIN_STEPS; ++angle) sweep += rr95_rider_colors_spin_delay(angle);
    CHECK(sweep == 3590);
}

static void test_words(void)
{
    for (int text = 0; text < RR_RIDER_TEXT_COUNT; ++text) CHECK(*rr95_rider_colors_text((RRRiderColorsText)text));
    CHECK(!*rr95_rider_colors_text(RR_RIDER_TEXT_COUNT));
    CHECK(!strcmp(rr95_rider_colors_text(RR_RIDER_ROW), "Custom Rider"));
    CHECK(!strcmp(rr95_rider_colors_text(RR_RIDER_TITLE), "Custom Rider"));
    CHECK(!strcmp(rr95_rider_colors_text(RR_RIDER_USE), "Use Custom Colors"));
    CHECK(!strcmp(rr95_rider_colors_text(RR_RIDER_SHOW_STRIPE), "Show Stripe"));
    CHECK(!strcmp(rr95_rider_colors_text(RR_RIDER_HUE), "Hue"));
    CHECK(strcmp(rr95_rider_colors_text(RR_RIDER_SHOW_STRIPE), rr95_rider_colors_text(RR_RIDER_STRIPE)));
    bool rider = false, livery = false;
    for (size_t i = 0; i < rr_schema_field_count; ++i) {
        rider |= !strcmp(rr_schema_fields[i].value, "RR95RiderColors");
        livery |= !strcmp(rr_schema_fields[i].value, "RR95RiderLivery") && rr_schema_fields[i].bytes >= RR_LIVERY_TEXT;
    }
    CHECK(rider && livery);
}

int main(int argc, char **argv)
{
    snprintf(root, sizeof root, "%s", argc > 1 ? argv[1] : "rider-colors-test");
    CreateDirectoryA(root, NULL);
    make_palette();
    static uint8_t fixed[15][256];
    memcpy(fixed, g_abRiderSkinRemap, sizeof fixed);
    memcpy(fixed[0], g_abRiderSkinRemap[5], 5 * 256);
    memcpy(fixed[5], g_abRiderSkinRemap[0], 5 * 256);
    RRLiveryContext context;
    CHECK(!rr95_livery_context_init(&context, NULL, NULL, NULL, palette));
    CHECK(rr95_livery_context_init(&context, (const RRSkinRows *)g_abRiderSkinRemap, (const RRSkinRows *)fixed,
                                   (const RRSkinRows *)rr95_saturn_bike_colors, palette));
    test_text();
    test_ramps(&context, (const RRSkinRows *)g_abRiderSkinRemap);
    test_stripe(&context, (const RRSkinRows *)g_abRiderSkinRemap);
    test_true_colors(&context, (const RRSkinRows *)g_abRiderSkinRemap);
    test_presets(&context, (const RRSkinRows *)g_abRiderSkinRemap, (const RRSkinRows *)fixed,
                 (const RRSkinRows *)rr95_saturn_bike_colors);
    char ini[MAX_PATH];
    path_in(ini, sizeof ini, "rr95.ini");
    test_game(ini);
    test_disabled(ini);
    test_robust(&context);
    test_garbage_settings(ini);
    test_free_saves(ini);
    test_hsv();
    test_spin();
    test_words();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures != 0;
}
