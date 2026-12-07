#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/renderer/twin.h"
#include "../src/renderer/haze_layer.h"
#include "../src/renderer/pixel_convert.h"

static int failures;

enum { TONE_TOLERANCE = 1 };

#define CHECK(condition)                                                                    \
    do {                                                                                    \
        if (!(condition)) {                                                                 \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                                     \
        }                                                                                   \
    } while (0)

static uint32_t random_state = 0x9e3779b9u;

static uint32_t random_word(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

static uint8_t full[1024], dim[1024];
static uint32_t lut[256];

static void make_palette(void)
{
    for (int i = 0; i < 256; ++i) {
        for (int c = 0; c < 3; ++c) full[i * 4 + c] = (uint8_t)random_word();
        full[i * 4 + 3] = (uint8_t)(i & 1);
    }
    full[0] = full[1] = full[2] = 0;
    full[17 * 4] = full[18 * 4];
    full[40 * 4 + 1] = full[90 * 4 + 1];
    for (int i = 0; i < 1024; ++i) dim[i] = (i & 3) == 3 ? full[i] : (uint8_t)(full[i] >> 1);
    rr_twin_lut_from_entries(full, lut);
}

static void to_colors(const uint8_t *entries, RRColor out[256])
{
    for (int i = 0; i < 256; ++i)
        out[i] = (RRColor){entries[i * 4], entries[i * 4 + 1], entries[i * 4 + 2], 255};
}

/* Every live color must come out of tone(reference color) exactly, as the race shows it. */
static bool tone_matches(const RRColor live[256], const RRTwinTone *tone)
{
    for (int i = 0; i < 256; ++i) {
        uint32_t twin = lut[i] | 0x05000000u, out;
        rr_twin_convert_row(&twin, 1, tone, &out);
        uint32_t want = (uint32_t)live[i].red << 16 | (uint32_t)live[i].green << 8 | live[i].blue;
        if (out != want) return false;
    }
    return true;
}

static void test_lut(void)
{
    CHECK(lut[0] == 0);
    for (int i = 1; i < 256; ++i)
        CHECK(lut[i] == ((uint32_t)full[i * 4] << 16 | (uint32_t)full[i * 4 + 1] << 8 | full[i * 4 + 2]));
}

/* The fades in RACEFADE.C, RACESTART.C, RACEPAUSE.C and RACELOAD.C, step for step. */
static void test_race_fades(void)
{
    RRColor live[256];
    RRTwinTone tone;
    to_colors(full, live);
    CHECK(rr_twin_tone_build(lut, live, &tone) && tone.identity && tone_matches(live, &tone));
    to_colors(dim, live);
    CHECK(rr_twin_tone_build(lut, live, &tone) && !tone.identity && tone_matches(live, &tone));

    double ramp[64] = {1.0, 1.0};
    for (int i = 2; i < 64; ++i) ramp[i] = ramp[i - 1] * 0.96;
    int steps = 0;
    for (int left = 63; left > 0; --left) {
        for (int i = 0; i < 256; ++i)
            live[i] = (RRColor){(uint8_t)(int)(dim[i * 4] * ramp[left]), (uint8_t)(int)(dim[i * 4 + 1] * ramp[left]),
                                (uint8_t)(int)(dim[i * 4 + 2] * ramp[left]), 255};
        CHECK(rr_twin_tone_build(lut, live, &tone) && tone_matches(live, &tone));
        ++steps;
    }
    uint8_t out[1024];
    memcpy(out, dim, sizeof out);
    for (int left = 63; left > 0; --left) {
        for (int i = 0; i < 256; ++i)
            for (int c = 0; c < 3; ++c) out[i * 4 + c] = (uint8_t)(int)((unsigned)out[i * 4 + c] * 0.96);
        to_colors(out, live);
        CHECK(rr_twin_tone_build(lut, live, &tone) && tone_matches(live, &tone));
        ++steps;
    }
    CHECK(steps == 126);
    memset(live, 0, sizeof live);
    CHECK(rr_twin_tone_build(lut, live, &tone) && tone_matches(live, &tone));
}

static void test_not_a_brightness_step(void)
{
    RRColor live[256];
    RRTwinTone tone;
    to_colors(full, live);
    live[18].red = (uint8_t)(live[17].red + 1);
    CHECK(!rr_twin_tone_build(lut, live, &tone));
    to_colors(full, live);
    live[90].green ^= 0x40;
    CHECK(!rr_twin_tone_build(lut, live, &tone));
    to_colors(full, live);
    live[200].blue ^= 1;
    bool unique = true;
    for (int i = 0; i < 256; ++i)
        if (i != 200 && (uint8_t)lut[i] == (uint8_t)lut[200]) unique = false;
    CHECK(rr_twin_tone_build(lut, live, &tone) == unique);
}

static void test_convert_and_compare(void)
{
    enum { W = 37 };
    uint32_t twin[W], shown[W], expected[W];
    RRColor live[256];
    RRTwinTone tone;
    to_colors(dim, live);
    CHECK(rr_twin_tone_build(lut, live, &tone));
    for (int x = 0; x < W; ++x) {
        int index = (int)(random_word() & 255);
        twin[x] = lut[index] | (uint32_t)(x % RR_TWIN_TAG_COUNT) << 24;
        expected[x] = (uint32_t)live[index].red << 16 | (uint32_t)live[index].green << 8 | live[index].blue;
    }
    rr_twin_convert_row(twin, W, &tone, shown);
    RRTwinCheck check;
    memset(&check, 0, sizeof check);
    rr_twin_compare_row(shown, expected, twin, W, 3, &check);
    CHECK(check.pixels == W && check.mismatched == 0);
    expected[11] ^= 1;
    expected[30] ^= 0x100;
    rr_twin_compare_row(shown, expected, twin, W, 4, &check);
    CHECK(check.pixels == 2 * W && check.mismatched == 2);
    CHECK(check.first_x == 11 && check.first_y == 4 && check.first_tag == 11 % RR_TWIN_TAG_COUNT);
    CHECK(check.by_tag[11 % RR_TWIN_TAG_COUNT] == 1 && check.by_tag[30 % RR_TWIN_TAG_COUNT] == 1);
    CHECK(check.first_shown == shown[11] && check.first_expected == expected[11]);
}

static void test_sync_rect(void)
{
    enum { W = 20, H = 9, PITCH = 24 };
    uint8_t pixels[PITCH * H];
    uint32_t twin[PITCH * H];
    for (int i = 0; i < PITCH * H; ++i) {
        pixels[i] = (uint8_t)random_word();
        twin[i] = lut[pixels[i]] | (uint32_t)RR_TWIN_TAG_SKY << 24;
    }
    pixels[3 * PITCH + 5] ^= 0x81;
    pixels[8 * PITCH + 19] ^= 0x42;
    pixels[0] ^= 0x10;
    twin[4 * PITCH + 6] &= 0xffffffu;
    uint32_t before[PITCH * H];
    memcpy(before, twin, sizeof twin);
    uint64_t changed = rr_twin_sync_rect(pixels, PITCH, twin, PITCH, lut, 2, 1, 18, 8, RR_TWIN_TAG_CLOUD);
    uint64_t expect = 0;
    expect += (lut[pixels[3 * PITCH + 5]] != (before[3 * PITCH + 5] & 0xffffffu));
    expect += (lut[pixels[8 * PITCH + 19]] != (before[8 * PITCH + 19] & 0xffffffu));
    expect += 1;
    CHECK(changed == expect);
    CHECK(twin[3 * PITCH + 5] == RR_TWIN_PIXEL(lut, pixels[3 * PITCH + 5], RR_TWIN_TAG_CLOUD) ||
          lut[pixels[3 * PITCH + 5]] == (before[3 * PITCH + 5] & 0xffffffu));
    CHECK(twin[4 * PITCH + 6] == RR_TWIN_PIXEL(lut, pixels[4 * PITCH + 6], RR_TWIN_TAG_CLOUD));
    CHECK(twin[0] == before[0]);
    for (int y = 1; y < H; ++y)
        for (int x = 2; x < W; ++x) CHECK((twin[y * PITCH + x] & 0xffffffu) == lut[pixels[y * PITCH + x]]);
}

static void test_target_lookup(void)
{
    enum { PITCH = 16, H = 4 };
    static uint8_t storage[PITCH * H + 16];
    uint8_t *pixels = storage + 8;
    uint32_t twin[PITCH * H];
    rr_twin_target = (RRTwinTarget){pixels, PITCH * H, PITCH, twin, lut, 0, NULL, NULL};
    CHECK(rr_twin_at(pixels) == twin);
    CHECK(rr_twin_at(pixels + 2 * PITCH + 5) == twin + 2 * PITCH + 5);
    CHECK(rr_twin_at(pixels + PITCH * H) == NULL);
    CHECK(rr_twin_at(storage + 7) == NULL);
    CHECK(rr_twin_run(pixels + PITCH + 10, 6) == twin + PITCH + 10);
    CHECK(rr_twin_run(pixels + PITCH + 10, 7) == twin + PITCH + 10);
    CHECK(rr_twin_run(pixels + 3 * PITCH + 10, 6) == twin + 3 * PITCH + 10);
    CHECK(rr_twin_run(pixels + 3 * PITCH + 10, 7) == NULL);
    CHECK(rr_twin_run(pixels + PITCH + 10, 0) == twin + PITCH + 10);
    memset(&rr_twin_target, 0, sizeof rr_twin_target);
    CHECK(rr_twin_at(pixels) == NULL);
}

static uint32_t shade_by_hand(uint32_t color)
{
    int add[3] = {4, 12, 20}, out = 0;
    for (int c = 0; c < 3; ++c) {
        int value = (int)((color >> (16 - 8 * c)) & 255) / 2 + add[c];
        out |= (value > 255 ? 255 : value) << (16 - 8 * c);
    }
    return (uint32_t)out;
}

/* The 3DO rule, one shadow and one over another, and the clamp at full white. */
static void test_shade_blend(void)
{
    CHECK(rr_twin_shade(0) == 0x040c14u);
    CHECK(rr_twin_shade(0xffffffu) == 0x838b93u);
    CHECK(rr_twin_shade(0x0d000000u | 0x80402010u) == shade_by_hand(0x80402010u));
    CHECK(rr_twin_shade(0xfe000000u | 0x123456u) == shade_by_hand(0x123456u));
    for (int i = 0; i < 4096; ++i) {
        uint32_t color = random_word() & 0xffffffu;
        CHECK(rr_twin_shade(color) == shade_by_hand(color));
        CHECK(rr_twin_shade(rr_twin_shade(color)) == shade_by_hand(shade_by_hand(color)));
        uint32_t shaded = rr_twin_shade(color);
        CHECK(((shaded >> 16) & 255) <= 131 && ((shaded >> 8) & 255) <= 139 && (shaded & 255) <= 147);
    }
    uint32_t settled = 0xffffffu;
    for (int i = 0; i < 9; ++i) settled = rr_twin_shade(settled);
    CHECK(settled == 0x081828u && rr_twin_shade(settled) == settled);
}

/* One pixel through the span door: the 8-bit table as before, the twin blended, the record kept. */
static void test_shade_pixel(void)
{
    uint8_t table[256];
    for (int i = 0; i < 256; ++i) table[i] = (uint8_t)(i * 29 + 3);
    uint8_t pixel = 77;
    uint32_t twin = lut[77] | (uint32_t)RR_TWIN_TAG_ROAD << 24, side = 0xdeadbeefu;
    rr_twin_shade_pixel(&pixel, table, &twin, &side);
    CHECK(pixel == table[77]);
    CHECK(twin == (rr_twin_shade(lut[77]) | (uint32_t)RR_TWIN_TAG_SHADE << 24));
    CHECK(RR_TWIN_SIDE_UNDER(side) == 77 && RR_TWIN_SIDE_AFTER(side) == table[77] && RR_TWIN_SIDE_DEPTH(side) == 1);

    rr_twin_shade_pixel(&pixel, table, &twin, &side);
    CHECK(pixel == table[table[77]]);
    CHECK(twin == (rr_twin_shade(rr_twin_shade(lut[77])) | (uint32_t)RR_TWIN_TAG_SHADE << 24));
    CHECK(RR_TWIN_SIDE_UNDER(side) == 77 && RR_TWIN_SIDE_AFTER(side) == pixel && RR_TWIN_SIDE_DEPTH(side) == 2);

    pixel = 5;
    twin = lut[5] | (uint32_t)RR_TWIN_TAG_RIDER << 24;
    rr_twin_shade_pixel(&pixel, table, &twin, &side);
    CHECK(RR_TWIN_SIDE_UNDER(side) == 5 && RR_TWIN_SIDE_DEPTH(side) == 1);

    pixel = 9;
    twin = lut[5] | (uint32_t)RR_TWIN_TAG_SHADE << 24;
    rr_twin_shade_pixel(&pixel, table, &twin, &side);
    CHECK(RR_TWIN_SIDE_UNDER(side) == 9 && RR_TWIN_SIDE_DEPTH(side) == 1);

    for (int i = 0; i < 300; ++i) rr_twin_shade_pixel(&pixel, table, &twin, &side);
    CHECK(RR_TWIN_SIDE_DEPTH(side) == 255 && (twin & 0xffffffu) == 0x081828u);

    pixel = 40;
    twin = lut[40];
    rr_twin_shade_pixel(&pixel, table, &twin, NULL);
    CHECK(pixel == table[40] && twin == (rr_twin_shade(lut[40]) | (uint32_t)RR_TWIN_TAG_SHADE << 24));
    pixel = 40;
    rr_twin_shade_pixel(&pixel, table, NULL, NULL);
    CHECK(pixel == table[40]);
}

static int tone_error(const RRTwinTone *tone, int (*ideal)(int v, int step), int step)
{
    int worst = 0;
    for (int v = 0; v < 256; ++v) {
        int want = ideal(v, step);
        int got[3] = {tone->red[v], tone->green[v], tone->blue[v]};
        for (int c = 0; c < 3; ++c) {
            int error = got[c] > want ? got[c] - want : want - got[c];
            if (error > worst) worst = error;
        }
    }
    return worst;
}

static bool tone_monotonic(const RRTwinTone *tone)
{
    for (int v = 1; v < 256; ++v)
        if (tone->red[v] < tone->red[v - 1] || tone->green[v] < tone->green[v - 1] || tone->blue[v] < tone->blue[v - 1])
            return false;
    return true;
}

static double fade_ramp[64];

static int ideal_full(int v, int step)
{
    (void)step;
    return v;
}

static int ideal_dim(int v, int step)
{
    (void)step;
    return v >> 1;
}

static int ideal_fade_in(int v, int step)
{
    return (int)((v >> 1) * fade_ramp[step]);
}

static int ideal_fade_out(int v, int step)
{
    int value = v >> 1;
    for (int i = 0; i < step; ++i) value = (int)((unsigned)value * 0.96);
    return value;
}

static int ideal_black(int v, int step)
{
    (void)v;
    (void)step;
    return 0;
}

/*
 * Shadow colors are channel values no palette color uses, so the curves must carry them through
 * every dim and fade too: close to the same dim or fade done on the value itself, never out of
 * order, and every palette color still exact.
 */
static void test_tone_between_palette_values(void)
{
    RRColor live[256];
    RRTwinTone tone;
    int worst = 0;
    to_colors(full, live);
    CHECK(rr_twin_tone_build(lut, live, &tone) && tone.identity);
    CHECK(tone_error(&tone, ideal_full, 0) == 0);
    to_colors(dim, live);
    CHECK(rr_twin_tone_build(lut, live, &tone) && tone_matches(live, &tone) && tone_monotonic(&tone));
    CHECK(tone_error(&tone, ideal_dim, 0) <= 1);
    fade_ramp[0] = fade_ramp[1] = 1.0;
    for (int i = 2; i < 64; ++i) fade_ramp[i] = fade_ramp[i - 1] * 0.96;
    for (int left = 63; left > 0; --left) {
        for (int i = 0; i < 256; ++i)
            live[i] = (RRColor){(uint8_t)(int)(dim[i * 4] * fade_ramp[left]), (uint8_t)(int)(dim[i * 4 + 1] * fade_ramp[left]),
                                (uint8_t)(int)(dim[i * 4 + 2] * fade_ramp[left]), 255};
        CHECK(rr_twin_tone_build(lut, live, &tone) && tone_matches(live, &tone) && tone_monotonic(&tone));
        int error = tone_error(&tone, ideal_fade_in, left);
        if (error > worst) worst = error;
    }
    uint8_t out[1024];
    memcpy(out, dim, sizeof out);
    for (int step = 1; step < 64; ++step) {
        for (int i = 0; i < 256; ++i)
            for (int c = 0; c < 3; ++c) out[i * 4 + c] = (uint8_t)(int)((unsigned)out[i * 4 + c] * 0.96);
        to_colors(out, live);
        CHECK(rr_twin_tone_build(lut, live, &tone) && tone_matches(live, &tone) && tone_monotonic(&tone));
        int error = tone_error(&tone, ideal_fade_out, step);
        if (error > worst) worst = error;
    }
    CHECK(worst <= TONE_TOLERANCE);
    memset(live, 0, sizeof live);
    CHECK(rr_twin_tone_build(lut, live, &tone) && tone_error(&tone, ideal_black, 0) == 0);
    printf("tone curves between palette values: at most %d off across 126 fade steps\n", worst);
}

/* The frame check expects the 3DO blend where a shadow was drawn and the 8-bit table left its index. */
static void test_expect_shades(void)
{
    enum { W = 8 };
    uint8_t table[256], indexed[W];
    uint32_t twin[W], side[W], expected[W], shown[W];
    RRColor live[256];
    RRTwinTone tone;
    for (int i = 0; i < 256; ++i) table[i] = (uint8_t)(i * 29 + 3);
    to_colors(dim, live);
    CHECK(rr_twin_tone_build(lut, live, &tone));
    for (int x = 0; x < W; ++x) {
        indexed[x] = (uint8_t)(x * 31 + 2);
        twin[x] = lut[indexed[x]] | (uint32_t)RR_TWIN_TAG_ROAD << 24;
        side[x] = 0;
    }
    for (int x = 1; x < 4; ++x) rr_twin_shade_pixel(&indexed[x], table, &twin[x], &side[x]);
    rr_twin_shade_pixel(&indexed[2], table, &twin[2], &side[2]);
    rr_twin_shade_pixel(&indexed[5], table, &twin[5], &side[5]);
    indexed[5] ^= 0x40;
    twin[6] = lut[indexed[6]] | (uint32_t)RR_TWIN_TAG_SHADOW << 24;
    for (int x = 0; x < W; ++x)
        expected[x] = (uint32_t)live[indexed[x]].red << 16 | (uint32_t)live[indexed[x]].green << 8 | live[indexed[x]].blue;
    uint32_t palette_five = expected[5];
    RRTwinCheck check;
    memset(&check, 0, sizeof check);
    rr_twin_expect_shades(indexed, twin, side, lut, NULL, &tone, W, expected, &check);
    CHECK(check.shaded == 3);
    for (int x = 1; x < 4; ++x) {
        uint32_t want = rr_twin_shade(lut[(uint8_t)(x * 31 + 2)]), shown_want;
        if (x == 2) want = rr_twin_shade(want);
        rr_twin_convert_row(&want, 1, &tone, &shown_want);
        CHECK(expected[x] == shown_want);
    }
    CHECK(expected[5] == palette_five);
    rr_twin_convert_row(twin, W, &tone, shown);
    rr_twin_compare_row(shown, expected, twin, W, 0, &check);
    CHECK(check.mismatched == 1 && check.first_x == 5 && check.first_tag == RR_TWIN_TAG_SHADE);
}

/*
 * The frame check expects a true-color rider pixel's own color, toned like the rest, while the 8-bit pixel is
 * still the index its paint row gave; a shadow over one blends that color, and a pixel the 8-bit side changed
 * since, or one with no true colors to compare with, is still compared with the palette and so reported.
 */
static void test_expect_true(void)
{
    enum { W = 9 };
    uint8_t table[256], indexed[W];
    uint32_t twin[W], side[W], expected[W], shown[W], true_colors[256];
    RRColor live[256];
    RRTwinTone tone;
    for (int i = 0; i < 256; ++i) {
        table[i] = (uint8_t)(i * 29 + 3);
        true_colors[i] = i % 3 ? RR_TWIN_TRUE | (random_word() & 0xffffffu) : 0;
    }
    to_colors(dim, live);
    CHECK(rr_twin_tone_build(lut, live, &tone));
    static const uint8_t origin[W] = {0, 4, 5, 7, 8, 10, 11, 13, 14};
    for (int x = 0; x < W; ++x) {
        indexed[x] = (uint8_t)(x * 31 + 2);
        twin[x] = lut[indexed[x]] | (uint32_t)RR_TWIN_TAG_RIDER << 24;
        side[x] = 0;
        if (x && x != 8) {
            twin[x] = (true_colors[origin[x]] & 0xffffffu) | (uint32_t)RR_TWIN_TAG_LIVERY << 24;
            side[x] = RR_TWIN_SIDE(origin[x], indexed[x], 0);
        }
    }
    rr_twin_shade_pixel(&indexed[3], table, &twin[3], &side[3]);
    rr_twin_shade_pixel(&indexed[4], table, &twin[4], &side[4]);
    rr_twin_shade_pixel(&indexed[4], table, &twin[4], &side[4]);
    CHECK(twin[3] >> 24 == RR_TWIN_TAG_SHADE && side[3] == (RR_TWIN_SIDE(7, indexed[3], 1) | RR_TWIN_SIDE_TRUE));
    CHECK(side[4] == (RR_TWIN_SIDE(8, indexed[4], 2) | RR_TWIN_SIDE_TRUE) && RR_TWIN_SIDE_DEPTH(side[4]) == 2);
    indexed[6] ^= 0x21;
    uint32_t want[W];
    for (int x = 0; x < W; ++x)
        expected[x] = (uint32_t)live[indexed[x]].red << 16 | (uint32_t)live[indexed[x]].green << 8 | live[indexed[x]].blue;
    memcpy(want, expected, sizeof want);
    uint32_t base[W];
    for (int x = 1; x < W; ++x) base[x] = true_colors[origin[x]] & 0xffffffu;
    base[3] = rr_twin_shade(base[3]);
    base[4] = rr_twin_shade(rr_twin_shade(base[4]));
    for (int x = 1; x < 6; ++x) rr_twin_convert_row(&base[x], 1, &tone, &want[x]);
    rr_twin_convert_row(&base[7], 1, &tone, &want[7]);
    RRTwinCheck check;
    memset(&check, 0, sizeof check);
    uint32_t without[W];
    memcpy(without, expected, sizeof without);
    rr_twin_expect_shades(indexed, twin, side, lut, true_colors, &tone, W, expected, &check);
    CHECK(check.painted == 4 && check.shaded == 2);
    for (int x = 0; x < W; ++x) CHECK(expected[x] == want[x]);
    rr_twin_convert_row(twin, W, &tone, shown);
    rr_twin_compare_row(shown, expected, twin, W, 0, &check);
    CHECK(check.mismatched == 1 && check.first_x == 6 && check.first_tag == RR_TWIN_TAG_LIVERY);

    RRTwinCheck blind;
    memset(&blind, 0, sizeof blind);
    rr_twin_expect_shades(indexed, twin, side, lut, NULL, &tone, W, without, &blind);
    CHECK(blind.painted == 0 && blind.shaded == 0);
    rr_twin_compare_row(shown, without, twin, W, 0, &blind);
    CHECK(blind.mismatched >= 6 && blind.by_tag[RR_TWIN_TAG_LIVERY] >= 4);

    uint8_t pixel = 9;
    uint32_t one = RR_TWIN_TRUE | 0x123456u | (uint32_t)RR_TWIN_TAG_LIVERY << 24, record = RR_TWIN_SIDE(40, 7, 0);
    rr_twin_shade_pixel(&pixel, table, &one, &record);
    CHECK(record == RR_TWIN_SIDE(9, table[9], 1) && one >> 24 == RR_TWIN_TAG_SHADE);
}

/* Haze over a twin frame: every pixel but a see-through shadow comes out as rr_haze_apply gives it, and a
 * shadow pixel takes the same haze worked out on its own blended color. */
static void test_haze_over_twin(void)
{
    enum { W = 24, H = 6 };
    uint8_t frame[W * H], step[W * H], written[W * H];
    uint32_t twin[W * H], plain[W * H], twinned[W * H];
    RRColor live[256], reference[256];
    uint32_t colors[RR_RACE_HAZE_STEPS][256];
    to_colors(dim, live);
    to_colors(full, reference);
    RRTwinTone tone;
    CHECK(rr_twin_tone_build(lut, live, &tone));
    RRRaceHaze haze;
    memset(&haze, 0, sizeof haze);
    haze.width = W;
    haze.rows = H;
    haze.top = 1;
    haze.bottom = H;
    haze.step = step;
    haze.written = written;
    haze.reference = reference;
    for (int s = 0; s < RR_RACE_HAZE_STEPS; ++s) {
        haze.scale[s] = (uint16_t)(RR_RACE_HAZE_ONE * (8 - s % 5) / 8);
        haze.offset[s] = (int16_t)(RR_RACE_HAZE_OFFSET_ONE * (s * 7 % 40));
    }
    rr_haze_colors(&haze, live, colors);
    int shades = 0;
    for (int i = 0; i < W * H; ++i) {
        frame[i] = (uint8_t)random_word();
        step[i] = (uint8_t)(i % 4 ? 1 + i % RR_RACE_HAZE_STEPS : 0);
        written[i] = i % 7 ? frame[i] : (uint8_t)(frame[i] + 1);
        bool shade = i % 3 == 0, painted = i % 5 == 1 && !shade;
        twin[i] = shade ? rr_twin_shade(lut[frame[i]]) | (uint32_t)RR_TWIN_TAG_SHADE << 24
                : painted ? (random_word() & 0xffffffu) | (uint32_t)RR_TWIN_TAG_LIVERY << 24
                          : lut[frame[i]] | (uint32_t)RR_TWIN_TAG_ROAD << 24;
        shades += (shade || painted) && step[i] && written[i] == frame[i] && i >= W;
    }
    rr_convert_row_xrgb8888(RR_PIXEL_INDEX8, frame, W * H, live, plain);
    for (int y = 0; y < H; ++y) rr_twin_convert_row(twin + y * W, W, &tone, twinned + y * W);
    uint32_t shown[W * H];
    memcpy(shown, twinned, sizeof shown);
    uint32_t hazed_plain = rr_haze_apply(&haze, (const uint32_t (*)[256])colors, frame, W, W, H, plain, W);
    uint32_t hazed_twin =
        rr_haze_apply_twin(&haze, (const uint32_t (*)[256])colors, live, frame, W, twin, W, W, H, shown, W, NULL);
    CHECK(hazed_plain == hazed_twin && shades > 0);
    for (int i = 0; i < W * H; ++i) {
        bool hazed = i >= W && step[i] && written[i] == frame[i];
        if (twin[i] >> 24 != RR_TWIN_TAG_SHADE && twin[i] >> 24 != RR_TWIN_TAG_LIVERY) {
            CHECK(shown[i] == plain[i]);
            continue;
        }
        if (!hazed) {
            CHECK(shown[i] == twinned[i]);
            continue;
        }
        RRRaceHaze one = haze;
        RRColor own_live = {(uint8_t)(twinned[i] >> 16), (uint8_t)(twinned[i] >> 8), (uint8_t)twinned[i], 255};
        RRColor own_reference = {(uint8_t)(twin[i] >> 16), (uint8_t)(twin[i] >> 8), (uint8_t)twin[i], 255};
        RRColor lives[256], references[256];
        uint32_t own[RR_RACE_HAZE_STEPS][256];
        for (int k = 0; k < 256; ++k) lives[k] = own_live, references[k] = own_reference;
        one.reference = references;
        rr_haze_colors(&one, lives, own);
        CHECK(shown[i] == own[step[i] - 1][0]);
    }
}

static int channel_of(uint32_t color, int c)
{
    return (int)(color >> (16 - 8 * c) & 255);
}

/* The smooth haze over a twin frame: fraction 255 gives the stepped haze, fraction 0 with no low level the
 * pixel's own color, anything between lies between its two levels, and the frame check agrees with all of it. */
static void test_smooth_haze_over_twin(void)
{
    enum { W = 32, H = 8 };
    uint8_t frame[W * H], step[W * H], written[W * H], low[W * H], fraction[W * H];
    uint32_t twin[W * H], twinned[W * H], stepped[W * H], smooth[W * H];
    RRColor live[256], reference[256];
    uint32_t colors[RR_RACE_HAZE_STEPS][256];
    to_colors(dim, live);
    to_colors(full, reference);
    RRTwinTone tone;
    CHECK(rr_twin_tone_build(lut, live, &tone));
    RRRaceHaze haze;
    memset(&haze, 0, sizeof haze);
    haze.width = W;
    haze.rows = H;
    haze.top = 0;
    haze.bottom = H;
    haze.step = step;
    haze.written = written;
    haze.reference = reference;
    for (int s = 0; s < RR_RACE_HAZE_STEPS; ++s) {
        haze.scale[s] = (uint16_t)(RR_RACE_HAZE_ONE * (8 - s % 5) / 8);
        haze.offset[s] = (int16_t)(RR_RACE_HAZE_OFFSET_ONE * (s * 7 % 40));
    }
    rr_haze_colors(&haze, live, colors);
    for (int i = 0; i < W * H; ++i) {
        frame[i] = (uint8_t)random_word();
        step[i] = (uint8_t)(i % 5 ? 1 + i % RR_RACE_HAZE_STEPS : 0);
        written[i] = i % 11 ? frame[i] : (uint8_t)(frame[i] + 1);
        low[i] = (uint8_t)(i % 4 ? random_word() % (RR_RACE_HAZE_STEPS + 1) : 0);
        fraction[i] = (uint8_t)(i % 3 == 0 ? 255 : i % 3 == 1 ? 0 : random_word());
        bool shade = i % 7 == 0, painted = i % 7 == 1;
        twin[i] = shade ? rr_twin_shade(lut[frame[i]]) | (uint32_t)RR_TWIN_TAG_SHADE << 24
                : painted ? 0xe040a0u | (uint32_t)RR_TWIN_TAG_LIVERY << 24
                          : lut[frame[i]] | (uint32_t)RR_TWIN_TAG_SCENERY << 24;
    }
    for (int y = 0; y < H; ++y) rr_twin_convert_row(twin + y * W, W, &tone, twinned + y * W);
    memcpy(stepped, twinned, sizeof stepped);
    memcpy(smooth, twinned, sizeof smooth);
    RRTwinCheck check;
    memset(&check, 0, sizeof check);
    uint32_t hazed = rr_haze_apply_twin(&haze, (const uint32_t (*)[256])colors, live, frame, W, twin, W, W, H, stepped, W,
                                        &check);
    CHECK(check.haze_pixels == 0 && check.mismatched == 0);
    haze.low = low;
    haze.fraction = fraction;
    CHECK(rr_haze_apply_twin(&haze, (const uint32_t (*)[256])colors, live, frame, W, twin, W, W, H, smooth, W, &check) ==
          hazed);
    CHECK(hazed > 0 && check.haze_pixels == hazed && check.mismatched == 0 && check.haze_mismatched == 0);
    int middle = 0;
    bool smooth_paint = false;
    uint64_t changed = 0;
    for (int i = 0; i < W * H; ++i) {
        bool on = step[i] && written[i] == frame[i];
        changed += on && smooth[i] != stepped[i];
        if (!on || fraction[i] == 255) {
            CHECK(smooth[i] == stepped[i]);
            continue;
        }
        if (fraction[i] == 0 && low[i] == 0) {
            CHECK(smooth[i] == twinned[i]);
            continue;
        }
        if (low[i] != 0) continue;
        ++middle;
        if (twin[i] >> 24 == RR_TWIN_TAG_LIVERY && smooth[i] != stepped[i]) smooth_paint = true;
        for (int c = 0; c < 3; ++c) {
            int a = channel_of(twinned[i], c), b = channel_of(stepped[i], c), got = channel_of(smooth[i], c);
            CHECK(got >= (a < b ? a : b) && got <= (a > b ? a : b));
        }
    }
    CHECK(smooth_paint && middle > 0 && check.haze_smoothed == changed && changed > 0);

    memcpy(smooth, twinned, sizeof smooth);
    twin[3] = (lut[frame[3]] ^ 0x404040u) | (uint32_t)RR_TWIN_TAG_SCENERY << 24;
    smooth[3] = twinned[3] ^ 0x404040u;
    step[3] = 2;
    written[3] = frame[3];
    fraction[3] = 128;
    memset(&check, 0, sizeof check);
    rr_haze_apply_twin(&haze, (const uint32_t (*)[256])colors, live, frame, W, twin, W, W, H, smooth, W, &check);
    CHECK(check.haze_mismatched == 1 && check.mismatched == 1 && check.first_x == 3 && check.first_y == 0);
}

/* Pixels a direct writer changed in the locked picture get their new color; the rest, shadows included,
 * keep theirs, and nothing outside the target is touched. */
static void test_note_rect(void)
{
    enum { PITCH = 16, H = 5 };
    uint8_t pixels[PITCH * H], before[6 * 3];
    uint32_t twin[PITCH * H], old[PITCH * H];
    for (int i = 0; i < PITCH * H; ++i) {
        pixels[i] = (uint8_t)random_word();
        twin[i] = i % 2 ? rr_twin_shade(lut[pixels[i]]) | (uint32_t)RR_TWIN_TAG_SHADE << 24 : lut[pixels[i]];
    }
    memcpy(old, twin, sizeof twin);
    for (int y = 0; y < 3; ++y) memcpy(before + y * 6, pixels + (y + 1) * PITCH + 4, 6);
    pixels[1 * PITCH + 5] ^= 0x33;
    pixels[3 * PITCH + 9] ^= 0x0f;
    pixels[4 * PITCH + 9] ^= 0x0f;
    rr_twin_note_rect(before, pixels, PITCH, 4, 1, 6, 3, RR_TWIN_TAG_HUD);
    for (int i = 0; i < PITCH * H; ++i) CHECK(twin[i] == old[i]);
    rr_twin_target = (RRTwinTarget){pixels, PITCH * H, PITCH, twin, lut, 0, NULL, NULL};
    rr_twin_note_rect(before, pixels, PITCH, 4, 1, 6, 3, RR_TWIN_TAG_HUD);
    memset(&rr_twin_target, 0, sizeof rr_twin_target);
    for (int i = 0; i < PITCH * H; ++i) {
        if (i == 1 * PITCH + 5 || i == 3 * PITCH + 9) CHECK(twin[i] == RR_TWIN_PIXEL(lut, pixels[i], RR_TWIN_TAG_HUD));
        else CHECK(twin[i] == old[i]);
    }
}

int main(void)
{
    make_palette();
    test_lut();
    test_race_fades();
    test_not_a_brightness_step();
    test_convert_and_compare();
    test_sync_rect();
    test_target_lookup();
    test_shade_blend();
    test_shade_pixel();
    test_tone_between_palette_values();
    test_expect_shades();
    test_expect_true();
    test_haze_over_twin();
    test_smooth_haze_over_twin();
    test_note_rect();
    CHECK(!strcmp(rr_twin_tag_name(RR_TWIN_TAG_SHADE), "shade") && !strcmp(rr_twin_tag_name(RR_TWIN_TAG_LIVERY), "livery"));
    CHECK((int)RR_TWIN_TAG_COUNT <= (int)RR_TWIN_TAG_LIMIT);
    CHECK(!strcmp(rr_twin_tag_name(RR_TWIN_TAG_SHADOW), "shadow") && !strcmp(rr_twin_tag_name(200), "unknown"));
    if (failures) {
        fprintf(stderr, "%d full-color twin checks failed\n", failures);
        return 1;
    }
    puts("Full-color twin: reference colors, 126 race fade steps, palettes that are not a brightness step, "
         "tone conversion, the frame check, rectangle sync, the door lookup, the 3DO shadow blend, single and "
         "overlapping shadows, the clamp, curves between palette values, the shadow check, true-color rider pixels, "
         "haze over the twin, smooth haze and direct writes passed.");
    return 0;
}
