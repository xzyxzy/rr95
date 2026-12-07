#include "../src/renderer/detail_art.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static bool placed(const char *path, uint32_t bw, uint32_t bh, uint32_t w, uint32_t h, uint32_t x, uint32_t y)
{
    uint32_t px = 0, py = 0;
    return rr_detail_art_place(path, bw, bh, w, h, &px, &py) && px == x && py == y;
}

static void test_place(void)
{
    CHECK(!placed("rr95data\\IMAGES\\Postcard\\City-wide.png", 1672, 941, 778, 941, 685, 0));
    CHECK(!placed("rr95data\\IMAGES\\POSTCARD\\QCITY-wide.png", 1672, 941, 783, 941, 680, 0));
    CHECK(!placed("a/postcard/klub.png", 640, 480, 397, 480, 243, 0));
    CHECK(placed("a/POSTCARD/CITY-wide.png", 680, 941, 992, 941, 680, 0));
    CHECK(placed("a\\Postcard\\QCity.png", 243, 480, 397, 480, 243, 0));
    CHECK(placed("a\\Street\\Klub.png", 640, 480, 258, 250, 146, 230));
    CHECK(placed("a\\Street\\Klub-wide.png", 1672, 941, 506, 490, 495, 451));
    uint32_t x, y;
    CHECK(!rr_detail_art_place("a\\Postcard\\City-wide.png", 1672, 941, 778, 942, &x, &y));
    CHECK(!rr_detail_art_place("a\\Postcard\\City-wide.png", 1672, 941, 1464, 941, &x, &y));
    CHECK(!rr_detail_art_place("a\\Chars\\Axle-N-wide.png", 1672, 941, 400, 941, &x, &y));
    CHECK(!rr_detail_art_place("a\\Postcard\\BASE-wide.png", 1672, 941, 400, 941, &x, &y));
    CHECK(!rr_detail_art_place("City-wide.png", 1672, 941, 400, 941, &x, &y));
}

static void test_shape(void)
{
    CHECK(rr_detail_art_is_detail(783, 941));
    CHECK(rr_detail_art_is_detail(258, 250));
    CHECK(!rr_detail_art_is_detail(640, 480));
    CHECK(!rr_detail_art_is_detail(1672, 941));
    CHECK(!rr_detail_art_is_detail(0, 941));
    char base[256];
    CHECK(!rr_detail_art_base("no such folder\\Postcard\\City-wide.png", base, sizeof base));
    CHECK(!rr_detail_art_base("no such folder\\Chars\\Axle-N-wide.png", base, sizeof base));
    CHECK(rr_detail_art_is_postcard("a/Postcard/qcity-WIDE.PNG"));
    CHECK(rr_detail_art_is_postcard_left("a/POSTCARD-wide.png"));
    CHECK(!rr_detail_art_is_postcard_left("a/Postcard/City-wide.png"));
    uint32_t w, h;
    CHECK(rr_detail_art_canvas("a/Postcard/City-wide.png", 680, 941, 992, 941, &w, &h));
    CHECK(w == 1672 && h == 941);
    CHECK(!rr_detail_art_canvas("a/Postcard/City-wide.png", 680, 941, 992, 942, &w, &h));
    CHECK(!rr_detail_art_canvas("a/Postcard/City-wide.png", 680, 941, 65536, 941, &w, &h));
    CHECK(!rr_detail_art_canvas("a/Postcard/City-wide.png", 1672, 941, 992, 941, &w, &h));
    CHECK(!rr_detail_art_canvas("a/Postcard/City-wide.png", 640, 480, 397, 480, &w, &h));
    CHECK(rr_detail_art_canvas("a/Street/Olley.png", 640, 480, 258, 250, &w, &h));
    CHECK(w == 640 && h == 480);
}

static void test_compose(void)
{
    uint8_t base[] = {10, 200, 0, 255, 10, 200, 0, 255, 10, 200, 0, 255, 77, 1, 254, 255, 77, 1, 254, 255};
    const uint8_t top[] = {250, 20, 255, 0, 250, 20, 255, 128, 250, 20, 255, 255, 3, 250, 128, 1, 3, 250, 128, 254};
    const uint8_t want[] = {10, 200, 0, 255, 130, 110, 128, 255, 250, 20, 255, 255, 77, 2, 254, 255, 3, 249, 128, 255};
    rr_detail_art_compose(base, top, 5);
    CHECK(!memcmp(base, want, sizeof want));
}

int main(void)
{
    test_place();
    test_shape();
    test_compose();
    if (failures) fprintf(stderr, "%d detail art checks failed\n", failures);
    return failures != 0;
}
