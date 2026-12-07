#include "../src/features/full_color_pictures.h"
#include "../src/renderer/full_color_picture.h"
#include "../src/settings/feature_flags.h"
#include "jpeg_fixture.h"

#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char g_szGamePath[256];
void shim_log(const char *format, ...) { (void)format; }

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

enum { W = RR_PICTURE_WIDTH, H = RR_PICTURE_HEIGHT };

static uint8_t buffer[1 << 17];
static uint32_t frame[W * H];
static uint8_t solid[3];

static void solid_color(uint32_t bx, uint32_t by, uint8_t *c)
{
    (void)bx;
    (void)by;
    memcpy(c, solid, 3);
}

static void block_color(uint32_t bx, uint32_t by, uint8_t *c)
{
    c[0] = (uint8_t)(13 + 37 * bx + 41 * by);
    c[1] = (uint8_t)(255 - 29 * bx - 7 * by);
    c[2] = (uint8_t)(3 + 23 * by + 51 * bx);
    if (bx == 5 && by == 3) c[0] = 255, c[1] = 0, c[2] = 255;
    if (bx == 0 && by == 3) c[0] = 0, c[1] = 255, c[2] = 0;
}

static void gray_color(uint32_t bx, uint32_t by, uint8_t *c)
{
    c[0] = (uint8_t)(101 + 9 * bx + by);
}

static uint32_t limit(int v)
{
    return v < 0 ? 0 : v > 255 ? 255 : (uint32_t)v;
}

static uint32_t ijg_rgb(const uint8_t *c)
{
    int y = c[0], cb = c[1] - 128, cr = c[2] - 128;
    int r = (int)((91881 * cr + 32768) >> 16), b = (int)((116130 * cb + 32768) >> 16);
    int g = (int)((-22554 * cb + 32768 - 46802 * cr) >> 16);
    return limit(y + r) << 16 | limit(y + g) << 8 | limit(y + b);
}

static char root[200];

static void write_file(const char *relative, uint32_t width, uint32_t height, unsigned components, TestJpegColor color)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", root, relative);
    size_t size = test_jpeg(buffer, width, height, components, color);
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (!file) return;
    CHECK(fwrite(buffer, 1, size, file) == size);
    fclose(file);
}

static void write_solid(const char *relative, uint32_t width, uint32_t height, uint8_t y, uint8_t cb, uint8_t cr)
{
    solid[0] = y;
    solid[1] = cb;
    solid[2] = cr;
    write_file(relative, width, height, 3, solid_color);
}

static uint32_t solid_rgb(uint8_t y, uint8_t cb, uint8_t cr)
{
    const uint8_t c[3] = {y, cb, cr};
    return ijg_rgb(c);
}

static void path_of(char *out, size_t size, const char *relative)
{
    snprintf(out, size, "%s/%s", root, relative);
}

static void test_decode(void)
{
    char path[1024];
    write_file("Images/Blocks.JPG", 48, 32, 3, block_color);
    for (size_t i = 0; i < W * H; ++i) frame[i] = 0xdeadbeef;
    path_of(path, sizeof path, "Images/Blocks.JPG");
    CHECK(rr95_full_color_picture_decode(path, frame));
    uint32_t wrong = 0, outside = 0, fine = 0;
    for (uint32_t y = 0; y < H; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            uint32_t got = frame[y * W + x];
            if (x >= 146 && x < 146 + 48 && y >= 230 && y < 230 + 32) {
                uint8_t c[3];
                block_color((x - 146) / 8, (y - 230) / 8, c);
                uint32_t want = ijg_rgb(c);
                wrong += got != want;
                fine += (got & 0x070707) != 0;
            } else {
                outside += got != 0xdeadbeef;
            }
        }
    }
    CHECK(wrong == 0);
    CHECK(outside == 0);
    CHECK(fine > 48 * 32 / 2);

    write_file("Images/Gray.JPG", 16, 8, 1, gray_color);
    path_of(path, sizeof path, "Images/Gray.JPG");
    CHECK(rr95_full_color_picture_decode(path, frame));
    CHECK(frame[230 * W + 146] == 101 * 0x010101u);
    CHECK(frame[237 * W + 161] == 110 * 0x010101u);

    path_of(path, sizeof path, "Images/Broken.JPG");
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) {
        size_t size = test_jpeg(buffer, 64, 64, 3, block_color);
        CHECK(fwrite(buffer, 1, size / 3, file) == size / 3);
        fclose(file);
    }
    CHECK(!rr95_full_color_picture_decode(path, frame));
    write_solid("Images/Huge.JPG", 648, 480, 50, 128, 128);
    path_of(path, sizeof path, "Images/Huge.JPG");
    CHECK(!rr95_full_color_picture_decode(path, frame));
    path_of(path, sizeof path, "Images/Missing.JPG");
    CHECK(!rr95_full_color_picture_decode(path, frame));
}

static bool all(const uint32_t *pixels, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1, uint32_t color)
{
    for (uint32_t y = y0; y < y1; ++y)
        for (uint32_t x = x0; x < x1; ++x)
            if (pixels[y * W + x] != color) return false;
    return true;
}

static void test_names(void)
{
    snprintf(g_szGamePath, sizeof g_szGamePath, "%s", root);
    const uint8_t a[3] = {101, 90, 170}, b[3] = {37, 200, 61}, c[3] = {203, 133, 117}, d[3] = {77, 77, 199};
    write_solid("Images/Postcard.JPG", 243, 480, a[0], a[1], a[2]);
    write_solid("Images/Postcard/City.JPG", 397, 480, b[0], b[1], b[2]);
    write_solid("Images/Street.RRI", 640, 480, c[0], c[1], c[2]);
    write_solid("Images/Street/Home.RRI", 258, 250, d[0], d[1], d[2]);
    write_solid("Images/Both.JPG", 640, 480, 30, 128, 128);
    write_solid("Images/Both.RRI", 640, 480, 230, 128, 128);

    uint64_t first = 0, again = 0, other = 0;
    const uint32_t *city = rr95_full_color_picture("Postcard/City", &first);
    CHECK(city != NULL && first != 0);
    if (city) {
        CHECK(all(city, 0, 0, 243, H, solid_rgb(a[0], a[1], a[2])));
        CHECK(all(city, 243, 0, W, H, solid_rgb(b[0], b[1], b[2])));
    }
    CHECK(rr95_full_color_picture("Postcard/City", &again) == city && again == first);
    const uint32_t *base = rr95_full_color_picture("Postcard", &other);
    CHECK(base != NULL && other != first);
    if (base) {
        CHECK(all(base, 0, 0, 243, H, solid_rgb(a[0], a[1], a[2])));
        CHECK(all(base, 243, 0, W, H, 0));
    }
    const uint32_t *home = rr95_full_color_picture("Street/Home", &other);
    CHECK(home != NULL);
    if (home) {
        uint32_t street = solid_rgb(c[0], c[1], c[2]), window = solid_rgb(d[0], d[1], d[2]);
        CHECK(all(home, 146, 230, 404, H, window));
        CHECK(all(home, 0, 0, W, 230, street));
        CHECK(all(home, 0, 230, 146, H, street));
        CHECK(all(home, 404, 230, W, H, street));
    }
    const uint32_t *both = rr95_full_color_picture("Both", NULL);
    CHECK(both && both[0] == 30 * 0x010101u);
    CHECK(!rr95_full_color_picture("Street/Nowhere", NULL));
    CHECK(!rr95_full_color_picture("Missing", NULL));
    CHECK(!rr95_full_color_picture("", NULL));
    CHECK(!rr95_full_color_picture(NULL, NULL));
    write_solid("Images/Lonely/One.JPG", 258, 250, 1, 2, 3);
    const uint32_t *lonely = rr95_full_color_picture("Lonely/One", NULL);
    CHECK(lonely && lonely[230 * W + 146] == solid_rgb(1, 2, 3) && lonely[0] == 0 && lonely[229 * W + 146] == 0);
    CHECK(rr95_full_color_picture("Postcard/City", NULL) != NULL);
}

static void test_setting(const char *path)
{
    remove(path);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    CHECK(rr95_full_color_pictures_startup(settings) && rr95_full_color_pictures_enabled());
    bool stored = false;
    CHECK(rr_feature_flag_load(settings, "RR95FullColorPictures", &stored) && stored);
    CHECK(rr95_full_color_picture("Postcard/City", NULL) != NULL);
    CHECK(rr_feature_flag_save(settings, "RR95FullColorPictures", false));
    CHECK(rr95_full_color_pictures_startup(settings) && !rr95_full_color_pictures_enabled());
    CHECK(rr95_full_color_picture("Postcard/City", NULL) == NULL);
    CHECK(rr_feature_flag_save(settings, "RR95FullColorPictures", true));
    CHECK(rr95_full_color_pictures_startup(settings) && rr95_full_color_pictures_enabled());
    CHECK(rr_settings_close(settings) == RR_OK);
}

int main(int argc, char **argv)
{
    snprintf(root, sizeof root, "%s", argc > 1 ? argv[1] : "full-color-pictures");
    char folder[1024];
    _mkdir(root);
    snprintf(folder, sizeof folder, "%s/Images", root);
    _mkdir(folder);
    snprintf(folder, sizeof folder, "%s/Images/Postcard", root);
    _mkdir(folder);
    snprintf(folder, sizeof folder, "%s/Images/Street", root);
    _mkdir(folder);
    snprintf(folder, sizeof folder, "%s/Images/Lonely", root);
    _mkdir(folder);
    test_decode();
    test_names();
    char settings[1024];
    snprintf(settings, sizeof settings, "%s/full-color-pictures.ini", root);
    test_setting(settings);
    if (failures) fprintf(stderr, "%d full-color picture decode checks failed\n", failures);
    return failures != 0;
}
