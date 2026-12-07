#include "../src/features/bike_colors.h"
#include "../src/app/display_strings.h"
#include "../src/settings/settings_schema.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "../src/game/SKINTAB.H"

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
void shim_log(const char *format, ...) { (void)format; }

static uint8_t original[sizeof g_abRiderSkinRemap], fixed[sizeof g_abRiderSkinRemap];

static uint32_t hash(const void *data, size_t bytes)
{
    const uint8_t *p = data;
    uint32_t value = 0x811c9dc5u;
    while (bytes--) value = (value ^ *p++) * 0x01000193u;
    return value;
}

static void set_value(RRSettings *store, RRSettingType type, const void *data, size_t bytes)
{
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    CHECK(rr_settings_set(key, "RR95BikeColors", type, data, bytes) == RR_OK);
    rr_settings_close_key(key);
}

static void set_choice(RRSettings *store, uint32_t choice)
{
    uint8_t bytes[4] = {(uint8_t)choice, (uint8_t)(choice >> 8), 0, 0};
    set_value(store, RR_SETTING_UINT32, bytes, sizeof bytes);
}

static uint32_t saved(RRSettings *store)
{
    RRSettingsKey *key = NULL;
    uint8_t bytes[4] = {255, 255, 255, 255};
    size_t size = sizeof bytes;
    RRSettingType type = RR_SETTING_STRING;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, false, &key) == RR_OK);
    CHECK(rr_settings_get(key, "RR95BikeColors", &type, bytes, &size) == RR_OK);
    CHECK(type == RR_SETTING_UINT32 && size == 4);
    rr_settings_close_key(key);
    return bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static bool showing(RRBikeColors choice)
{
    if (choice == RR_BIKE_COLORS_SATURN) return !memcmp(g_abRiderSkinRemap, rr95_saturn_bike_colors, sizeof original);
    return !memcmp(g_abRiderSkinRemap, choice == RR_BIKE_COLORS_FIXED ? fixed : original, sizeof original);
}

static void write_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fputs(text, file); fclose(file); }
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

static void test_tables(void)
{
    CHECK(hash(original, sizeof original) == 0x6c2053f7u);
    CHECK(hash(rr95_saturn_bike_colors, sizeof original) == 0x1dafce56u);
    for (unsigned row = 0; row < 15; ++row) {
        unsigned source = row < 5 ? row + 5 : row < 10 ? row - 5 : row;
        CHECK(!memcmp(fixed + row * 256, original + source * 256, 256));
        CHECK(rr95_saturn_bike_colors[row][0] == 0 && rr95_saturn_bike_colors[row][1] == 1);
        for (unsigned pixel = 0; pixel < 256; ++pixel) {
            bool shared = true;
            for (unsigned other = 1; other < 15 && shared; ++other)
                shared = original[other * 256 + pixel] == original[pixel];
            if (shared) CHECK(rr95_saturn_bike_colors[row][pixel] == original[pixel]);
        }
    }
}

static void test_text(void)
{
    const uint32_t locales[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    for (unsigned i = 0; i < 6; ++i) {
        rr95_display_locale_loaded(locales[i], (void *)(uintptr_t)1);
        CHECK(rr_display_language() == i);
        for (int text = RR_BIKE_COLORS_ROW; text <= RR_BIKE_COLORS_ERROR; ++text) {
            const char *value = rr95_bike_colors_text((RRBikeColorsText)text, 0);
            CHECK(*value && strlen(value) <= 80 && !strchr(value, '\n'));
        }
        for (int choice = 0; choice < RR_BIKE_COLORS_COUNT; ++choice)
            CHECK(*rr95_bike_colors_text(RR_BIKE_COLORS_NAME, (RRBikeColors)choice));
        CHECK(!*rr95_bike_colors_text(RR_BIKE_COLORS_NAME, RR_BIKE_COLORS_COUNT));
    }
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    CHECK(!strcmp(rr95_bike_colors_text(RR_BIKE_COLORS_ROW, 0), "Bike Colors"));
    CHECK(!strcmp(rr95_bike_colors_text(RR_BIKE_COLORS_NAME, RR_BIKE_COLORS_FIXED), "Fixed (Like 3DO)"));
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "bike-colors-test.ini";
    memcpy(original, g_abRiderSkinRemap, sizeof original);
    memcpy(fixed, original + 1280, 1280);
    memcpy(fixed + 1280, original, 1280);
    memcpy(fixed + 2560, original + 2560, 1280);
    test_tables();
    test_text();
    CHECK(!rr95_bike_colors_startup(NULL));
    CHECK(rr95_bike_colors_available() && showing(RR_BIKE_COLORS_ORIGINAL));
    CHECK(!rr95_bike_colors_select(RR_BIKE_COLORS_FIXED) && showing(RR_BIKE_COLORS_ORIGINAL));

    remove(path);
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_bike_colors_startup(store));
    CHECK(saved(store) == RR_BIKE_COLORS_ORIGINAL && showing(RR_BIKE_COLORS_ORIGINAL));
    CHECK(rr95_bike_colors_choice() == RR_BIKE_COLORS_ORIGINAL);
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(file_has(path, "bike_colors = original"));

    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_bike_colors_startup(store));
    for (unsigned round = 0; round < 3; ++round) {
        for (int choice = RR_BIKE_COLORS_COUNT - 1; choice >= 0; --choice) {
            CHECK(rr95_bike_colors_select((RRBikeColors)choice));
            CHECK(rr95_bike_colors_choice() == (RRBikeColors)choice && showing((RRBikeColors)choice));
            CHECK(saved(store) == (uint32_t)choice);
        }
    }
    CHECK(!rr95_bike_colors_select(RR_BIKE_COLORS_COUNT) && showing(RR_BIKE_COLORS_ORIGINAL));
    CHECK(!rr95_bike_colors_select((RRBikeColors)-1) && showing(RR_BIKE_COLORS_ORIGINAL));
    CHECK(rr95_bike_colors_select(RR_BIKE_COLORS_SATURN));
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(file_has(path, "bike_colors = saturn"));

    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_bike_colors_startup(store) && showing(RR_BIKE_COLORS_SATURN));
    for (int choice = 0; choice < RR_BIKE_COLORS_COUNT; ++choice) {
        set_choice(store, (uint32_t)choice);
        CHECK(rr95_bike_colors_startup(store) && showing((RRBikeColors)choice));
        CHECK(rr95_bike_colors_startup(store) && showing((RRBikeColors)choice));
    }

    set_choice(store, RR_BIKE_COLORS_FIXED);
    CHECK(rr95_bike_colors_startup(store) && showing(RR_BIKE_COLORS_FIXED));
    HANDLE locked = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        CHECK(!rr95_bike_colors_select(RR_BIKE_COLORS_SATURN));
        CHECK(showing(RR_BIKE_COLORS_FIXED) && rr95_bike_colors_choice() == RR_BIKE_COLORS_FIXED);
        CHECK(saved(store) == RR_BIKE_COLORS_FIXED);
        CloseHandle(locked);
    }
    CHECK(rr95_bike_colors_select(RR_BIKE_COLORS_SATURN) && showing(RR_BIKE_COLORS_SATURN));

    const uint8_t bad[] = {3, 0, 0, 0}, wide[] = {1, 1, 0, 0};
    set_value(store, RR_SETTING_UINT32, bad, 4);
    CHECK(rr95_bike_colors_startup(store) && showing(RR_BIKE_COLORS_ORIGINAL));
    set_value(store, RR_SETTING_UINT32, wide, 4);
    CHECK(rr95_bike_colors_startup(store) && showing(RR_BIKE_COLORS_ORIGINAL));
    set_value(store, RR_SETTING_STRING, "saturn", 7);
    CHECK(rr95_bike_colors_startup(store) && showing(RR_BIKE_COLORS_ORIGINAL));
    set_value(store, RR_SETTING_BINARY, bad, 1);
    CHECK(rr95_bike_colors_startup(store) && showing(RR_BIKE_COLORS_ORIGINAL));
    CHECK(rr95_bike_colors_choice() == RR_BIKE_COLORS_ORIGINAL);
    CHECK(rr_settings_close(store) == RR_OK);

    const char *const files[][2] = {
        {"[Features]\nbike_colors = fixed ; keep this note\n", "fixed"},
        {"[Features]\nbike_colors = SATURN\n", "saturn"},
        {"[Features]\nbike_colors = original\n", "original"},
        {"[Features]\nbike_colors = purple\n", NULL},
        {"[Features]\n; no bike colors yet\n", "original"},
    };
    for (unsigned i = 0; i < sizeof files / sizeof files[0]; ++i) {
        write_text(path, files[i][0]);
        CHECK(rr_settings_open(path, &store) == RR_OK);
        CHECK(rr95_bike_colors_startup(store));
        RRBikeColors expected = !files[i][1] || !strcmp(files[i][1], "original") ? RR_BIKE_COLORS_ORIGINAL
                              : !strcmp(files[i][1], "fixed") ? RR_BIKE_COLORS_FIXED : RR_BIKE_COLORS_SATURN;
        CHECK(showing(expected) && rr95_bike_colors_choice() == expected);
        CHECK(rr_settings_close(store) == RR_OK);
        if (i == 0) CHECK(file_has(path, "; keep this note"));
    }

    write_text(path, "[Features]\n; no bike colors yet\n");
    CHECK(rr_settings_open(path, &store) == RR_OK);
    locked = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        CHECK(!rr95_bike_colors_startup(store) && showing(RR_BIKE_COLORS_ORIGINAL));
        CloseHandle(locked);
    }
    rr_settings_discard(store);
    remove(path);
    puts("Bike colors: original, fixed and Saturn tables, menu selection, persistence and failed saves checked.");
    return failures ? 1 : 0;
}
