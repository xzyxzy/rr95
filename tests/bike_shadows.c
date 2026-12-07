#include "../src/features/bike_shadows.h"
#include "../src/compat/bike_shadows_bridge.h"
#include "../src/settings/settings_schema.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

unsigned char g_abFullBrightPalette[1024];
const unsigned char *rr95_bike_shadow_lut;

void shim_log(const char *format, ...)
{
    (void)format;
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

static RRBikeShadows start(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    if (file) { fputs(text, file); fclose(file); }
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_bike_shadows_startup(store));
    CHECK(rr_settings_close(store) == RR_OK);
    return rr95_bike_shadows_choice();
}

static long luma(const uint8_t *palette, int index)
{
    const uint8_t *c = palette + index * 4;
    return 299L * c[0] + 587L * c[1] + 114L * c[2];
}

static void check_table(const uint8_t *palette)
{
    uint8_t table[256];
    long darkest = -1;
    for (int j = 1; j < 256; ++j)
        if (j != RR_BIKE_SHADOW_SKY && (darkest < 0 || luma(palette, j) < darkest)) darkest = luma(palette, j);
    rr95_bike_shadows_table(palette, table);
    for (int i = 0; i < 256; ++i) {
        long under = luma(palette, i);
        CHECK(table[i] != 0 && table[i] != RR_BIKE_SHADOW_SKY);
        CHECK(luma(palette, table[i]) <= (under > darkest ? under : darkest));
    }
}

static void test_tables(void)
{
    uint8_t palette[1024] = {0};
    for (int i = 0; i < 256; ++i) {
        palette[i * 4] = (uint8_t)i;
        palette[i * 4 + 1] = (uint8_t)(255 - i);
        palette[i * 4 + 2] = (uint8_t)(i * 7);
    }
    palette[0] = palette[1] = palette[2] = 0;
    check_table(palette);
    srand(95);
    for (int round = 0; round < 20; ++round) {
        for (int i = 0; i < 1024; ++i) palette[i] = (uint8_t)rand();
        palette[0] = palette[1] = palette[2] = 0;
        check_table(palette);
    }

    uint8_t gray[1024] = {0}, table[256];
    for (int i = 0; i < 256; ++i) gray[i * 4] = gray[i * 4 + 1] = gray[i * 4 + 2] = (uint8_t)i;
    rr95_bike_shadows_table(gray, table);
    CHECK(table[200] < 200 && table[200] > 80);
    CHECK(table[255] < 255);
    CHECK(table[1] == 1 && table[0] == 1 && table[3] != 3);

}

static void test_quads(const char *path)
{
    for (int i = 0; i < 1024; ++i) g_abFullBrightPalette[i] = (unsigned char)(i * 13);
    g_abFullBrightPalette[0] = g_abFullBrightPalette[1] = g_abFullBrightPalette[2] = 0;
    CHECK(start(path, "[Display]\nbike_shadows = 3do\n") == RR_BIKE_SHADOWS_3DO);
    int affected = 0;
    for (unsigned sprite = 0; sprite < 512; ++sprite) {
        rr95_bike_shadows_quad(1, sprite);
        bool shaded = rr95_bike_shadow_lut != NULL;
        CHECK(shaded == (sprite == 223 || sprite == 224));
        affected += shaded;
        rr95_bike_shadows_quad(0, sprite);
        CHECK(!rr95_bike_shadow_lut);
    }
    CHECK(affected == 2);
    rr95_bike_shadows_quad(1, 224);
    const unsigned char *first = rr95_bike_shadow_lut;
    uint8_t expected[256];
    rr95_bike_shadows_table(g_abFullBrightPalette, expected);
    CHECK(first && !memcmp(first, expected, sizeof expected));
    g_abFullBrightPalette[400] ^= 0xff;
    rr95_bike_shadows_quad(1, 223);
    rr95_bike_shadows_table(g_abFullBrightPalette, expected);
    CHECK(rr95_bike_shadow_lut && !memcmp(rr95_bike_shadow_lut, expected, sizeof expected));

    CHECK(start(path, "[Display]\nbike_shadows = solid\n") == RR_BIKE_SHADOWS_SOLID);
    for (unsigned sprite = 0; sprite < 512; ++sprite) {
        rr95_bike_shadows_quad(1, sprite);
        CHECK(!rr95_bike_shadow_lut);
    }
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "bike-shadows.ini";
    remove(path);
    CHECK(!rr95_bike_shadows_startup(NULL) && !rr95_bike_shadows_select(RR_BIKE_SHADOWS_SOLID));
    CHECK(start(path, "") == RR_BIKE_SHADOWS_3DO);
    CHECK(file_has(path, "[Display]") && file_has(path, "bike_shadows = 3do"));
    CHECK(start(path, "[Display]\nbike_shadows = solid\n") == RR_BIKE_SHADOWS_SOLID);
    CHECK(start(path, "[Display]\nbike_shadows = 3DO ; mine\n") == RR_BIKE_SHADOWS_3DO && file_has(path, "; mine"));
    CHECK(start(path, "[Display]\nbike_shadows = 0\n") == RR_BIKE_SHADOWS_SOLID);
    CHECK(start(path, "[Display]\nbike_shadows = see-through\n") == RR_BIKE_SHADOWS_3DO);
    CHECK(!strcmp(rr95_bike_shadows_word(RR_BIKE_SHADOWS_SOLID), "solid"));
    CHECK(!strcmp(rr95_bike_shadows_word(RR_BIKE_SHADOWS_3DO), "3do"));
    CHECK(!strcmp(rr95_bike_shadows_word(RR_BIKE_SHADOWS_COUNT), ""));

    RRSettings *store = NULL;
    remove(path);
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_bike_shadows_startup(store) && rr95_bike_shadows_choice() == RR_BIKE_SHADOWS_3DO);
    CHECK(rr95_bike_shadows_select(RR_BIKE_SHADOWS_SOLID) && rr95_bike_shadows_choice() == RR_BIKE_SHADOWS_SOLID);
    CHECK(file_has(path, "bike_shadows = solid"));
    CHECK(!rr95_bike_shadows_select(RR_BIKE_SHADOWS_COUNT) && rr95_bike_shadows_choice() == RR_BIKE_SHADOWS_SOLID);
    CHECK(rr95_bike_shadows_select(RR_BIKE_SHADOWS_3DO) && file_has(path, "bike_shadows = 3do"));
    CHECK(rr_settings_close(store) == RR_OK);

    test_tables();
    test_quads(path);
    remove(path);
    puts("Bike shadows: default, saved words, darkening tables and which quads are shaded checked.");
    return failures ? 1 : 0;
}
