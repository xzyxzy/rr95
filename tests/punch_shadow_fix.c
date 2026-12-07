#include "../src/features/punch_shadow_fix.h"
#include "../src/settings/feature_flags.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

void shim_log(const char *format, ...) { (void)format; }

enum { SHADOW = 0x56, MAX_W = 118, MAX_H = 168 };

static unsigned char image[MAX_W * MAX_H + 64];
static unsigned char original[sizeof image];

static unsigned char strip_pixel(int x, int y) { return (x * 7 + y * 3) % 5 ? SHADOW : 0; }

static void build(int w, int h, int cw, int ch)
{
    int x, y;
    memset(image, 0, sizeof image);
    for (y = h - ch; y < h; ++y)
        for (x = 0; x < cw; ++x) image[y * w + x] = strip_pixel(x, y - (h - ch));
    image[w - 1] = SHADOW;
    image[w - 2] = SHADOW;
    image[w * 2 - 1] = SHADOW;
    memset(image + w * h, 0xa5, sizeof image - (size_t)(w * h));
    memcpy(original, image, sizeof image);
}

static bool settings_load(const char *path, int value)
{
    RRSettings *settings = NULL;
    bool ok = rr_settings_open(path, &settings) == RR_OK;
    if (ok && value >= 0) ok = rr_feature_flag_save(settings, "RR95PunchShadowFix", value != 0);
    ok = ok && rr95_punch_shadow_fix_startup(settings);
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok;
}

static void crop(int w, int h, int cw, int ch)
{
    unsigned char width = (unsigned char)w, height = (unsigned char)h;
    int x, y;
    build(w, h, cw, ch);
    CHECK(rr95_punch_shadow_fix(image, &width, &height));
    CHECK(width == cw && height == ch);
    for (y = 0; y < ch; ++y)
        for (x = 0; x < cw; ++x) CHECK(image[y * cw + x] == strip_pixel(x, y));
    CHECK(!memcmp(image + w * h, original + w * h, sizeof image - (size_t)(w * h)));
}

static void refused(int w, int h, int cw, int ch, void (*spoil)(int w, int h))
{
    unsigned char width = (unsigned char)w, height = (unsigned char)h;
    build(w, h, cw, ch);
    if (spoil) spoil(w, h);
    memcpy(original, image, sizeof image);
    CHECK(!rr95_punch_shadow_fix(image, &width, &height));
    CHECK(width == w && height == h);
    CHECK(!memcmp(image, original, sizeof image));
}

static void foreign_index(int w, int h) { image[(h - 1) * w + 1] = 0x57; }
static void empty_strip(int w, int h) { memset(image + (h - 6) * w, 0, (size_t)(6 * w)); }
static void shadow_above(int w, int h) { memset(image + (h / 2) * w, SHADOW, (size_t)w); }

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "punch-shadow-fix.ini";
    unsigned char width = 118, height = 168;

    remove(path);
    CHECK(settings_load(path, -1) && rr95_punch_shadow_fix_enabled());

    crop(118, 168, 64, 12);
    crop(59, 84, 32, 6);

    refused(118, 167, 64, 12, NULL);
    refused(117, 168, 64, 12, NULL);
    refused(64, 12, 64, 12, NULL);
    refused(50, 14, 50, 14, NULL);
    refused(118, 168, 64, 12, foreign_index);
    refused(59, 84, 32, 6, foreign_index);
    refused(118, 168, 64, 12, empty_strip);
    refused(59, 84, 32, 6, empty_strip);
    refused(118, 168, 64, 12, shadow_above);
    refused(59, 84, 32, 6, shadow_above);
    CHECK(!rr95_punch_shadow_fix(NULL, &width, &height));
    CHECK(width == 118 && height == 168);

    CHECK(settings_load(path, 0) && !rr95_punch_shadow_fix_enabled());
    refused(118, 168, 64, 12, NULL);
    refused(59, 84, 32, 6, NULL);
    CHECK(settings_load(path, -1) && !rr95_punch_shadow_fix_enabled());

    CHECK(settings_load(path, 1) && rr95_punch_shadow_fix_enabled());
    crop(118, 168, 64, 12);

    remove(path);
    if (!failures) puts("punch_shadow_fix: all checks passed");
    return failures != 0;
}
