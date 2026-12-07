#include "../src/platform/window_place.h"

#include <stdio.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

/* The test desk: a 5120x1440 primary at the origin with a 5120x40 taskbar, a 2560x1440 monitor on
 * each side of it, and one above. */
static const RRPlaceRect desk[] = {
    {0, 0, 5120, 1400}, {-2560, 0, 2560, 1440}, {-5120, 0, 2560, 1440}, {1280, -1440, 2560, 1440},
};
enum { DESK = sizeof desk / sizeof desk[0], TITLE = 31, BORDER = 8 };

static int same(RRPlaceRect r, int x, int y, int w, int h)
{
    return r.x == x && r.y == y && r.width == w && r.height == h;
}

static RRPlaceRect place(int x, int y, int w, int h)
{
    RRPlaceRect saved = {x, y, w, h};
    return rr_place_window(&saved, TITLE, BORDER, desk, DESK, 0);
}

int main(void)
{
    CHECK(same(place(-4900, 100, 1600, 900), -4900, 100, 1600, 900));
    CHECK(same(place(200, 200, 1280, 960), 200, 200, 1280, 960));
    CHECK(same(place(1400, -1300, 1280, 960), 1400, -1300, 1280, 960));
    CHECK(same(place(-2600, 300, 1280, 960), -2600, 300, 1280, 960));
    CHECK(same(place(5000, 300, 1280, 960), 5000, 300, 1280, 960));
    CHECK(same(place(-200, 31, 400, 300), -200, 31, 400, 300));

    CHECK(same(place(-9000, 100, 1600, 900), 1760, 261, 1600, 900));
    CHECK(same(place(200, 3000, 1280, 960), 1920, 231, 1280, 960));
    CHECK(same(place(5110, 300, 1280, 960), 1920, 231, 1280, 960));
    CHECK(same(place(200, 5, 1280, 960), 200, 5, 1280, 960));
    CHECK(same(place(200, 1, 1280, 960), 200, 1, 1280, 960));
    CHECK(same(place(0, 1, 1280, 960), 1920, 231, 1280, 960));
    CHECK(same(place(200, -10, 1280, 960), 200, -10, 1280, 960));
    CHECK(same(place(0, -10, 1280, 960), 1920, 231, 1280, 960));
    CHECK(same(place(-200, 300, 100, 300), -200, 300, 100, 300));
    CHECK(same(place(-2610, 300, 100, 300), 2510, 561, 100, 300));
    CHECK(same(place(-8000, 0, 9000, 3000), 8, 31, 5104, 1361));

    RRPlaceRect titled = {100, 100, 640, 480};
    CHECK(rr_place_title_reachable(&titled, TITLE, desk, DESK));
    titled.y = desk[0].height + TITLE;
    CHECK(!rr_place_title_reachable(&titled, TITLE, desk, DESK));
    titled.y = desk[0].height + RR_PLACE_GRAB_HEIGHT;
    CHECK(rr_place_title_reachable(&titled, TITLE, desk, DESK));
    titled = (RRPlaceRect){5120 - 119, 100, 640, 480};
    CHECK(!rr_place_title_reachable(&titled, TITLE, desk, 1));
    titled.x = 5120 - 120;
    CHECK(rr_place_title_reachable(&titled, TITLE, desk, 1));
    titled = (RRPlaceRect){0, 0, 0, 480};
    CHECK(!rr_place_title_reachable(&titled, TITLE, desk, DESK));

    for (int x = -12000; x <= 12000; x += 397) {
        for (int y = -4000; y <= 4000; y += 211) {
            RRPlaceRect out = place(x, y, 1280, 960);
            CHECK(rr_place_title_reachable(&out, TITLE, desk, DESK));
            if (out.x != x || out.y != y) {
                CHECK(out.x - BORDER >= 0 && out.x + out.width + BORDER <= 5120);
                CHECK(out.y - TITLE >= 0 && out.y + out.height + BORDER <= 1400);
            }
        }
    }
    const RRPlaceRect only = {0, 0, 1024, 728};
    RRPlaceRect big = {-3000, -3000, 2560, 1440}, small;
    small = rr_place_window(&big, TITLE, BORDER, &only, 1, 0);
    CHECK(same(small, 8, 31, 1008, 689));
    CHECK(same(rr_place_window(&big, TITLE, BORDER, &only, 1, 7), 8, 31, 1008, 689));
    CHECK(same(rr_place_window(&big, TITLE, BORDER, NULL, 0, 0), -3000, -3000, 2560, 1440));
    RRPlaceRect preferred = {0, 0, 1280, 960};
    const RRPlaceRect room_960 = {0, 0, 960, 720}, room_1280 = {0, 0, 1280, 960};
    CHECK(same(rr_place_default_window(&preferred, 0, 0, &room_960), 160, 120, 640, 480));
    CHECK(same(rr_place_default_window(&preferred, 0, 0, &room_1280), 0, 0, 1280, 960));
    CHECK(same(rr_place_default_window(&preferred, TITLE, BORDER, &only), 192, 135, 640, 480));
    CHECK(same(rr_place_default_window(&preferred, TITLE, BORDER, &desk[0]), 1920, 231, 1280, 960));
    CHECK(same(rr_place_default_window(&preferred, TITLE, BORDER, &desk[1]), -1920, 251, 1280, 960));
    const RRPlaceRect tiny = {0, 0, 600, 400};
    CHECK(same(rr_place_default_window(&preferred, TITLE, BORDER, &tiny), 8, 31, 584, 361));
    CHECK(same(rr_place_default_window(&preferred, TITLE, BORDER, NULL), 0, 0, 1280, 960));
    for (int w = 640; w <= 2560; w += 13) {
        for (int h = 480; h <= 1440; h += 17) {
            RRPlaceRect area = {0, 0, w + 2 * BORDER, h + TITLE + BORDER};
            RRPlaceRect out = rr_place_default_window(&preferred, TITLE, BORDER, &area);
            int scale = w / 640 < h / 480 ? w / 640 : h / 480;
            if (scale > 2) scale = 2;
            CHECK(out.width == scale * 640 && out.height == scale * 480);
            CHECK(out.x - BORDER >= 0 && out.x + out.width + BORDER <= area.width);
            CHECK(out.y - TITLE >= 0 && out.y + out.height + BORDER <= area.height);
        }
    }
    if (failures) return 1;
    puts("window placement checks passed");
    return 0;
}
