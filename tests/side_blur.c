#include "../src/renderer/side_blur.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

enum { SW = 640, SH = 480, FW = 800, FH = 450 };

static uint32_t source[SW * SH];
static uint32_t fill[FW * FH];
static RRSideBlur blur;

static int channel(uint32_t v, int k) { return (int)(v >> (16 - 8 * k)) & 0xff; }

static RRSideBlurRect picture(void)
{
    RRSideBlurRect r = {100, 0, 600, 450};
    return r;
}

static bool in_picture(uint32_t x, uint32_t y)
{
    RRSideBlurRect r = picture();
    return (float)x >= r.x && (float)x < r.x + r.width && (float)y >= r.y && (float)y < r.y + r.height;
}

static void paint(uint32_t (*color)(uint32_t x, uint32_t y))
{
    for (uint32_t y = 0; y < SH; ++y)
        for (uint32_t x = 0; x < SW; ++x) source[y * SW + x] = color(x, y);
}

static uint32_t gray(uint32_t x, uint32_t y) { (void)x; (void)y; return 0x808080; }
static uint32_t halves(uint32_t x, uint32_t y) { (void)y; return x < SW / 2 ? 0xff0000 : 0x0000ff; }
static uint32_t checker(uint32_t x, uint32_t y) { return ((x / 4 + y / 4) & 1) ? 0xffffff : 0x000000; }
static uint32_t blocks(uint32_t x, uint32_t y) { return ((x / 80 + y / 60) & 1) ? 0xe0c020 : 0x102040; }
static uint32_t dark(uint32_t x, uint32_t y) { (void)x; return (uint32_t)(y * 24 / SH) * 0x010101; }

static void render(void)
{
    for (size_t i = 0; i < (size_t)FW * FH; ++i) fill[i] = 0x12345678;
    rr_side_blur_build(&blur, source, SW, SW, SH);
    rr_side_blur_render(&blur, fill, FW, FH, picture());
}

static int max_step(void)
{
    int worst = 0;
    for (uint32_t y = 0; y < FH; ++y) {
        for (uint32_t x = 0; x < FW; ++x) {
            if (in_picture(x, y)) continue;
            uint32_t v = fill[y * FW + x];
            for (int k = 0; k < 3; ++k) {
                if (x + 1 < FW && !in_picture(x + 1, y)) {
                    int d = abs(channel(v, k) - channel(fill[y * FW + x + 1], k));
                    if (d > worst) worst = d;
                }
                if (y + 1 < FH) {
                    int d = abs(channel(v, k) - channel(fill[(y + 1) * FW + x], k));
                    if (d > worst) worst = d;
                }
            }
        }
    }
    return worst;
}

static void test_sides_only(void)
{
    paint(gray);
    render();
    bool outside_set = true, inside_kept = true;
    for (uint32_t y = 0; y < FH; ++y) {
        for (uint32_t x = 0; x < FW; ++x) {
            uint32_t v = fill[y * FW + x];
            if (!in_picture(x, y) && (v >> 24) != 0xff) outside_set = false;
            if (x >= 104 && x < 696 && v != 0x12345678) inside_kept = false;
        }
    }
    CHECK(outside_set);
    CHECK(inside_kept);
}

static void test_shading(void)
{
    paint(gray);
    render();
    int seam = channel(fill[200 * FW + 99], 0), outer = channel(fill[200 * FW + 0], 0);
    CHECK(seam < 128 && seam >= 110);
    CHECK(outer < seam && outer >= 80);
    CHECK(channel(fill[200 * FW + 99], 0) == channel(fill[200 * FW + 99], 1));
    CHECK(abs(channel(fill[200 * FW + 99], 0) - channel(fill[200 * FW + 700], 0)) <= 1);
}

static void test_seam_matches_edge(void)
{
    paint(halves);
    render();
    uint32_t left = fill[225 * FW + 99], right = fill[225 * FW + 700];
    CHECK(channel(left, 0) > 3 * channel(left, 2));
    CHECK(channel(right, 2) > 3 * channel(right, 0));
}

static void test_smooth(void)
{
    paint(checker);
    render();
    CHECK(max_step() <= 2);
    int lo = 255, hi = 0;
    for (uint32_t y = 0; y < FH; ++y) {
        int v = channel(fill[y * FW + 50], 1);
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }
    CHECK(hi - lo <= 2);
    paint(blocks);
    render();
    CHECK(max_step() <= 8);
}

static void test_dither(void)
{
    paint(dark);
    render();
    int levels[256] = {0};
    for (uint32_t x = 0; x < 40; ++x) ++levels[channel(fill[225 * FW + x], 0)];
    int distinct = 0;
    for (int i = 0; i < 256; ++i) distinct += levels[i] != 0;
    CHECK(distinct >= 2);
    CHECK(max_step() <= 2);
}

static void test_change_detection(void)
{
    paint(gray);
    rr_side_blur_build(&blur, source, SW, SW, SH);
    CHECK(!rr_side_blur_build(&blur, source, SW, SW, SH));
    for (uint32_t y = 240; y < 248; ++y)
        for (uint32_t x = 320; x < 328; ++x) source[y * SW + x] = 0xffffff;
    CHECK(rr_side_blur_build(&blur, source, SW, SW, SH));
    paint(halves);
    CHECK(rr_side_blur_build(&blur, source, SW, SW, SH));
    CHECK(blur.width == 80 && blur.height == 60);
    CHECK(rr_side_blur_build(&blur, source, SW, 320, 192));
    CHECK(blur.width == 100 && blur.height == 60);
}

static void test_tall_window(void)
{
    paint(gray);
    rr_side_blur_build(&blur, source, SW, SW, SH);
    static uint32_t tall[300 * 500];
    RRSideBlurRect r = {0, 137.5f, 300, 225};
    rr_side_blur_render(&blur, tall, 300, 500, r);
    CHECK((tall[0] >> 24) == 0xff && (tall[499 * 300 + 299] >> 24) == 0xff);
    CHECK(channel(tall[136 * 300 + 150], 0) > channel(tall[0 * 300 + 150], 0));
}

static void test_divisor(void)
{
    CHECK(rr_side_blur_fill_divisor(640, 480) == 1);
    CHECK(rr_side_blur_fill_divisor(1280, 720) == 2);
    CHECK(rr_side_blur_fill_divisor(1600, 900) == 2);
    CHECK(rr_side_blur_fill_divisor(2560, 1080) == 4);
    CHECK(rr_side_blur_fill_divisor(3840, 2160) == 5);
    CHECK(rr_side_blur_fill_divisor(5120, 1440) == 7);
}

int main(void)
{
    test_sides_only();
    test_shading();
    test_seam_matches_edge();
    test_smooth();
    test_dither();
    test_change_detection();
    test_tall_window();
    test_divisor();
    if (failures) fprintf(stderr, "%d side blur checks failed\n", failures);
    return failures ? 1 : 0;
}
