#include "../src/renderer/full_color_picture.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static bool origin_is(uint32_t w, uint32_t h, uint32_t x, uint32_t y)
{
    uint32_t px = 99, py = 99;
    return rr_full_color_origin(w, h, &px, &py) && px == x && py == y;
}

static void test_origin(void)
{
    CHECK(origin_is(640, 480, 0, 0));
    CHECK(origin_is(243, 480, 0, 0));
    CHECK(origin_is(397, 480, 243, 0));
    CHECK(origin_is(258, 250, 146, 230));
    CHECK(origin_is(243, 250, 0, 230));
    CHECK(origin_is(640, 250, 0, 230));
    CHECK(origin_is(48, 32, 146, 230));
    uint32_t x, y;
    CHECK(!rr_full_color_origin(640, 481, &x, &y));
    CHECK(!rr_full_color_origin(397, 481, &x, &y));
    CHECK(!rr_full_color_origin(500, 250, &x, &y));
    CHECK(!rr_full_color_origin(258, 251, &x, &y));
    CHECK(!rr_full_color_origin(0, 480, &x, &y));
    CHECK(!rr_full_color_origin(640, 480, NULL, &y));
}

static int cr_r[256], cb_b[256];
static int32_t cr_g[256], cb_g[256];

static void ijg_tables(void)
{
    for (int i = 0, x = -128; i < 256; ++i, ++x) {
        cr_r[i] = (int)((91881 * x + 32768) >> 16);
        cb_b[i] = (int)((116130 * x + 32768) >> 16);
        cr_g[i] = -46802 * x;
        cb_g[i] = -22554 * x + 32768;
    }
}

static uint32_t limit(int v)
{
    return v < 0 ? 0 : v > 255 ? 255 : (uint32_t)v;
}

static void test_ycc(void)
{
    ijg_tables();
    uint8_t row[256 * 3];
    uint32_t out[256];
    uint32_t mismatches = 0;
    for (int cb = 0; cb < 256; ++cb) {
        for (int cr = 0; cr < 256; ++cr) {
            for (int y = 0; y < 256; ++y) {
                row[3 * y] = (uint8_t)y;
                row[3 * y + 1] = (uint8_t)cb;
                row[3 * y + 2] = (uint8_t)cr;
            }
            rr_full_color_ycc_row(row, 256, out);
            for (int y = 0; y < 256; ++y) {
                uint32_t want = limit(y + cr_r[cr]) << 16 | limit(y + (int)((cb_g[cb] + cr_g[cr]) >> 16)) << 8 |
                                limit(y + cb_b[cb]);
                mismatches += out[y] != want;
            }
        }
    }
    CHECK(mismatches == 0);
    const uint8_t gray[] = {101, 128, 128};
    rr_full_color_ycc_row(gray, 1, out);
    CHECK(out[0] == 0x656565);
}

static void test_reconcile(void)
{
    uint32_t picture[4] = {0x102030, 0x102030, 0x103040, 0xff000000u | 0x102030};
    uint16_t rgb565[4] = {(uint16_t)(2 << 11 | 8 << 5 | 6), (uint16_t)(31 << 11 | 8 << 5 | 6), 0,
                          (uint16_t)(2 << 11 | 9 << 5 | 6)};
    uint32_t largest = 99;
    uint32_t replaced = rr_full_color_reconcile(picture, 2, 2, RR_PIXEL_RGB565, (const uint8_t *)rgb565, 4,
                                                RR_PICTURE_TOLERANCE, &largest);
    CHECK(replaced == 2);
    CHECK(picture[0] == 0x102030);
    CHECK(picture[1] == 0xff2031);
    CHECK(picture[2] == 0);
    CHECK(picture[3] == (0xff000000u | 0x102030));
    CHECK(largest == 4);
    uint32_t edge[2] = {0x000000, 0x000000};
    uint16_t near[2] = {(uint16_t)(6 << 10), (uint16_t)(7 << 10)};
    replaced = rr_full_color_reconcile(edge, 2, 1, RR_PIXEL_RGB555, (const uint8_t *)near, 4, 49, &largest);
    CHECK(replaced == 1);
    CHECK(edge[0] == 0 && edge[1] == 0x390000);
    CHECK(largest == 49);
    uint16_t padded[2][4] = {{0x0000, 0xffff, 0x1234, 0x1234}, {0xffff, 0x0000, 0x1234, 0x1234}};
    uint32_t mixed[4] = {0, 0xffffff, 0xffffff, 0};
    CHECK(rr_full_color_reconcile(mixed, 2, 2, RR_PIXEL_RGB565, (const uint8_t *)padded, 8, 0, &largest) == 0);
    CHECK(largest == 0);
    CHECK(rr_full_color_reconcile(mixed, 2, 2, RR_PIXEL_INDEX8, (const uint8_t *)padded, 8, 0, NULL) == 4);
}

int main(void)
{
    test_origin();
    test_ycc();
    test_reconcile();
    if (failures) fprintf(stderr, "%d full-color picture checks failed\n", failures);
    return failures != 0;
}
