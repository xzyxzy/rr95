#include "../src/renderer/wide_layout.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static uint32_t fit_width(uint32_t w, uint32_t h) { return rr_wide_race_width(w, h, false, 640, 480, 2048); }
static uint32_t int_width(uint32_t w, uint32_t h) { return rr_wide_race_width(w, h, true, 640, 480, 2048); }

static void test_race_width(void)
{
    CHECK(fit_width(640, 480) == 640);
    CHECK(fit_width(1280, 960) == 640);
    CHECK(fit_width(1280, 1024) == 640);
    CHECK(fit_width(900, 1200) == 640);
    CHECK(fit_width(768, 480) == 768);
    CHECK(fit_width(960, 600) == 768);
    CHECK(fit_width(1280, 800) == 768);
    CHECK(fit_width(1440, 900) == 768);
    CHECK(fit_width(1680, 1050) == 768);
    CHECK(fit_width(1920, 1200) == 768);
    CHECK(fit_width(2560, 1600) == 768);
    CHECK(fit_width(3840, 2400) == 768);
    CHECK(fit_width(1920, 1080) == 856);
    CHECK(fit_width(2560, 1440) == 856);
    CHECK(fit_width(2560, 1080) == 1136);
    CHECK(fit_width(2560, 720) == 1704);
    CHECK(fit_width(5120, 1440) == 1704);
    CHECK(fit_width(16384, 240) == 2048);
    CHECK(fit_width(0, 0) == 640);

    CHECK(int_width(1920, 1080) == 960);
    CHECK(int_width(2560, 1440) == 848);
    CHECK(int_width(2560, 720) == 1704);
    CHECK(int_width(1280, 800) == 768);
    CHECK(int_width(1440, 900) == 768);
    CHECK(int_width(1680, 1050) == 840);
    CHECK(int_width(3840, 2160) == 960);
    CHECK(int_width(1920, 1200) == 768);
    CHECK(int_width(3840, 2400) == 768);
    CHECK(int_width(1280, 960) == 640);
    CHECK(int_width(1000, 400) == fit_width(1000, 400));

    for (uint32_t w = 320; w <= 7680; w += 37) {
        for (uint32_t h = 240; h <= 4320; h += 53) {
            uint32_t fit = fit_width(w, h), whole = int_width(w, h);
            CHECK(fit % 8 == 0 && fit >= 640 && fit <= 2048);
            CHECK(whole % 8 == 0 && whole >= 640 && whole <= 2048);
            uint32_t k = h / 480;
            if (k && whole > 640 && whole < 2048) {
                CHECK(whole * k <= w);
                if (480 * k * 8 >= h * 7) CHECK((whole + 8) * k > w);
                else CHECK(whole <= 480.0 * w / h && whole + 8 > 480.0 * w / h);
            }
            double aspect = 480.0 * w / h;
            if (aspect > 650 && aspect < 2040) CHECK(fabs(fit - aspect) <= 4.5);
        }
    }
    CHECK(rr_wide_race_width(1920, 1080, false, 320, 240, 1024) == 424);
    CHECK(rr_wide_race_width(1920, 1080, true, 320, 240, 1024) == 480);
}

static int same(RRLayoutRect r, int x, int y, int w, int h)
{
    return r.x == x && r.y == y && r.width == w && r.height == h;
}

static void test_fit(void)
{
    CHECK(same(rr_wide_fit(1920, 1080, 640, 480, true), 320, 60, 1280, 960));
    CHECK(same(rr_wide_fit(1920, 1080, 640, 480, false), 240, 0, 1440, 1080));
    CHECK(same(rr_wide_fit(1920, 1080, 960, 480, true), 0, 60, 1920, 960));
    CHECK(same(rr_wide_fit(1920, 1080, 856, 480, false), 0, 1, 1920, 1077));
    CHECK(same(rr_wide_fit(600, 400, 640, 480, true), 33, 0, 533, 400));
    CHECK(same(rr_wide_fit(900, 1200, 640, 480, false), 0, 262, 900, 675));
    CHECK(same(rr_wide_fit(2560, 720, 2048, 480, true), 256, 120, 2048, 480));
    CHECK(same(rr_wide_cover(1920, 1080, 640, 480), 0, -180, 1920, 1440));
    CHECK(same(rr_wide_cover(900, 1200, 640, 480), -350, 0, 1600, 1200));
    RRLayoutRect full = {0, 0, 1920, 1080}, inner = {1, 0, 1919, 1080};
    CHECK(rr_wide_covers(&full, 1920, 1080) && !rr_wide_covers(&inner, 1920, 1080));
}

static void test_menu_layout(void)
{
    RRLayoutRect menu, art;
    rr_wide_menu_layout(1920, 1080, true, 0, 0, &menu, &art);
    CHECK(same(menu, 320, 60, 1280, 960) && same(art, 320, 60, 1280, 960));
    rr_wide_menu_layout(1920, 1080, true, 1600, 1200, &menu, &art);
    CHECK(same(menu, 240, 0, 1440, 1080) && same(art, 240, 0, 1440, 1080));
    CHECK(!rr_wide_art_is_wide(1600, 1200) && !rr_wide_art_is_wide(1300, 960) && rr_wide_art_is_wide(1672, 941));
    rr_wide_menu_layout(1920, 1080, true, 1672, 941, &menu, &art);
    CHECK(same(menu, 0, 0, 1440, 1080) && same(art, 0, 0, 1919, 1080));
    rr_wide_menu_layout(1920, 1080, false, 1672, 941, &menu, &art);
    CHECK(same(menu, 0, 0, 1440, 1080));
    rr_wide_menu_layout(3840, 1080, false, 1672, 941, &menu, &art);
    CHECK(same(art, 960, 0, 1919, 1080) && same(menu, 960, 0, 1440, 1080));
    rr_wide_menu_layout(1280, 960, true, 1672, 941, &menu, &art);
    CHECK(same(menu, 0, 0, 1280, 960) && art.x < 0 && art.height == 960);
    rr_wide_menu_layout(900, 1200, false, 1672, 941, &menu, &art);
    CHECK(same(menu, 0, 262, 900, 675) && same(art, -149, 262, 1199, 675));
    rr_wide_menu_layout(2400, 675, true, 1672, 941, &menu, &art);
    CHECK(same(menu, 600, 0, 900, 675) && same(art, 600, 0, 1199, 675));
    for (uint32_t w = 400; w <= 6000; w += 61) {
        for (uint32_t h = 300; h <= 3000; h += 47) {
            rr_wide_menu_layout(w, h, true, 1672, 941, &menu, &art);
            CHECK(menu.y == art.y && menu.height == art.height && menu.x >= 0 && menu.x + menu.width <= (int32_t)w);
            CHECK(menu.x == art.x || (art.x < 0 && menu.x == 0) || menu.x + menu.width == (int32_t)w);
        }
    }
    rr_wide_menu_layout(2000, 1084, true, 1672, 941, &menu, &art);
    CHECK(same(menu, 37, 0, 1445, 1084) && same(art, 37, 0, 1926, 1084));
}

static void test_menu_canvas(void)
{
    const struct { uint32_t width, height; int x, y, canvas_width, canvas_height; } cases[] = {
        {960, 720, 0, 0, 960, 720},
        {1152, 720, 0, 0, 1152, 720},
        {1280, 720, 0, 0, 1280, 720},
        {1680, 720, 200, 0, 1280, 720},
        {1920, 720, 320, 0, 1280, 720},
        {2560, 720, 640, 0, 1280, 720},
        {900, 1200, 0, 262, 900, 675},
        {2001, 1084, 37, 0, 1927, 1084},
        {1281, 721, 0, 0, 1281, 721}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        RRLayoutRect menu, art;
        rr_wide_menu_layout(cases[i].width, cases[i].height, true, 1672, 941, &menu, &art);
        RRLayoutRect canvas = rr_wide_menu_canvas(cases[i].width, menu);
        CHECK(same(canvas, cases[i].x, cases[i].y, cases[i].canvas_width, cases[i].canvas_height));
        CHECK(canvas.y == menu.y && canvas.height == menu.height);
        CHECK(canvas.width <= (int64_t)canvas.height * 16 / 9);
        CHECK(abs((int)cases[i].width - canvas.width - 2 * canvas.x) <= 1);
        RRRect ui = {canvas.x, canvas.y, (uint32_t)canvas.width, (uint32_t)canvas.height};
        CHECK(rr_wide_menu_width(&ui, ui.width) <= 853);
        if (cases[i].width >= 1280 && cases[i].height == 720) {
            CHECK(rr_wide_menu_width(&ui, ui.width) == 853);
            RRMenuRegion controls[] = {
                {{0, 422, 230, 28}, RR_MENU_LEFT, true},
                {{316, 408, 260, 30}, RR_MENU_RIGHT, true},
                {{426, 450, 214, 30}, RR_MENU_GRID, true}
            };
            for (unsigned j = 0; j < sizeof controls / sizeof *controls; ++j) {
                RRRect dst = rr_wide_menu_region(&controls[j], 853);
                float x, y;
                rr_wide_to_logical(&canvas, 853, 480, canvas.x + (dst.x + dst.width / 2.0f) * canvas.width / 853,
                                   canvas.y + (dst.y + dst.height / 2.0f) * canvas.height / 480, &x, &y);
                rr_wide_menu_inverse(controls, 3, 853, x, y, &x, &y);
                CHECK(fabsf(x - (controls[j].source.x + controls[j].source.width / 2.0f)) < 0.001f);
            }
            if (canvas.x) {
                float x, y;
                rr_wide_to_logical(&canvas, 853, 480, canvas.x - 1.0f, 430.0f, &x, &y);
                rr_wide_menu_inverse(controls, 3, 853, x, y, &x, &y);
                CHECK(x == -1);
                rr_wide_to_logical(&canvas, 853, 480, canvas.x + canvas.width + 1.0f, 430.0f, &x, &y);
                rr_wide_menu_inverse(controls, 3, 853, x, y, &x, &y);
                CHECK(x == -1);
            }
        }
    }
    RRLayoutRect stock = {0, 0, 960, 720};
    RRLayoutRect before = rr_wide_menu_canvas(1280, stock);
    (void)rr_wide_menu_canvas(2560, stock);
    RRLayoutRect after = rr_wide_menu_canvas(1280, stock);
    CHECK(same(after, before.x, before.y, before.width, before.height));
    RRLayoutRect empty = {0};
    CHECK(same(rr_wide_menu_canvas(1920, empty), 0, 0, 0, 0));
}

static void test_mouse(void)
{
    RRLayoutRect menu = {960, 0, 1440, 1080};
    float x, y;
    rr_wide_to_logical(&menu, 640, 480, 960.0f, 0.0f, &x, &y);
    CHECK(x == 0.0f && y == 0.0f);
    rr_wide_to_logical(&menu, 640, 480, 960.0f + 1440.0f * 320 / 640, 1080.0f * 240 / 480, &x, &y);
    CHECK(fabsf(x - 320.0f) < 0.01f && fabsf(y - 240.0f) < 0.01f);
    rr_wide_to_logical(&menu, 640, 480, 2399.0f, 1079.0f, &x, &y);
    CHECK(x < 640.0f && x > 639.0f && y < 480.0f && y > 479.0f);
    rr_wide_to_logical(&menu, 640, 480, 100.0f, 10.0f, &x, &y);
    CHECK(x < 0.0f);
    RRLayoutRect empty = {0, 0, 0, 0};
    rr_wide_to_logical(&empty, 640, 480, 5.0f, 5.0f, &x, &y);
    CHECK(x == 0.0f && y == 0.0f);
}

static void test_menu_regions(void)
{
    const uint32_t widths[] = {640, 768, 853, 1138, 1707};
    RRRect menu = {0, 0, 1440, 1080};
    CHECK(rr_wide_menu_width(&menu, 1920) == 853);
    CHECK(rr_wide_menu_width(&menu, 1440) == 640);
    for (unsigned w = 0; w < sizeof widths / sizeof *widths; ++w) {
        uint32_t width = widths[w];
        int extra = (int)width - 640;
        RRMenuRegion right = {{324, 0, 316, 114}, RR_MENU_RIGHT, false};
        RRMenuRegion center = {{160, 380, 320, 34}, RR_MENU_CENTER, false};
        RRMenuRegion span = {{0, 410, 640, 70}, RR_MENU_SPAN, true};
        RRMenuRegion left = {{8, 122, 300, 200}, RR_MENU_LEFT, false};
        RRRect r = rr_wide_menu_region(&right, width);
        CHECK(r.x == 324 + extra && r.width == 316 && r.x + (int)r.width == (int)width);
        r = rr_wide_menu_region(&center, width);
        CHECK(r.x == 160 + extra / 2 && r.width == 320 && r.y == 380);
        r = rr_wide_menu_region(&span, width);
        CHECK(r.x == 0 && r.width == width && r.height == 70);
        r = rr_wide_menu_region(&left, width);
        CHECK(r.x == 8 && r.width == 300 && r.y == 122);
        for (int columns = 2; columns <= 4; ++columns) for (int rows = 1; rows <= 3; ++rows) {
            RRMenuRegion regions[12];
            int count = 0, height = 24;
            for (int row = 0; row < rows; ++row) for (int col = 0; col < columns; ++col) {
                int x0 = col * 640 / columns, x1 = (col + 1) * 640 / columns;
                RRMenuRegion *region = &regions[count++];
                *region = (RRMenuRegion){{x0, 480 - rows * height + row * height, (uint32_t)(x1 - x0),
                                          (uint32_t)height}, RR_MENU_GRID, true};
                r = rr_wide_menu_region(region, width);
                CHECK(r.x == (x0 * (int)width + 320) / 640);
                CHECK(r.x + (int)r.width == (x1 * (int)width + 320) / 640);
                CHECK(r.height == (uint32_t)height && r.y == region->source.y);
            }
            for (int i = 0; i < count; ++i) {
                r = rr_wide_menu_region(&regions[i], width);
                float x, y;
                rr_wide_menu_inverse(regions, (uint32_t)count, width, r.x + r.width / 2.0f,
                                     r.y + 2.0f, &x, &y);
                CHECK(fabsf(x - (regions[i].source.x + regions[i].source.width / 2.0f)) < 0.001f);
                CHECK(y == r.y + 2.0f);
            }
        }
    }
    RRMenuRegion controls[] = {
        {{80, 420, 200, 30}, RR_MENU_GRID, true},
        {{360, 420, 200, 30}, RR_MENU_GRID, true},
        {{500, 420, 140, 30}, RR_MENU_RIGHT, true}
    };
    float x, y;
    rr_wide_menu_inverse(controls, 3, 853, 850, 425, &x, &y);
    CHECK(x == 637 && y == 425);
    rr_wide_menu_inverse(controls, 2, 853, 10, 425, &x, &y);
    CHECK(x == -1);
    rr_wide_menu_inverse(controls, 2, 853, 430, 425, &x, &y);
    CHECK(x == -1);
    /* Repeated resize calculations start from the stock rectangle, not the last destination. */
    RRRect before = rr_wide_menu_region(&controls[1], 853);
    (void)rr_wide_menu_region(&controls[1], 1707);
    RRRect after = rr_wide_menu_region(&controls[1], 853);
    CHECK(before.x == after.x && before.width == after.width);
}

static uint32_t *frame_picture(uint32_t w, uint32_t h, RRLayoutRect window)
{
    uint32_t *pixels = malloc((size_t)w * h * 4);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            bool inside = (int32_t)x >= window.x && (int32_t)x < window.x + window.width &&
                          (int32_t)y >= window.y && (int32_t)y < window.y + window.height;
            pixels[(size_t)y * w + x] = inside ? ((x + y) % 3 ? 0x00030304u : 0) : 0x00a0b0c0u;
        }
    return pixels;
}

/* The view's edges sit on the window's edges in output pixels, within one pixel. */
static bool lines_up(const RRLayoutRect *view, const RRLayoutRect *art, uint32_t w, uint32_t h,
                     const RRLayoutRect *window)
{
    double sx = (double)art->width / w, sy = (double)art->height / h;
    double left = art->x + window->x * sx, top = art->y + window->y * sy;
    double right = art->x + (window->x + window->width) * sx, bottom = art->y + (window->y + window->height) * sy;
    double shape = fabs(window->height * 4.0 / 3.0 - window->width) / 2 * view->height / window->height;
    return fabs(left - view->x) <= shape + 1.0 && fabs(top - view->y) <= 1.0 &&
           fabs(right - (view->x + view->width)) <= shape + 1.0 && fabs(bottom - (view->y + view->height)) <= 1.0;
}

static void test_frame(void)
{
    RRLayoutRect window = {598, 268, 724, 544}, found;
    uint32_t *pixels = frame_picture(1920, 1080, window);
    CHECK(rr_wide_frame_window(pixels, 1920, 1920, 1080, &found));
    CHECK(found.x == 598 && found.y == 268 && found.width == 724 && found.height == 544);
    pixels[540 * 1920 + 700] = 0x00ffffffu;
    CHECK(!rr_wide_frame_window(pixels, 1920, 1920, 1080, &found));
    free(pixels);

    RRLayoutRect wide = {100, 400, 1720, 280};
    pixels = frame_picture(1920, 1080, wide);
    CHECK(!rr_wide_frame_window(pixels, 1920, 1920, 1080, &found));
    free(pixels);
    RRLayoutRect tiny = {955, 537, 8, 6};
    pixels = frame_picture(1920, 1080, tiny);
    CHECK(!rr_wide_frame_window(pixels, 1920, 1920, 1080, &found));
    free(pixels);
    RRLayoutRect edge = {0, 0, 1440, 1080};
    pixels = frame_picture(1920, 1080, edge);
    CHECK(!rr_wide_frame_window(pixels, 1920, 1920, 1080, &found));
    free(pixels);
    CHECK(!rr_wide_frame_window(NULL, 1920, 1920, 1080, &found));

    static const uint32_t outputs[][2] = {{1280, 720}, {1920, 1080}, {2560, 1080}, {640, 480},
                                          {2560, 1440}, {3440, 1440}, {1024, 768}, {1000, 700}};
    for (unsigned i = 0; i < sizeof outputs / sizeof *outputs; ++i) {
        for (int integer = 0; integer < 2; ++integer) {
            RRLayoutRect frame = rr_wide_fit(outputs[i][0], outputs[i][1], 640, 480, integer);
            RRLayoutRect view = {frame.x + 160 * frame.width / 640, frame.y + 120 * frame.height / 480,
                                 frame.width / 2, frame.height / 2};
            RRLayoutRect art = rr_wide_frame_place(&view, 1920, 1080, &window);
            CHECK(lines_up(&view, &art, 1920, 1080, &window));
            CHECK(abs(art.width * 9 - art.height * 16) <= 32);
        }
    }

    RRLayoutRect view = {600, 270, 720, 540};
    RRLayoutRect art = rr_wide_frame_place(&view, 1920, 1080, &window);
    CHECK(art.height == 1072 && art.width == 1906 && art.y == 4 && art.x == 7);
    CHECK(art.x + 598 * 1906 / 1920 == 600 && art.y + 268 * 1072 / 1080 == 270);
    RRLayoutRect small = {160, 120, 320, 240};
    art = rr_wide_frame_place(&small, 1920, 1080, &window);
    CHECK(art.height == 476 && art.x < 0 && art.x + art.width > 640);
    RRLayoutRect none = {0, 0, 0, 0};
    art = rr_wide_frame_place(&none, 1920, 1080, &window);
    CHECK(!art.width && !art.height);
}

static RRLayoutRect output_view(const RRLayoutRect *mode, int32_t x, int32_t width)
{
    int64_t left = mode->x + (int64_t)x * mode->width / 640;
    int64_t right = mode->x + ((int64_t)x + width) * mode->width / 640;
    int64_t top = mode->y + (int64_t)120 * mode->height / 480;
    int64_t bottom = mode->y + (int64_t)360 * mode->height / 480;
    return (RRLayoutRect){(int32_t)left, (int32_t)top, (int32_t)(right - left), (int32_t)(bottom - top)};
}

/* The window's edges land on the view's edges, all four within one output pixel. */
static bool meets(const RRLayoutRect *view, const RRLayoutRect *art, uint32_t w, uint32_t h,
                  const RRLayoutRect *window)
{
    double sx = (double)art->width / w, sy = (double)art->height / h;
    double left = art->x + window->x * sx, top = art->y + window->y * sy;
    double right = art->x + (window->x + window->width) * sx, bottom = art->y + (window->y + window->height) * sy;
    return fabs(left - view->x) <= 1.0 && fabs(top - view->y) <= 1.0 &&
           fabs(right - (view->x + view->width)) <= 1.0 && fabs(bottom - (view->y + view->height)) <= 1.0;
}

static void test_inset_frame(void)
{
    static const struct {
        RRLayoutRect window;
        bool classic;
        uint32_t view;
    } windows[] = {
        {{598, 268, 724, 544}, true, 320},
        {{596, 268, 728, 544}, true, 320},
        {{477, 268, 966, 544}, false, 424},
        {{483, 270, 954, 540}, false, 424},
        {{480, 270, 960, 540}, false, 424},
        {{471, 268, 979, 544}, false, 432},
        {{325, 268, 1269, 544}, false, 560},
        {{235, 268, 1450, 544}, false, 640},
        {{221, 268, 1478, 544}, false, 640},
    };
    static const uint32_t outputs[][2] = {{1280, 720}, {1920, 1080}, {2560, 1080}, {640, 480},
                                          {2560, 1440}, {3440, 1440}, {1024, 768}, {1000, 700}};
    for (unsigned i = 0; i < sizeof windows / sizeof *windows; ++i) {
        RRLayoutRect window = windows[i].window, found;
        uint32_t *pixels = frame_picture(1920, 1080, window);
        CHECK(rr_wide_frame_window(pixels, 1920, 1920, 1080, &found));
        CHECK(found.x == window.x && found.y == window.y && found.width == window.width &&
              found.height == window.height);
        free(pixels);
        CHECK(rr_wide_frame_classic(&window) == windows[i].classic);
        uint32_t width = rr_wide_inset_width(&window);
        CHECK(width == windows[i].view);
        CHECK(width % 8 == 0 && width >= 320 && width <= 640);
        int32_t left = 160 - ((int32_t)width - 320) / 2;
        CHECK(left >= 0 && left + (int32_t)width <= 640);
        for (unsigned o = 0; o < sizeof outputs / sizeof *outputs; ++o)
            for (int integer = 0; integer < 2; ++integer) {
                RRLayoutRect mode = rr_wide_fit(outputs[o][0], outputs[o][1], 640, 480, integer);
                RRLayoutRect view = output_view(&mode, left, (int32_t)width);
                RRLayoutRect art = rr_wide_frame_place(&view, 1920, 1080, &window);
                if (windows[i].classic) CHECK(lines_up(&view, &art, 1920, 1080, &window));
                else CHECK(meets(&view, &art, 1920, 1080, &window));
                CHECK(abs(art.width * 9 - art.height * 16) <= 32 + art.height * 16 / 40);
            }
    }

    RRLayoutRect window = {477, 268, 966, 544}, view = {483, 270, 954, 540};
    RRLayoutRect art = rr_wide_frame_place(&view, 1920, 1080, &window);
    CHECK(art.height == 1072 && art.y == 4);
    CHECK(art.width == 1896 && art.x == 12);
    RRLayoutRect classic = {598, 268, 724, 544}, stock = {600, 270, 720, 540};
    art = rr_wide_frame_place(&stock, 1920, 1080, &classic);
    CHECK(art.height == 1072 && art.width == 1906 && art.y == 4 && art.x == 7);

    static const RRLayoutRect rejected[] = {{610, 268, 700, 544}, {144, 268, 1632, 544}};
    for (unsigned i = 0; i < sizeof rejected / sizeof *rejected; ++i) {
        RRLayoutRect found;
        uint32_t *pixels = frame_picture(1920, 1080, rejected[i]);
        CHECK(!rr_wide_frame_window(pixels, 1920, 1920, 1080, &found));
        free(pixels);
    }
    RRLayoutRect none = {0, 0, 0, 0};
    CHECK(rr_wide_inset_width(&none) == 320 && rr_wide_inset_width(NULL) == 320 && !rr_wide_frame_classic(NULL));
}

int main(void)
{
    test_frame();
    test_inset_frame();
    test_menu_regions();
    test_race_width();
    test_fit();
    test_menu_layout();
    test_menu_canvas();
    test_mouse();
    if (failures) return 1;
    puts("widescreen layout checks passed");
    return 0;
}
