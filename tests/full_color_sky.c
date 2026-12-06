#include "../src/features/full_color_sky.h"
#include "../src/features/sky_gradient.h"
#include "../src/settings/feature_flags.h"
#include "../src/settings/settings_schema.h"
#include "../src/renderer/sky_layer.h"
#include "../src/renderer/twin_target.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

void shim_log(const char *format, ...)
{
    (void)format;
}

enum { HW = 720, HH = 320, HALF = HW / 2, SKY = 3, ROCK = 50, CAR = 90, FW = 1200, FH = 480, AW = 64, AH = 32 };

static uint8_t horizon[HH][HW];
static uint16_t open_rows[HW];
static RRColor palette[256];

static void make_palette(void)
{
    for (int i = 0; i < 256; ++i) palette[i] = (RRColor){(uint8_t)i, (uint8_t)(255 - i), (uint8_t)(i * 7), 255};
    palette[SKY] = (RRColor){147, 175, 255, 255};
}

static RRRaceSkyGradient test_gradient(uint32_t rows)
{
    RRRaceSkyGradient g = {rows, SKY, {{0}}, {147, 175, 255, 255}};
    for (int i = 0; i < RR_SKY_GRADIENT_STOPS; ++i)
        g.stops[i] = (RRColor){(uint8_t)(100 + i * 12), (uint8_t)(164 + i * 4), (uint8_t)(200 + i * 4), 255};
    return g;
}

static void make_horizon(void)
{
    for (int x = 0; x < HW; ++x) {
        int top = 120 + (x * 37 % 40);
        open_rows[x] = (uint16_t)(top < 180 ? top : 180);
        for (int y = 0; y < HH; ++y) horizon[y][x] = y < top ? SKY : (uint8_t)(ROCK + (x % 5));
    }
}

static uint32_t rgb(uint8_t index)
{
    return (uint32_t)palette[index].red << 16 | (uint32_t)palette[index].green << 8 | palette[index].blue;
}

static void stock_blit(uint16_t *dst, int screen_width, int pan, bool widened)
{
    int nx = pan, remaining = screen_width;
    while (nx >= HW) nx -= HW;
    while (nx < 0) nx += HW;
    int first = 0, second = 1;
    if (nx >= HALF) {
        first = 1;
        second = 0;
        nx -= HALF;
    }
    int x = 0;
    if (nx) {
        for (int c = 0; c < nx; ++c) dst[x + c] = (uint16_t)(second * HALF + HALF - nx + c);
        x += nx;
        remaining -= nx;
    }
    int width = HALF < remaining ? HALF : remaining;
    for (int c = 0; c < width; ++c) dst[x + c] = (uint16_t)(first * HALF + c);
    x += width;
    remaining -= width;
    int next = second, other = first;
    while (widened && remaining > HALF) {
        for (int c = 0; c < HALF; ++c) dst[x + c] = (uint16_t)(next * HALF + c);
        x += HALF;
        remaining -= HALF;
        int swap = next;
        next = other;
        other = swap;
    }
    width = HALF < remaining ? HALF : remaining;
    for (int c = 0; c < width; ++c) dst[screen_width - width + c] = (uint16_t)(next * HALF + c);
}

static void test_pan(void)
{
    static uint16_t columns[2048];
    static const int widths[] = {640, 856, 1136, 2048};
    int checked = 0, wrong = 0;
    for (unsigned w = 0; w < sizeof widths / sizeof *widths; ++w) {
        for (int pan = -1500; pan <= 1500; pan += 7) {
            memset(columns, 0, sizeof columns);
            stock_blit(columns, widths[w], pan, widths[w] > 640);
            for (int c = 0; c < widths[w]; ++c) {
                uint32_t mine = rr_sky_horizon_column(pan, HW, (uint32_t)c);
                wrong += mine != columns[c];
                checked++;
            }
        }
    }
    CHECK(checked > 1000000 && wrong == 0);
    CHECK(rr_sky_horizon_column(0, HW, 0) == 0 && rr_sky_horizon_column(5, HW, 0) == HW - 5);
    CHECK(rr_sky_horizon_column(-5, HW, 0) == 5 && rr_sky_horizon_column(-725, HW, 1) == 6);
    CHECK(rr_sky_horizon_repeats(640, HW) == 2 && rr_sky_horizon_repeats(2048, HW) == 4);
}

static uint8_t frame[FH][FW];
static uint8_t written[HH][FW];
static uint32_t xrgb[FH][FW];
static uint32_t front[HH * FW];
static uint32_t scratch[(HH + 1) * FW];

static RRRaceSky sky_for(int pan, int width)
{
    RRRaceSky sky = {0};
    sky.x = 100;
    sky.y = 0;
    sky.width = (uint32_t)width;
    sky.rows = HH;
    sky.written = &written[0][0];
    sky.written_pitch = FW;
    sky.horizon = &horizon[0][0];
    sky.open = open_rows;
    sky.horizon_width = HW;
    sky.horizon_height = HH;
    sky.horizon_generation = 1;
    sky.pan = pan;
    sky.art_tint = (RRColor){255, 255, 255, 255};
    return sky;
}

static void paint_frame(const RRRaceSky *sky)
{
    memset(frame, 0, sizeof frame);
    for (uint32_t y = 0; y < sky->rows; ++y)
        for (uint32_t x = 0; x < sky->width; ++x) {
            uint8_t v = horizon[y][rr_sky_horizon_column(sky->pan, HW, x)];
            frame[y][sky->x + x] = v;
            written[y][x] = v;
        }
    for (int y = 60; y < 200; ++y)
        for (int x = 400; x < 460; ++x) frame[y][x] = CAR;
    for (int y = 100; y < 110; ++y)
        for (int x = 500; x < 520; ++x) frame[y][x] = (uint8_t)(SKY + 1);
    frame[150][300] = SKY;
    for (int y = 0; y < FH; ++y)
        for (int x = 0; x < FW; ++x) xrgb[y][x] = rgb(frame[y][x]);
}

static void test_foreground(void)
{
    RRRaceSky sky = sky_for(37, 856);
    paint_frame(&sky);
    written[150][300 - sky.x] = ROCK;
    uint32_t open = rr_sky_foreground(&frame[0][sky.x], FW, &xrgb[0][sky.x], FW, &written[0][0], FW, sky.width, sky.rows,
                                      front);
    uint32_t expected = 0;
    for (uint32_t y = 0; y < sky.rows; ++y)
        for (uint32_t x = 0; x < sky.width; ++x) expected += frame[y][sky.x + x] == written[y][x];
    CHECK(open == expected && open > 0);
    CHECK(front[100 * sky.width + 430 - sky.x] == (0xff000000u | rgb(CAR)));
    CHECK(front[105 * sky.width + 510 - sky.x] == (0xff000000u | rgb(SKY + 1)));
    CHECK(front[150 * sky.width + 300 - sky.x] == (0xff000000u | rgb(SKY)));
    CHECK(front[10 * sky.width + 10] == 0 && front[(HH - 1) * sky.width + 10] == 0);
    written[150][300 - sky.x] = SKY;
    rr_sky_foreground(&frame[0][sky.x], FW, &xrgb[0][sky.x], FW, &written[0][0], FW, sky.width, sky.rows, front);
    CHECK(front[150 * sky.width + 300 - sky.x] == 0);
}

static uint32_t art_pixels[AW * AH];
static uint32_t padded[2][(AW + 2) * (AH + 2)];

static void make_art(void)
{
    for (int y = 0; y < AH; ++y)
        for (int x = 0; x < AW; ++x) {
            bool inside = x >= 8 && x < 56 && y >= 4 && y < 28;
            art_pixels[y * AW + x] = inside ? 0xff000000u | (uint32_t)(x * 4) << 16 | 0xe0e0u : 0;
        }
}

static int distinct(const uint32_t *values, int count)
{
    static uint8_t seen[1 << 24];
    memset(seen, 0, sizeof seen);
    int n = 0;
    for (int i = 0; i < count; ++i) {
        uint32_t v = values[i] & 0xffffff;
        n += !seen[v];
        seen[v] = 1;
    }
    return n;
}

static void test_compose(void)
{
    make_art();
    RRRaceSkyArt art = {AW, AH, art_pixels};
    CHECK(rr_sky_art_pixels(&art, false, padded[0]) && rr_sky_art_pixels(&art, true, padded[1]));
    CHECK(padded[0][0] == 0 && padded[0][(4 + 1) * (AW + 2) + 8 + 1] == art_pixels[4 * AW + 8]);
    CHECK(padded[1][(4 + 1) * (AW + 2) + (AW - 1 - 8) + 1] == art_pixels[4 * AW + 8]);
    const uint32_t *caches[2] = {padded[0], padded[1]};
    RRRaceSkyCloud cloud = {300.25f, 20.5f, 256.0f, 128.0f, 0, false};
    RRRaceSky sky = sky_for(-211, 856);
    sky.art = &art;
    sky.art_count = 1;
    sky.clouds = &cloud;
    sky.cloud_count = 1;
    CHECK(rr_sky_valid(&sky, FW, FH));
    paint_frame(&sky);
    static uint32_t before[FH][FW];
    memcpy(before, xrgb, sizeof xrgb);
    uint32_t open = rr_sky_compose(&sky, palette, caches, &frame[0][sky.x], FW, &xrgb[0][sky.x], FW, scratch);
    CHECK(open > 0);
    int foreground_changed = 0, horizon_wrong = 0, cloud_below = 0, cloud_pixels = 0;
    static uint32_t inner[200 * 100];
    int inner_count = 0;
    for (uint32_t y = 0; y < sky.rows; ++y)
        for (uint32_t x = 0; x < sky.width; ++x) {
            uint32_t fx = sky.x + x, column = rr_sky_horizon_column(sky.pan, HW, x);
            bool clear = frame[y][fx] == written[y][x];
            if (!clear) {
                foreground_changed += xrgb[y][fx] != before[y][fx];
                continue;
            }
            uint32_t base = rgb(horizon[y][column]);
            if (xrgb[y][fx] != base) {
                cloud_pixels++;
                cloud_below += y >= open_rows[column];
            }
            bool under_cloud = fx >= 300 && fx < 557 && y >= 20 && y < 149;
            if (!under_cloud) horizon_wrong += xrgb[y][fx] != base;
            if (fx >= 340 && fx < 520 && y >= 48 && y < 100 && y < open_rows[column] && inner_count < 200 * 100)
                inner[inner_count++] = xrgb[y][fx];
        }
    CHECK(foreground_changed == 0);
    CHECK(horizon_wrong == 0);
    CHECK(cloud_pixels > 1000 && cloud_below == 0);
    CHECK(inner_count > 1000 && distinct(inner, inner_count) > 100);
    CHECK(xrgb[100][430] == rgb(CAR) && xrgb[105][510] == rgb(SKY + 1));
    uint32_t ramp[30];
    for (int i = 0; i < 30; ++i) ramp[i] = xrgb[80][320 + i];
    CHECK(distinct(ramp, 30) >= 5);
    uint32_t full = xrgb[80][360];
    CHECK((xrgb[50][345] >> 16 & 255) < (xrgb[50][515] >> 16 & 255));

    sky.art_tint = (RRColor){128, 128, 128, 255};
    paint_frame(&sky);
    rr_sky_compose(&sky, palette, caches, &frame[0][sky.x], FW, &xrgb[0][sky.x], FW, scratch);
    uint32_t dim = xrgb[80][360];
    CHECK((dim >> 8 & 255) + 60 < (full >> 8 & 255));

    sky.art_tint = (RRColor){255, 255, 255, 255};
    cloud.flip = true;
    paint_frame(&sky);
    rr_sky_compose(&sky, palette, caches, &frame[0][sky.x], FW, &xrgb[0][sky.x], FW, scratch);
    CHECK((xrgb[50][345] >> 16 & 255) > (xrgb[50][515] >> 16 & 255));
}

enum { WALL = 120 };

static const int specks[][2] = {{60, 620}, {61, 620}, {75, 655}, {90, 690}, {110, 640}, {111, 641}};

static void paint_speckled_wall(void)
{
    for (int y = 40; y < HH; ++y)
        for (int x = 600; x < 700; ++x) frame[y][x] = WALL;
    for (unsigned i = 0; i < sizeof specks / sizeof *specks; ++i) frame[specks[i][0]][specks[i][1]] = SKY;
    for (int x = 200; x < 260; ++x)
        for (int y = 30; y < 35; ++y) frame[y][x] = CAR;
    for (int y = 20; y < 50; ++y)
        for (int x = 720; x < 780; ++x)
            if (y < 22 || y >= 48 || x < 722 || x >= 778) frame[y][x] = CAR;
    for (int y = 0; y < FH; ++y)
        for (int x = 0; x < FW; ++x) xrgb[y][x] = rgb(frame[y][x]);
}

static void test_speckles(void)
{
    RRRaceSky sky = sky_for(37, 856);
    paint_frame(&sky);
    paint_speckled_wall();
    uint32_t width = sky.width;
    for (unsigned i = 0; i < sizeof specks / sizeof *specks; ++i)
        CHECK(frame[specks[i][0]][specks[i][1]] == written[specks[i][0]][specks[i][1] - sky.x]);
    rr_sky_foreground(&frame[0][sky.x], FW, &xrgb[0][sky.x], FW, &written[0][0], FW, sky.width, sky.rows, front);
    int speck_sky = 0;
    for (unsigned i = 0; i < sizeof specks / sizeof *specks; ++i)
        speck_sky += front[(size_t)specks[i][0] * width + specks[i][1] - sky.x] != (0xff000000u | rgb(SKY));
    CHECK(speck_sky == 0);
    CHECK(front[60 * width + 599 - sky.x] == 0 && front[60 * width + 700 - sky.x] == 0);
    CHECK(front[39 * width + 650 - sky.x] == 0 && front[40 * width + 650 - sky.x] == (0xff000000u | rgb(WALL)));
    CHECK(front[40 * width + 230 - sky.x] == 0 && front[35 * width + 200 - sky.x] == 0);
    CHECK(front[(HH - 1) * width + 650 - sky.x] == (0xff000000u | rgb(WALL)));
    CHECK(front[35 * width + 750 - sky.x] == (0xff000000u | rgb(SKY)));
    CHECK(front[(HH - 1) * width + 10] == 0);

    make_art();
    RRRaceSkyArt art = {AW, AH, art_pixels};
    CHECK(rr_sky_art_pixels(&art, false, padded[0]) && rr_sky_art_pixels(&art, true, padded[1]));
    const uint32_t *caches[2] = {padded[0], padded[1]};
    RRRaceSkyCloud cloud = {560.0f, 30.0f, 256.0f, 128.0f, 0, false};
    sky.art = &art;
    sky.art_count = 1;
    sky.clouds = &cloud;
    sky.cloud_count = 1;
    sky.gradient = test_gradient(120);
    CHECK(rr_sky_valid(&sky, FW, FH));
    paint_frame(&sky);
    paint_speckled_wall();
    rr_sky_compose(&sky, palette, caches, &frame[0][sky.x], FW, &xrgb[0][sky.x], FW, scratch);
    int changed = 0;
    for (unsigned i = 0; i < sizeof specks / sizeof *specks; ++i)
        changed += (xrgb[specks[i][0]][specks[i][1]] & 0xffffff) != rgb(SKY);
    CHECK(changed == 0);
    CHECK((xrgb[60][590] & 0xffffff) != rgb(SKY) && (xrgb[110][705] & 0xffffff) != rgb(SKY));
    RRColor shade = rr_sky_gradient_color(&sky.gradient, palette[SKY], 40);
    CHECK((xrgb[40][230] & 0xffffff) == ((uint32_t)shade.red << 16 | (uint32_t)shade.green << 8 | shade.blue));
    CHECK((xrgb[35][750] & 0xffffff) == rgb(SKY) && (xrgb[100][650] & 0xffffff) == rgb(WALL));
}

enum { TUNNEL = 140, PORTAL_LEFT = 300, PORTAL_RIGHT = 700, MOUTH_TOP = 100, MOUTH_LEFT = 400, MOUTH_RIGHT = 560 };

static uint32_t twin[FH][FW];

static uint32_t tagged_pixel(uint8_t index, int tag)
{
    return rgb(index) | (uint32_t)tag << 24;
}

/*
 * Riding out of a tunnel: the portal covers the band from PORTAL_LEFT to PORTAL_RIGHT, and the road
 * ahead shows sky through its mouth, which the portal closes off from the top of the band. Every
 * pixel the sky pass wrote and nothing covered is tagged sky, a few are tagged cloud, and a rider
 * whose colors happen to be the sky's indices sits in the open sky beside the portal.
 */
static void paint_tunnel(const RRRaceSky *sky)
{
    paint_frame(sky);
    for (int y = 0; y < FH; ++y)
        for (int x = 0; x < FW; ++x) twin[y][x] = tagged_pixel(frame[y][x], RR_TWIN_TAG_ROAD);
    for (uint32_t y = 0; y < sky->rows; ++y)
        for (uint32_t x = 0; x < sky->width; ++x) {
            uint32_t fx = (uint32_t)sky->x + x;
            bool portal = fx >= PORTAL_LEFT && fx < PORTAL_RIGHT;
            bool mouth = portal && y >= MOUTH_TOP && fx >= MOUTH_LEFT && fx < MOUTH_RIGHT;
            if (frame[y][fx] != written[y][x]) {
                twin[y][fx] = tagged_pixel(frame[y][fx], RR_TWIN_TAG_SPRITE);
            } else if (portal && !mouth) {
                frame[y][fx] = TUNNEL;
                twin[y][fx] = tagged_pixel(TUNNEL, RR_TWIN_TAG_SCENERY);
            } else {
                twin[y][fx] = tagged_pixel(frame[y][fx], RR_TWIN_TAG_SKY);
            }
        }
    for (int y = MOUTH_TOP; y < MOUTH_TOP + 4; ++y) twin[y][MOUTH_LEFT + 70] = tagged_pixel(frame[y][MOUTH_LEFT + 70], RR_TWIN_TAG_CLOUD);
    for (int y = 60; y < 70; ++y)
        for (int x = 200; x < 210; ++x) twin[y][x] = tagged_pixel(frame[y][x], RR_TWIN_TAG_RIDER);
    for (int y = 0; y < FH; ++y)
        for (int x = 0; x < FW; ++x) xrgb[y][x] = rgb(frame[y][x]);
}

static void test_tag_mask(void)
{
    CHECK(rr_sky_tagged(0x93afffu | (uint32_t)RR_TWIN_TAG_SKY << 24));
    CHECK(rr_sky_tagged((uint32_t)RR_TWIN_TAG_CLOUD << 24));
    for (int tag = 0; tag < RR_TWIN_TAG_COUNT; ++tag)
        if (tag != RR_TWIN_TAG_SKY && tag != RR_TWIN_TAG_CLOUD) CHECK(!rr_sky_tagged((uint32_t)tag << 24 | 0x93afffu));

    RRRaceSky sky = sky_for(37, 856);
    paint_tunnel(&sky);
    uint32_t open = rr_sky_foreground_twin(&twin[0][sky.x], FW, &xrgb[0][sky.x], FW, sky.width, sky.rows, front);
    uint32_t tagged = 0, wrong = 0;
    for (uint32_t y = 0; y < sky.rows; ++y)
        for (uint32_t x = 0; x < sky.width; ++x) {
            bool is_sky = rr_sky_tagged(twin[y][sky.x + x]);
            uint32_t o = front[y * sky.width + x];
            tagged += is_sky;
            wrong += is_sky ? o != 0 : o != (0xff000000u | xrgb[y][sky.x + x]);
        }
    CHECK(open == tagged && wrong == 0 && open > 100000);
    size_t mouth = (size_t)(MOUTH_TOP + 5) * sky.width + MOUTH_LEFT + 140 - sky.x, rider = 65 * sky.width + 205 - sky.x;
    CHECK(front[mouth] == 0);
    CHECK(front[rider] == (0xff000000u | xrgb[65][205]));

    rr_sky_foreground(&frame[0][sky.x], FW, &xrgb[0][sky.x], FW, &written[0][0], FW, sky.width, sky.rows, front);
    CHECK(front[mouth] != 0);
    CHECK(front[rider] == 0);
}

static void test_tag_compose(void)
{
    make_art();
    RRRaceSkyArt art = {AW, AH, art_pixels};
    CHECK(rr_sky_art_pixels(&art, false, padded[0]) && rr_sky_art_pixels(&art, true, padded[1]));
    const uint32_t *caches[2] = {padded[0], padded[1]};
    RRRaceSkyCloud cloud = {MOUTH_LEFT - 20.0f, MOUTH_TOP + 20.0f, 256.0f, 128.0f, 0, false};
    RRRaceSky sky = sky_for(-211, 856);
    sky.art = &art;
    sky.art_count = 1;
    sky.clouds = &cloud;
    sky.cloud_count = 1;
    sky.gradient = test_gradient(120);
    for (int x = 0; x < HW; ++x) open_rows[x] = 240;
    paint_tunnel(&sky);
    static uint32_t before[FH][FW], index_rule[FH][FW];
    memcpy(before, xrgb, sizeof xrgb);
    uint32_t open = rr_sky_compose_twin(&sky, palette, caches, &twin[0][sky.x], FW, &xrgb[0][sky.x], FW, scratch, NULL);
    uint32_t tagged = 0, mouth = 0;
    int outside = 0, horizon_wrong = 0, clouded = 0;
    for (uint32_t y = 0; y < sky.rows; ++y)
        for (uint32_t x = 0; x < sky.width; ++x) {
            uint32_t fx = sky.x + x, column = rr_sky_horizon_column(sky.pan, HW, x);
            bool under_cloud = fx >= 370 && fx < 650 && y >= 110 && y < 240;
            if (!rr_sky_tagged(twin[y][fx])) {
                outside += xrgb[y][fx] != before[y][fx];
                continue;
            }
            ++tagged;
            mouth += fx >= MOUTH_LEFT && fx < MOUTH_RIGHT && y >= MOUTH_TOP;
            uint8_t h = horizon[y][column];
            RRColor shade = rr_sky_gradient_color(&sky.gradient, palette[SKY], y);
            uint32_t base = h == SKY ? (uint32_t)shade.red << 16 | (uint32_t)shade.green << 8 | shade.blue : rgb(h);
            if (under_cloud) clouded += xrgb[y][fx] != base;
            else horizon_wrong += xrgb[y][fx] != base;
        }
    CHECK(open == tagged && outside == 0 && horizon_wrong == 0);
    CHECK(mouth > 10000 && clouded > 500);
    CHECK(xrgb[65][205] == before[65][205]);
    CHECK(xrgb[MOUTH_TOP + 5][MOUTH_LEFT + 140] != before[MOUTH_TOP + 5][MOUTH_LEFT + 140]);

    memcpy(index_rule, before, sizeof before);
    rr_sky_compose(&sky, palette, caches, &frame[0][sky.x], FW, &index_rule[0][sky.x], FW, scratch);
    CHECK(index_rule[MOUTH_TOP + 5][MOUTH_LEFT + 140] == before[MOUTH_TOP + 5][MOUTH_LEFT + 140]);
    CHECK(index_rule[65][205] != before[65][205]);

    RRTwinCheck check;
    memset(&check, 0, sizeof check);
    static uint32_t check_scratch[HH * FW];
    rr_sky_check_tags(&sky, &frame[0][sky.x], FW, &twin[0][sky.x], FW, &before[0][sky.x], FW, &xrgb[0][sky.x], FW,
                      check_scratch, &check);
    CHECK(check.sky_frames == 1 && check.sky_pixels == tagged && check.sky_outside == 0);
    CHECK(check.sky_gained == mouth && check.sky_lost == 100);
    xrgb[65][205] ^= 1;
    memset(&check, 0, sizeof check);
    rr_sky_check_tags(&sky, NULL, 0, &twin[0][sky.x], FW, &before[0][sky.x], FW, &xrgb[0][sky.x], FW, NULL, &check);
    CHECK(check.sky_outside == 1 && check.sky_gained == 0 && check.sky_lost == 0 && check.sky_pixels == tagged);
    make_horizon();
}

static uint64_t fnv(const uint32_t *pixels, size_t count)
{
    uint64_t h = 14695981039346656037ull;
    for (size_t i = 0; i < count; ++i) h = (h ^ pixels[i]) * 1099511628211ull;
    return h;
}

/*
 * A frame shown from the 8-bit picture keeps the palette-index rule byte for byte: this scene composes
 * to the pixels the sky layer gave before the twin learned to pick the sky by its tag.
 */
/*
 * Crisp shows each cloud pixel as exactly one art pixel, the one under its center, with no blended
 * edge; smooth blends neighbors. The two differ only inside the cloud's rectangle.
 */
static void test_crisp_clouds(void)
{
    make_art();
    RRRaceSkyArt art = {AW, AH, art_pixels};
    CHECK(rr_sky_art_pixels(&art, false, padded[0]) && rr_sky_art_pixels(&art, true, padded[1]));
    const uint32_t *caches[2] = {padded[0], padded[1]};
    RRRaceSkyCloud cloud = {MOUTH_LEFT - 20.25f, MOUTH_TOP + 20.5f, 256.0f * 1.37f, 128.0f * 1.37f, 0, false};
    RRRaceSky sky = sky_for(-211, 856);
    sky.art = &art;
    sky.art_count = 1;
    sky.clouds = &cloud;
    sky.cloud_count = 1;
    for (int x = 0; x < HW; ++x) open_rows[x] = 300;
    static uint32_t smooth[FH][FW], crisp[FH][FW], before[FH][FW];
    RRTwinCheck soft, sharp;
    memset(&soft, 0, sizeof soft);
    memset(&sharp, 0, sizeof sharp);
    paint_tunnel(&sky);
    memcpy(before, xrgb, sizeof xrgb);
    rr_sky_compose_twin(&sky, palette, caches, &twin[0][sky.x], FW, &xrgb[0][sky.x], FW, scratch, &soft);
    memcpy(smooth, xrgb, sizeof xrgb);
    sky.crisp = true;
    memcpy(xrgb, before, sizeof xrgb);
    rr_sky_compose_twin(&sky, palette, caches, &twin[0][sky.x], FW, &xrgb[0][sky.x], FW, scratch, &sharp);
    memcpy(crisp, xrgb, sizeof xrgb);
    CHECK(soft.cloud_pixels == 0 && sharp.cloud_pixels > 10000 && sharp.cloud_blended == 0);

    RRSkyRect r = rr_sky_cloud_rect(&cloud, &art, (RRSkyRect){-(float)sky.x, -(float)sky.y, 0, 0}, 1.0f, 1.0f);
    float kx = (AW + 2) / r.width, ky = (AH + 2) / r.height;
    int wrong = 0, outside = 0, differ = 0, clouded = 0;
    for (uint32_t y = 0; y < sky.rows; ++y)
        for (uint32_t x = 0; x < sky.width; ++x) {
            uint32_t fx = sky.x + x;
            bool inside = (float)x + 1.0f > r.x && (float)x < r.x + r.width && (float)y + 1.0f > r.y &&
                          (float)y < r.y + r.height;
            differ += smooth[y][fx] != crisp[y][fx];
            if (!inside) {
                outside += smooth[y][fx] != crisp[y][fx];
                continue;
            }
            if (!rr_sky_tagged(twin[y][fx])) continue;
            int u = (int)floorf(((float)x + 0.5f - r.x) * kx), v = (int)floorf(((float)y + 0.5f - r.y) * ky);
            uint32_t texel = u >= 0 && v >= 0 && u < AW + 2 && v < AH + 2 ? padded[0][v * (AW + 2) + u] : 0;
            uint32_t expected = texel >> 24 ? texel & 0xffffffu : before[y][fx];
            clouded += texel >> 24 != 0;
            if (texel >> 24) wrong += crisp[y][fx] != expected;
        }
    CHECK(clouded > 10000 && wrong == 0 && sharp.cloud_pixels == (uint64_t)clouded);
    CHECK(outside == 0 && differ > 1000);

    sky.crisp = false;
    memcpy(xrgb, before, sizeof xrgb);
    rr_sky_compose_twin(&sky, palette, caches, &twin[0][sky.x], FW, &xrgb[0][sky.x], FW, scratch, NULL);
    CHECK(!memcmp(xrgb, smooth, sizeof xrgb));
    make_horizon();
}

static uint32_t reference_mix(const uint32_t c[4], uint32_t fx, uint32_t fy)
{
    uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        uint32_t top = (c[0] >> shift & 255) * (256 - fx) + (c[1] >> shift & 255) * fx;
        uint32_t bottom = (c[2] >> shift & 255) * (256 - fx) + (c[3] >> shift & 255) * fx;
        uint32_t v = (top * (256 - fy) + bottom * fy + 256 * 256 / 2) / (256 * 256);
        out |= (v > 255 ? 255 : v) << shift;
    }
    return out;
}

static uint32_t reference_texel(const uint32_t *art, int32_t x, int32_t y)
{
    return x < 0 || y < 0 || x >= AW + 2 || y >= AH + 2 ? 0 : art[y * (AW + 2) + x];
}

static uint32_t reference_blend(uint32_t dst, uint32_t src)
{
    uint32_t out = 0, keep = 255 - (src >> 24);
    for (int shift = 0; shift < 24; shift += 8) {
        uint32_t v = ((src >> shift & 255) * 255 + 127) / 255 + ((dst >> shift & 255) * keep + 127) / 255;
        out |= (v > 255 ? 255 : v) << shift;
    }
    return out;
}

/* Each cloud pixel sampled at its own position, with nothing cached per column or row. */
static void reference_clouds(const RRRaceSky *sky, const uint32_t *const *art, uint32_t *band)
{
    uint32_t w = sky->width, rows = sky->rows, deepest = 0;
    static uint32_t limit[FW];
    for (uint32_t x = 0; x < w; ++x) {
        limit[x] = sky->open[rr_sky_horizon_column(sky->pan, sky->horizon_width, x)];
        if (limit[x] > deepest) deepest = limit[x];
    }
    for (uint32_t i = 0; i < sky->cloud_count; ++i) {
        const RRRaceSkyCloud *cloud = &sky->clouds[i];
        const uint32_t *pixels = art[cloud->flip ? 1 : 0];
        RRSkyRect r = rr_sky_cloud_rect(cloud, &sky->art[0], (RRSkyRect){-(float)sky->x, -(float)sky->y, 0, 0}, 1, 1);
        float kx = (float)(AW + 2) / r.width, ky = (float)(AH + 2) / r.height;
        int32_t x0 = (int32_t)floorf(r.x), y0 = (int32_t)floorf(r.y);
        int32_t x1 = (int32_t)ceilf(r.x + r.width), y1 = (int32_t)ceilf(r.y + r.height);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > (int32_t)w) x1 = (int32_t)w;
        if (y1 > (int32_t)deepest) y1 = (int32_t)deepest;
        if (y1 > (int32_t)rows) y1 = (int32_t)rows;
        for (int32_t y = y0; y < y1; ++y)
            for (int32_t x = x0; x < x1; ++x) {
                if ((uint32_t)y >= limit[x]) continue;
                uint32_t c;
                if (sky->crisp) {
                    int32_t u = (int32_t)floorf(((float)x + 0.5f - r.x) * kx);
                    int32_t v = (int32_t)floorf(((float)y + 0.5f - r.y) * ky);
                    c = reference_texel(pixels, u, v);
                } else {
                    float u = ((float)x + 0.5f - r.x) * kx - 0.5f, v = ((float)y + 0.5f - r.y) * ky - 0.5f;
                    float fu = floorf(u), fv = floorf(v);
                    int32_t tx = (int32_t)fu, ty = (int32_t)fv;
                    uint32_t q[4] = {reference_texel(pixels, tx, ty), reference_texel(pixels, tx + 1, ty),
                                     reference_texel(pixels, tx, ty + 1), reference_texel(pixels, tx + 1, ty + 1)};
                    c = reference_mix(q, (uint32_t)((u - fu) * 256.0f), (uint32_t)((v - fv) * 256.0f));
                }
                if (c >> 24) band[(size_t)y * w + (uint32_t)x] = reference_blend(band[(size_t)y * w + (uint32_t)x], c);
            }
    }
}

static void test_cloud_sampling(void)
{
    static uint32_t expected[HH * FW];
    uint32_t seed = 12345, compared = 0, wrong = 0;
    for (int y = 0; y < AH; ++y)
        for (int x = 0; x < AW; ++x) {
            seed = seed * 1664525u + 1013904223u;
            uint32_t alpha = x > 4 && x < AW - 4 && y > 2 && y < AH - 2 ? 96 + (seed >> 25) : seed >> 31 ? 40 : 0;
            art_pixels[y * AW + x] = alpha << 24 | (seed & 0xffffff);
        }
    RRRaceSkyArt art = {AW, AH, art_pixels};
    CHECK(rr_sky_art_pixels(&art, false, padded[0]) && rr_sky_art_pixels(&art, true, padded[1]));
    const uint32_t *caches[2] = {padded[0], padded[1]};
    RRRaceSkyCloud clouds[6];
    for (int round = 0; round < 24; ++round) {
        RRRaceSky sky = sky_for(37 * round - 300, 856);
        for (int i = 0; i < 6; ++i) {
            seed = seed * 1664525u + 1013904223u;
            float scale = i == 0 ? 0.03f + (float)(seed >> 26) / 64.0f : 0.2f + (float)(seed >> 22) / 128.0f;
            seed = seed * 1664525u + 1013904223u;
            clouds[i] = (RRRaceSkyCloud){(float)(seed >> 22) - 120.25f, (float)(seed >> 25) - 40.5f + (float)i * 0.37f,
                                         AW * scale, AH * scale, 0, (seed & 1) != 0};
        }
        sky.art = &art;
        sky.art_count = 1;
        sky.clouds = clouds;
        sky.cloud_count = 6;
        sky.crisp = round & 1;
        for (int x = 0; x < HW; ++x) open_rows[x] = (uint16_t)(150 + (x * 13 + round * 7) % 160);
        for (uint32_t y = 0; y < sky.rows; ++y)
            for (uint32_t x = 0; x < sky.width; ++x) {
                twin[y][sky.x + x] = (uint32_t)RR_TWIN_TAG_SKY << 24;
                expected[y * sky.width + x] = rgb(horizon[y][rr_sky_horizon_column(sky.pan, HW, x)]);
            }
        rr_sky_compose_twin(&sky, palette, caches, &twin[0][sky.x], FW, &xrgb[0][sky.x], FW, scratch, NULL);
        reference_clouds(&sky, caches, expected);
        for (uint32_t y = 0; y < sky.rows; ++y)
            for (uint32_t x = 0; x < sky.width; ++x) {
                ++compared;
                wrong += (xrgb[y][sky.x + x] & 0xffffff) != (expected[y * sky.width + x] & 0xffffff);
            }
    }
    CHECK(compared == 24u * HH * 856 && wrong == 0);
}

static void test_index_rule_unchanged(void)
{
    make_art();
    RRRaceSkyArt art = {AW, AH, art_pixels};
    CHECK(rr_sky_art_pixels(&art, false, padded[0]) && rr_sky_art_pixels(&art, true, padded[1]));
    const uint32_t *caches[2] = {padded[0], padded[1]};
    RRRaceSkyCloud clouds[2] = {{MOUTH_LEFT - 20.0f, MOUTH_TOP + 20.0f, 256.0f, 128.0f, 0, false},
                                {150.5f, 12.25f, 200.0f, 90.0f, 0, true}};
    RRRaceSky sky = sky_for(-211, 856);
    sky.art = &art;
    sky.art_count = 1;
    sky.clouds = clouds;
    sky.cloud_count = 2;
    sky.gradient = test_gradient(120);
    paint_tunnel(&sky);
    paint_speckled_wall();
    uint32_t open = rr_sky_compose(&sky, palette, caches, &frame[0][sky.x], FW, &xrgb[0][sky.x], FW, scratch);
    CHECK(open == 143820u);
    CHECK(fnv(&xrgb[0][0], (size_t)FH * FW) == 0xb5f0bd15a60ffea2ull);
    open = rr_sky_foreground(&frame[0][sky.x], FW, &xrgb[0][sky.x], FW, &written[0][0], FW, sky.width, sky.rows, front);
    CHECK(open == 143820u && fnv(front, (size_t)sky.width * sky.rows) == 0x5c89beaa12730eb6ull);
}

static void test_clip(void)
{
    RRLayoutRect box = {0, 0, 1920, 960};
    RRSkyQuad q;
    CHECK(rr_sky_clip((RRSkyRect){10, 20, 300, 150}, (RRSkyRect){0, 0, 66, 34}, box, &q));
    CHECK(q.target.x == 10 && q.target.y == 20 && q.target.width == 300 && q.target.height == 150);
    CHECK(fabsf(q.source.width - 66) < 0.001f && fabsf(q.source.x) < 0.001f);
    CHECK(rr_sky_clip((RRSkyRect){-100, -50, 300, 150}, (RRSkyRect){0, 0, 66, 34}, box, &q));
    CHECK(q.target.x == 0 && q.target.y == 0 && q.target.width == 200 && q.target.height == 100);
    CHECK(fabsf(q.source.x - 22) < 0.01f && fabsf(q.source.width - 44) < 0.01f);
    CHECK(fabsf(q.source.y - 34.0f / 3) < 0.01f && fabsf(q.source.height - 34.0f * 2 / 3) < 0.01f);
    CHECK(rr_sky_clip((RRSkyRect){1800, 900, 300, 150}, (RRSkyRect){5, 0, 640, 320}, box, &q));
    CHECK(q.target.width == 120 && q.target.height == 60 && fabsf(q.source.x - 5) < 0.01f);
    CHECK(fabsf(q.source.width - 256) < 0.01f);
    CHECK(!rr_sky_clip((RRSkyRect){2000, 10, 300, 150}, (RRSkyRect){0, 0, 66, 34}, box, &q));
    CHECK(rr_sky_clip((RRSkyRect){10.4f, 20.6f, 300, 150}, (RRSkyRect){0, 0, 300, 150}, box, &q));
    CHECK(q.target.x == 10 && q.target.y == 21 && fabsf(q.source.y - 0.4f) < 0.01f && fabsf(q.source.x) < 0.001f);

    RRRaceSkyArt art = {64, 32, art_pixels};
    RRRaceSkyCloud cloud = {100, 50, 128, 64, 0, false};
    RRSkyRect r = rr_sky_cloud_rect(&cloud, &art, (RRSkyRect){10, 20, 0, 0}, 3, 3);
    CHECK(fabsf(r.x - (10 + 98 * 3)) < 0.01f && fabsf(r.width - 132 * 3) < 0.01f);
    CHECK(fabsf(r.y - (20 + 48 * 3)) < 0.01f && fabsf(r.height - 68 * 3) < 0.01f);
}

static void test_valid(void)
{
    RRRaceSky sky = sky_for(0, 856);
    CHECK(rr_sky_valid(&sky, FW, FH));
    CHECK(!rr_sky_valid(&sky, 900, FH));
    sky.rows = HH + 1;
    CHECK(!rr_sky_valid(&sky, FW, FH));
    sky = sky_for(0, 856);
    sky.cloud_count = 1;
    CHECK(!rr_sky_valid(&sky, FW, FH));
    sky.written = NULL;
    sky.cloud_count = 0;
    CHECK(!rr_sky_valid(&sky, FW, FH));
    sky.by_tag = true;
    CHECK(rr_sky_valid(&sky, FW, FH));
    sky.written_pitch = 0;
    CHECK(rr_sky_valid(&sky, FW, FH));
    sky.written = &written[0][0];
    CHECK(!rr_sky_valid(&sky, FW, FH));
    CHECK(!rr_sky_valid(NULL, FW, FH));
}

static void test_horizon_pixels(void)
{
    static uint32_t opaque[HW * 2 * HH], cutout[HW * 2 * HH];
    RRRaceSky sky = sky_for(0, 640);
    rr_sky_horizon_pixels(&sky, palette, 2, opaque, cutout);
    CHECK(opaque[0] == (0xff000000u | rgb(SKY)) && cutout[0] == 0);
    CHECK(opaque[HW + 5] == opaque[5] && cutout[(size_t)300 * HW * 2 + HW + 9] == opaque[(size_t)300 * HW * 2 + 9]);
    int mismatch = 0;
    for (int x = 0; x < HW; ++x)
        for (int y = 0; y < HH; ++y) {
            uint32_t c = cutout[(size_t)y * HW * 2 + x];
            mismatch += y < open_rows[x] ? c != 0 : c != (0xff000000u | rgb(horizon[y][x]));
        }
    CHECK(mismatch == 0);
    sky.open = NULL;
    rr_sky_horizon_pixels(&sky, palette, 2, opaque, cutout);
    CHECK(cutout[0] == opaque[0]);
}

static void test_slots(void)
{
    static uint8_t bits[FH][FW];
    int a, b, c;
    memset(bits, SKY, sizeof bits);
    rr95_sky_horizon(&horizon[0][0], HW, HH, NULL, 180);
    CHECK(rr95_sky_ready());
    RRSkyBand band = {&a, &bits[0][0], FW, 100, 0, 856, HH, 12, false};
    CHECK(rr95_sky_record(&band, NULL, 0, NULL, 0, 0));
    const RRRaceSky *sky = rr95_sky_presented(&a, (RRColor){1, 2, 3, 255});
    CHECK(sky && sky->x == 100 && sky->width == 856 && sky->pan == 12 && sky->art_tint.green == 2 && !sky->open);
    CHECK(sky && sky->written[5] == SKY && sky->horizon_width == HW);
    band.surface = &b;
    bits[0][100] = ROCK;
    CHECK(rr95_sky_record(&band, NULL, 0, NULL, 0, 0));
    CHECK(rr95_sky_presented(&a, (RRColor){255, 255, 255, 255}) != NULL);
    sky = rr95_sky_presented(&b, (RRColor){255, 255, 255, 255});
    CHECK(sky && sky->written[0] == ROCK);
    CHECK(rr95_sky_presented(&a, (RRColor){255, 255, 255, 255}) == NULL);
    CHECK(rr95_sky_presented(&c, (RRColor){255, 255, 255, 255}) == NULL);
    CHECK(rr95_sky_presented(&b, (RRColor){255, 255, 255, 255}) == NULL);

    RRRaceSkyArt art = {AW, AH, art_pixels};
    RRRaceSkyCloud clouds[2] = {{1, 2, 3, 4, 0, false}, {5, 6, 7, 8, 0, true}};
    short skyline[HW];
    for (int x = 0; x < HW; ++x) skyline[x] = (short)(x < 10 ? 250 : 100);
    rr95_sky_horizon(&horizon[0][0], HW, HH, skyline, 180);
    CHECK(rr95_sky_presented(&b, (RRColor){255, 255, 255, 255}) == NULL);
    band.surface = &c;
    CHECK(rr95_sky_record(&band, clouds, 2, &art, 1, 7));
    sky = rr95_sky_presented(&c, (RRColor){255, 255, 255, 255});
    CHECK(sky && sky->cloud_count == 2 && sky->clouds[1].flip && sky->art_generation == 7 && sky->open);
    CHECK(sky && sky->open[0] == 180 && sky->open[20] == 100 && sky->horizon_generation > 1);
    CHECK(rr95_sky_record(&band, clouds, 2, NULL, 0, 7));
    sky = rr95_sky_presented(&c, (RRColor){255, 255, 255, 255});
    CHECK(sky && sky->cloud_count == 0);
    band.by_tag = true;
    bits[0][100] = CAR;
    CHECK(rr95_sky_record(&band, clouds, 2, &art, 1, 7));
    sky = rr95_sky_presented(&c, (RRColor){255, 255, 255, 255});
    CHECK(sky && sky->by_tag && !sky->written && sky->cloud_count == 2 && sky->width == 856 && sky->pan == 12);
    CHECK(sky && rr_sky_valid(sky, FW, FH));
    band.by_tag = false;
    CHECK(rr95_sky_record(&band, clouds, 2, &art, 1, 7));
    sky = rr95_sky_presented(&c, (RRColor){255, 255, 255, 255});
    CHECK(sky && !sky->by_tag && sky->written && sky->written[0] == CAR);
    band.rows = HH + 1;
    CHECK(!rr95_sky_record(&band, NULL, 0, NULL, 0, 0));
    rr95_sky_reset();
    CHECK(rr95_sky_presented(&c, (RRColor){255, 255, 255, 255}) == NULL);
    rr95_sky_horizon(NULL, HW, HH, NULL, 180);
    CHECK(!rr95_sky_ready());
}

static int channel(RRColor c, int i)
{
    return i == 0 ? c.red : i == 1 ? c.green : c.blue;
}

static void test_gradient_math(void)
{
    RRColor live = palette[SKY];
    RRRaceSkyGradient g = test_gradient(96);
    for (uint32_t k = 0; k < RR_SKY_GRADIENT_STOPS; ++k) {
        RRColor c = rr_sky_gradient_color(&g, live, k * 12);
        CHECK(c.red == g.stops[k].red && c.green == g.stops[k].green && c.blue == g.stops[k].blue);
    }
    RRColor last = g.stops[RR_SKY_GRADIENT_STOPS - 1];
    for (uint32_t row = 96; row < 400; row += 37) {
        RRColor c = rr_sky_gradient_color(&g, live, row);
        CHECK(c.red == last.red && c.green == last.green && c.blue == last.blue);
    }
    int steps = 0, biggest = 0;
    RRColor previous = rr_sky_gradient_color(&g, live, 0);
    for (uint32_t row = 1; row <= 96; ++row) {
        RRColor c = rr_sky_gradient_color(&g, live, row);
        for (int i = 0; i < 3; ++i) {
            int d = channel(c, i) - channel(previous, i);
            CHECK(d >= 0);
            if (d > biggest) biggest = d;
            steps += d != 0;
        }
        previous = c;
    }
    CHECK(biggest <= 1 && steps > 150);
    RRColor half = {74, 88, 128, 255};
    RRColor faded = rr_sky_gradient_color(&g, half, 0);
    CHECK(abs(faded.red - 50) <= 1 && abs(faded.green - 82) <= 1 && abs(faded.blue - 100) <= 1);
    RRColor faded_last = rr_sky_gradient_color(&g, half, 200);
    CHECK(abs(faded_last.red - 98) <= 1 && abs(faded_last.green - 98) <= 1 && abs(faded_last.blue - 116) <= 1);
    RRColor black = rr_sky_gradient_color(&g, (RRColor){0, 0, 0, 255}, 0);
    CHECK(!black.red && !black.green && !black.blue);
    RRColor bright = rr_sky_gradient_color(&g, (RRColor){255, 255, 255, 255}, 0);
    CHECK(bright.red == 173 && bright.green == 239 && bright.blue == 200);
    RRColor clipped = rr_sky_gradient_color(&g, (RRColor){255, 255, 255, 255}, 96);
    CHECK(clipped.red == 255 && clipped.green == 255 && clipped.blue == 232);
    RRRaceSkyGradient flat = {0};
    RRColor same = rr_sky_gradient_color(&flat, live, 0);
    CHECK(same.red == live.red && same.blue == live.blue);
    CHECK(rr_sky_gradient_key(&flat) == 0 && rr_sky_gradient_key(&g) != 0);
    RRRaceSkyGradient other = g;
    other.stops[4].green++;
    CHECK(rr_sky_gradient_key(&other) != rr_sky_gradient_key(&g));
    other = g;
    other.rows++;
    CHECK(rr_sky_gradient_key(&other) != rr_sky_gradient_key(&g));
}

static bool same_color(RRColor a, RRColor b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue;
}

static void test_course_gradients(void)
{
    static const char *const paths[] = {"C:\\Road Rash\\IMAGES\\HORIZONS\\CITY.BOB", "x/Napa.bob", "PCH.BOB",
                                        "HORIZONS/penin.BOB", "a\\b/SIERRA.BOB"};
    static const uint32_t rows[] = {108, 77, 84, 85, 83};
    RRColor live = palette[SKY];
    RRColor haze = {196, 205, 222, 255};
    RRRaceSkyGradient city;
    CHECK(rr95_sky_gradient_for(paths[0], 0, &city));
    for (int i = 0; i < 5; ++i) {
        RRRaceSkyGradient g;
        CHECK(rr95_sky_gradient_for(paths[i], 0, &g));
        CHECK(g.index == SKY && g.reference.red == 147 && g.reference.green == 175 && g.reference.blue == 255);
        CHECK(g.rows > rows[i] && g.rows < rows[i] * 6 / 5);
        RRColor top = rr_sky_gradient_color(&g, live, 0);
        CHECK(top.red >= 120 && top.red <= 130 && top.green >= 170 && top.green <= 176 && top.blue >= 195 &&
              top.blue <= 200);
        CHECK(same_color(rr_sky_gradient_color(&g, live, g.rows), haze));
        CHECK(same_color(rr_sky_gradient_color(&g, live, 400), haze));
        RRColor skyline = rr_sky_gradient_color(&g, live, rows[i]);
        CHECK(skyline.red >= 184 && skyline.green >= 196 && skyline.blue >= 219);
        CHECK(skyline.red > live.red && skyline.green > live.green && skyline.blue < live.blue);
        RRColor previous = top;
        for (uint32_t row = 1; row <= g.rows; ++row) {
            RRColor c = rr_sky_gradient_color(&g, live, row);
            CHECK(c.red >= previous.red && c.green >= previous.green && c.blue >= previous.blue);
            previous = c;
        }
        bool shared = true;
        for (int k = 0; k < RR_SKY_GRADIENT_STOPS; ++k) shared &= same_color(g.stops[k], city.stops[k]);
        CHECK(shared == (i < 4));
        if (i == 4) CHECK(g.stops[0].red > city.stops[0].red && same_color(g.stops[8], city.stops[8]));
        RRRaceSkyGradient measured;
        CHECK(rr95_sky_gradient_for(paths[i], 100, &measured));
        CHECK(measured.rows > 100 && measured.rows < 120);
    }
    RRRaceSkyGradient g;
    CHECK(!rr95_sky_gradient_for("LCITYX.BOB", 0, &g) && g.rows == 88 && g.index == SKY);
    CHECK(!rr95_sky_gradient_for(NULL, 0, &g) && g.rows == 88);
    CHECK(!rr95_sky_gradient_for("CIT.BOB", 0, &g) && !rr95_sky_gradient_for("CITYY", 0, &g));
    CHECK(!rr95_sky_gradient_for("CITY.BOB", 0, NULL));
    CHECK(rr95_sky_gradient_for("CITY.BOB", 1024, &g) && g.rows == RR_SKY_MAX_ROWS);
    CHECK(rr95_sky_gradient_for("Images/Horizons/LCITY.BOB", 54, &g) && g.rows == 58 && same_color(g.stops[0], city.stops[0]));
    CHECK(rr95_sky_gradient_for("lsierra.bob", 42, &g) && g.stops[0].red == 128);
    CHECK(!rr95_sky_gradient_for("L.BOB", 42, &g) && !rr95_sky_gradient_for("LLCITY.BOB", 42, &g));
}

static void test_gradient_compose(void)
{
    RRRaceSky sky = sky_for(-211, 856);
    paint_frame(&sky);
    sky.gradient = test_gradient(100);
    static uint32_t before[FH][FW];
    memcpy(before, xrgb, sizeof xrgb);
    rr_sky_compose(&sky, palette, NULL, &frame[0][0] + sky.x, FW, &xrgb[0][sky.x], FW, scratch);
    int graded = 0, wrong = 0;
    for (uint32_t y = 0; y < sky.rows; ++y) {
        RRColor shade = rr_sky_gradient_color(&sky.gradient, palette[SKY], y);
        uint32_t want = (uint32_t)shade.red << 16 | (uint32_t)shade.green << 8 | shade.blue;
        for (uint32_t x = 0; x < sky.width; ++x) {
            uint8_t f = frame[y][sky.x + x];
            uint32_t got = xrgb[y][sky.x + x] & 0xffffff;
            if (f != written[y][x]) {
                wrong += got != (before[y][sky.x + x] & 0xffffff);
            } else if (f == SKY) {
                graded += y < 100;
                wrong += got != want;
            } else {
                wrong += got != rgb(f);
            }
        }
    }
    CHECK(wrong == 0 && graded > 10000);
    CHECK((xrgb[0][sky.x + 5] & 0xffffff) == 0x64a4c8u);
    CHECK(horizon[130][rr_sky_horizon_column(sky.pan, HW, 5)] == SKY && (xrgb[130][sky.x + 5] & 0xffffff) == 0xc4c4e8u);
    CHECK((xrgb[100][430] & 0xffffff) == rgb(CAR));
    sky.gradient.rows = RR_SKY_MAX_ROWS + 1;
    CHECK(!rr_sky_valid(&sky, FW, FH));
    sky.gradient.rows = 100;
    CHECK(rr_sky_valid(&sky, FW, FH));
    static uint32_t opaque[HH * HW * 2], cutout[HH * HW * 2];
    rr_sky_horizon_pixels(&sky, palette, 2, opaque, cutout);
    CHECK(opaque[0] == 0xff64a4c8u && opaque[HW] == opaque[0]);
    int mismatch = 0;
    for (int x = 0; x < HW; ++x)
        for (int y = 0; y < HH; ++y) {
            RRColor shade = rr_sky_gradient_color(&sky.gradient, palette[SKY], (uint32_t)y);
            uint32_t want = 0xff000000u | (horizon[y][x] == SKY ?
                (uint32_t)shade.red << 16 | (uint32_t)shade.green << 8 | shade.blue : rgb(horizon[y][x]));
            mismatch += opaque[(size_t)y * HW * 2 + x] != want;
            mismatch += y >= open_rows[x] && cutout[(size_t)y * HW * 2 + x] != want;
        }
    CHECK(mismatch == 0);
}

static void test_inset_band(void)
{
    enum { IW = HALF, IH = HH / 2, MATTE = 200, VX = 160, VY = 120, VW = 320 };
    static uint8_t small[IH][IW], canvas[FH][640], band[IH][VW];
    static uint32_t out[FH][640], work[(IH + 1) * VW];
    static uint16_t small_open[IW];
    for (int x = 0; x < IW; ++x) {
        small_open[x] = (uint16_t)(open_rows[2 * x] / 2);
        for (int y = 0; y < IH; ++y) small[y][x] = horizon[2 * y][2 * x];
    }
    memset(canvas, MATTE, sizeof canvas);
    for (int y = 0; y < FH; ++y)
        for (int x = 0; x < 640; ++x) out[y][x] = 0x00123456u;
    for (int y = 0; y < IH; ++y)
        for (int x = 0; x < VW; ++x) canvas[VY + y][VX + x] = band[y][x] = small[y][(x + 7) % IW];
    canvas[VY + 10][VX + 50] = CAR;
    RRRaceSky sky = {0};
    sky.x = VX;
    sky.y = VY;
    sky.width = VW;
    sky.rows = IH;
    sky.written = &band[0][0];
    sky.written_pitch = VW;
    sky.horizon = &small[0][0];
    sky.open = small_open;
    sky.horizon_width = IW;
    sky.horizon_height = IH;
    sky.horizon_generation = 1;
    sky.pan = -7;
    sky.art_tint = (RRColor){255, 255, 255, 255};
    sky.gradient = test_gradient(70);
    CHECK(rr_sky_valid(&sky, 640, FH));
    rr_sky_compose(&sky, palette, NULL, &canvas[VY][VX], 640, &out[VY][VX], 640, work);
    int outside = 0, graded = 0, wrong = 0;
    for (int y = 0; y < FH; ++y)
        for (int x = 0; x < 640; ++x) {
            bool inside = x >= VX && x < VX + VW && y >= VY && y < VY + IH;
            if (!inside) {
                outside += out[y][x] != 0x00123456u;
                continue;
            }
            uint8_t index = canvas[y][x];
            if (index != band[y - VY][x - VX]) {
                wrong += out[y][x] != 0x00123456u;
            } else if (index == SKY) {
                RRColor c = rr_sky_gradient_color(&sky.gradient, palette[SKY], (uint32_t)(y - VY));
                wrong += (out[y][x] & 0xffffff) != ((uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue);
                graded++;
            } else {
                wrong += (out[y][x] & 0xffffff) != rgb(index);
            }
        }
    CHECK(outside == 0 && wrong == 0 && graded > 10000);
    CHECK(out[VY + 10][VX + 50] == 0x00123456u);
    sky.rows = FH - VY + 1;
    CHECK(!rr_sky_valid(&sky, 640, FH));
}

enum { UNDRAWN = 0xffff };

static void inset_sky_blits(uint16_t *canvas, int origin, int width, int pan, int half, bool extension_from_view)
{
    int strip = half * 2, nx = pan, remaining = width;
    while (nx >= strip) nx -= strip;
    while (nx < 0) nx += strip;
    int first = 0, second = 1;
    if (nx >= half) {
        first = 1;
        second = 0;
        nx -= half;
    }
    if (nx) {
        for (int c = 0; c < nx; ++c) canvas[origin + c] = (uint16_t)(second * half + half - nx + c);
        remaining -= nx;
    }
    int right = half < remaining ? half : remaining;
    for (int c = 0; c < right; ++c) canvas[origin + nx + c] = (uint16_t)(first * half + c);
    remaining -= right;
    int x = (extension_from_view ? origin : 0) + nx + right, next = second, other = first;
    while (remaining > half) {
        for (int c = 0; c < half; ++c) canvas[x + c] = (uint16_t)(next * half + c);
        x += half;
        remaining -= half;
        int swap = next;
        next = other;
        other = swap;
    }
    right = half < remaining ? half : remaining;
    for (int c = 0; c < right; ++c) canvas[width - right + origin + c] = (uint16_t)(next * half + c);
}

static void test_widened_inset_sky(void)
{
    enum { CANVAS = 640, LOW_HALF = HALF / 2 };
    static uint16_t canvas[CANVAS];
    int checked = 0, wrong = 0, outside = 0, stale_before = 0;
    for (int width = 320; width <= CANVAS; width += 8) {
        int origin = (CANVAS - width) / 2;
        for (int pan = -800; pan <= 800; pan += 3) {
            for (int fixed = 1; fixed >= 0; --fixed) {
                for (int i = 0; i < CANVAS; ++i) canvas[i] = UNDRAWN;
                inset_sky_blits(canvas, origin, width, pan, LOW_HALF, fixed);
                int bad = 0;
                for (int c = 0; c < width; ++c)
                    bad += canvas[origin + c] != rr_sky_horizon_column(pan, LOW_HALF * 2, (uint32_t)c);
                if (!fixed) {
                    stale_before += bad > 0;
                    continue;
                }
                for (int i = 0; i < CANVAS; ++i) outside += (i < origin || i >= origin + width) && canvas[i] != UNDRAWN;
                wrong += bad;
                checked += width;
            }
        }
    }
    CHECK(checked > 1000000 && wrong == 0 && outside == 0);
    CHECK(stale_before > 0);
}

static void test_sky_style(void)
{
    const char *path = "full-color-sky-style.ini";
    remove(path);
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_sky_style_startup(store) && rr95_sky_style_choice() == RR_SKY_FLAT);
    RRSettingsKey *key = NULL;
    uint8_t bytes[4] = {9, 9, 9, 9};
    size_t size = sizeof bytes;
    RRSettingType type;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, false, &key) == RR_OK);
    CHECK(rr_settings_get(key, "RR95Sky", &type, bytes, &size) == RR_OK && type == RR_SETTING_UINT32 && !bytes[0]);
    rr_settings_close_key(key);
    CHECK(rr95_sky_style_available(RR_SKY_FLAT) && rr95_sky_style_available(RR_SKY_SATURN));
    CHECK(!rr95_sky_style_available(RR_SKY_STYLE_COUNT));
    CHECK(rr95_sky_style_select(RR_SKY_SATURN) && rr95_sky_style_choice() == RR_SKY_SATURN);
    CHECK(rr95_sky_style_startup(store) && rr95_sky_style_choice() == RR_SKY_SATURN);
    CHECK(!rr95_sky_style_select(RR_SKY_STYLE_COUNT) && rr95_sky_style_choice() == RR_SKY_SATURN);
    CHECK(!strcmp(rr95_sky_style_word(RR_SKY_FLAT), "flat") && !strcmp(rr95_sky_style_word(RR_SKY_SATURN), "saturn"));
    CHECK(!strcmp(rr95_sky_style_word(RR_SKY_STYLE_COUNT), ""));
    uint8_t bad[4] = {7, 0, 0, 0};
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, false, &key) == RR_OK);
    CHECK(rr_settings_set(key, "RR95Sky", RR_SETTING_UINT32, bad, sizeof bad) == RR_OK);
    rr_settings_close_key(key);
    CHECK(rr95_sky_style_startup(store) && rr95_sky_style_choice() == RR_SKY_FLAT);
    CHECK(rr95_sky_startup(store) && rr95_sky_enabled());
    CHECK(rr_feature_flag_save(store, "RR95FullColorSky", false));
    CHECK(rr95_sky_startup(store) && !rr95_sky_enabled());
    CHECK(!rr95_sky_style_available(RR_SKY_SATURN) && !rr95_sky_style_select(RR_SKY_SATURN));
    CHECK(rr95_sky_style_choice() == RR_SKY_FLAT && rr95_sky_style_select(RR_SKY_FLAT));
    CHECK(rr_feature_flag_save(store, "RR95FullColorSky", true));
    CHECK(rr95_sky_startup(store) && rr95_sky_enabled());
    CHECK(!rr95_sky_style_startup(NULL));
    CHECK(rr_settings_close(store) == RR_OK);
    remove(path);
}

static bool file_has(const char *path, const char *text)
{
    char buffer[8192] = {0};
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    size_t bytes = fread(buffer, 1, sizeof buffer - 1, file);
    fclose(file);
    buffer[bytes] = 0;
    return strstr(buffer, text) != NULL;
}

static void test_sky_filter(void)
{
    const char *path = "full-color-sky-filter.ini";
    remove(path);
    CHECK(!rr95_sky_filter_startup(NULL) && !rr95_sky_filter_select(RR_SKY_FILTER_CRISP));
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_sky_filter_startup(store) && rr95_sky_filter_choice() == RR_SKY_FILTER_SMOOTH);
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(file_has(path, "sky_filter = smooth"));

    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_sky_filter_startup(store));
    static uint8_t bits[FH][FW];
    int a;
    memset(bits, SKY, sizeof bits);
    rr95_sky_horizon(&horizon[0][0], HW, HH, NULL, 180);
    RRSkyBand band = {&a, &bits[0][0], FW, 100, 0, 856, HH, 12, false};
    CHECK(rr95_sky_record(&band, NULL, 0, NULL, 0, 0));
    const RRRaceSky *sky = rr95_sky_presented(&a, (RRColor){255, 255, 255, 255});
    CHECK(sky && !sky->crisp);
    CHECK(rr95_sky_filter_select(RR_SKY_FILTER_CRISP) && rr95_sky_filter_choice() == RR_SKY_FILTER_CRISP);
    CHECK(rr95_sky_record(&band, NULL, 0, NULL, 0, 0));
    sky = rr95_sky_presented(&a, (RRColor){255, 255, 255, 255});
    CHECK(sky && sky->crisp);
    CHECK(!rr95_sky_filter_select(RR_SKY_FILTER_COUNT) && rr95_sky_filter_choice() == RR_SKY_FILTER_CRISP);
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(file_has(path, "sky_filter = crisp"));

    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_sky_filter_startup(store) && rr95_sky_filter_choice() == RR_SKY_FILTER_CRISP);
    RRSettingsKey *key = NULL;
    uint8_t bad[4] = {7, 0, 0, 0};
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, false, &key) == RR_OK);
    CHECK(rr_settings_set(key, "RR95SkyFilter", RR_SETTING_UINT32, bad, sizeof bad) == RR_OK);
    rr_settings_close_key(key);
    CHECK(rr95_sky_filter_startup(store) && rr95_sky_filter_choice() == RR_SKY_FILTER_SMOOTH);
    CHECK(rr95_sky_filter_select(RR_SKY_FILTER_SMOOTH));
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(!strcmp(rr95_sky_filter_word(RR_SKY_FILTER_SMOOTH), "smooth"));
    CHECK(!strcmp(rr95_sky_filter_word(RR_SKY_FILTER_CRISP), "crisp"));
    CHECK(!strcmp(rr95_sky_filter_word(RR_SKY_FILTER_COUNT), ""));
    rr95_sky_reset();
    remove(path);
}

static void test_gradient_depth(void)
{
    static uint8_t spike[40][20];
    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < 20; ++x) spike[y][x] = y < (x < 2 ? 5 : 25) ? SKY : ROCK;
    CHECK(rr95_sky_gradient_depth(&spike[0][0], 20, 40, SKY) == 25);
    spike[30][10] = SKY;
    CHECK(rr95_sky_gradient_depth(&spike[0][0], 20, 40, SKY) == 25);
    make_horizon();
    uint32_t depth = rr95_sky_gradient_depth(&horizon[0][0], HW, HH, SKY);
    uint32_t below = 0;
    for (int x = 0; x < HW; ++x) below += 120 + (x * 37 % 40) < (int)depth;
    CHECK(depth >= 120 && depth < 160 && below <= HW / 10);
    CHECK(rr95_sky_gradient_depth(NULL, HW, HH, SKY) == 0 && rr95_sky_gradient_depth(&horizon[0][0], 0, HH, SKY) == 0);
}

static void test_slot_gradient(void)
{
    static uint8_t bits[FH][FW];
    int a;
    memset(bits, SKY, sizeof bits);
    rr95_sky_horizon(&horizon[0][0], HW, HH, NULL, 180);
    RRRaceSkyGradient g;
    rr95_sky_gradient_for("SIERRA.BOB", 0, &g);
    rr95_sky_set_gradient(&g);
    RRSkyBand band = {&a, &bits[0][0], FW, 100, 0, 856, HH, 12, false};
    CHECK(rr95_sky_record(&band, NULL, 0, NULL, 0, 0));
    const RRRaceSky *sky = rr95_sky_presented(&a, (RRColor){255, 255, 255, 255});
    CHECK(sky && sky->gradient.rows == g.rows && sky->gradient.stops[0].red == 128);
    rr95_sky_set_gradient(NULL);
    CHECK(rr95_sky_current_gradient()->rows == 0);
    CHECK(rr95_sky_record(&band, NULL, 0, NULL, 0, 0));
    sky = rr95_sky_presented(&a, (RRColor){255, 255, 255, 255});
    CHECK(sky && sky->gradient.rows == 0);
    rr95_sky_reset();
}

int main(void)
{
    make_palette();
    make_horizon();
    test_pan();
    test_foreground();
    test_compose();
    test_speckles();
    test_tag_mask();
    test_tag_compose();
    test_crisp_clouds();
    test_cloud_sampling();
    test_index_rule_unchanged();
    test_clip();
    test_valid();
    test_horizon_pixels();
    test_slots();
    test_gradient_math();
    test_course_gradients();
    test_gradient_depth();
    test_gradient_compose();
    test_inset_band();
    test_widened_inset_sky();
    test_sky_style();
    test_sky_filter();
    test_slot_gradient();
    puts("Full-color sky: pan alignment, sky and foreground pixels, cloud composite, the sky picked by the twin's tag, "
         "crisp and smooth clouds, the unchanged palette-index rule, clipping, frame slots, sky gradients and the sky "
         "and sky filter settings checked.");
    return failures ? 1 : 0;
}
