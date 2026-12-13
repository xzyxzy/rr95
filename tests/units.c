#include "../src/features/units.h"
#include "../src/compat/units_bridge.h"
#include "../src/app/display_strings.h"
#include "../src/settings/settings_schema.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static uint32_t saved_choice(RRSettings *settings)
{
    RRSettingsKey *key = NULL;
    uint32_t value = UINT32_MAX;
    size_t size = sizeof value;
    RRSettingType type;
    CHECK(rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) == RR_OK);
    CHECK(rr_settings_get(key, "RR95Units", &type, &value, &size) == RR_OK);
    CHECK(type == RR_SETTING_UINT32 && size == sizeof value);
    rr_settings_close_key(key);
    return value;
}

static void check_mode(RRUnits choice)
{
    CHECK(rr95_units_choice() == choice);
    CHECK(rr95_units_metric(0) == (choice == RR_UNITS_METRIC));
    CHECK(rr95_units_metric(1) == (choice != RR_UNITS_IMPERIAL));
}

int main(int argc, char **argv)
{
    const char *ini = argc > 1 ? argv[1] : "units-test.ini";
    DeleteFileA(ini);
    CHECK(!rr95_units_startup(NULL));
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_units_startup(settings));
    check_mode(RR_UNITS_AUTO);
    CHECK(saved_choice(settings) == RR_UNITS_AUTO);
    for (int choice = RR_UNITS_AUTO; choice < RR_UNITS_COUNT; ++choice) {
        CHECK(rr95_units_select((RRUnits)choice));
        check_mode((RRUnits)choice);
        CHECK(saved_choice(settings) == (uint32_t)choice);
    }
    CHECK(!rr95_units_select((RRUnits)-1));
    CHECK(!rr95_units_select(RR_UNITS_COUNT));
    check_mode(RR_UNITS_IMPERIAL);
    CHECK(rr_settings_close(settings) == RR_OK);
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_units_startup(settings));
    check_mode(RR_UNITS_IMPERIAL);
    HANDLE locked = CreateFileA(ini, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        CHECK(!rr95_units_select(RR_UNITS_METRIC));
        check_mode(RR_UNITS_IMPERIAL);
        CHECK(saved_choice(settings) == RR_UNITS_IMPERIAL);
        CloseHandle(locked);
    }
    CHECK(rr95_units_select(RR_UNITS_AUTO));
    CHECK(rr_settings_close(settings) == RR_OK);
    FILE *file = fopen(ini, "rb");
    CHECK(file != NULL);
    if (file) {
        char content[4096] = {0};
        CHECK(fread(content, 1, sizeof content - 1, file) > 0);
        fclose(file);
        CHECK(strstr(content, "units = auto") && !strstr(content, "unit_selection"));
    }
    file = fopen(ini, "wb");
    CHECK(file != NULL);
    if (file) { fputs("[Language]\nunits = metric\n[Features]\nunit_selection = false\n", file); fclose(file); }
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_units_startup(settings));
    check_mode(RR_UNITS_METRIC);
    CHECK(rr95_units_select(RR_UNITS_IMPERIAL));
    check_mode(RR_UNITS_IMPERIAL);
    CHECK(rr_settings_close(settings) == RR_OK);
    file = fopen(ini, "wb");
    CHECK(file != NULL);
    if (file) { fputs("[Language]\nunits = unknown\n", file); fclose(file); }
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_units_startup(settings));
    check_mode(RR_UNITS_AUTO);
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) == RR_OK);
    uint32_t invalid = 99;
    CHECK(rr_settings_set(key, "RR95Units", RR_SETTING_UINT32, &invalid, sizeof invalid) == RR_OK);
    rr_settings_close_key(key);
    CHECK(rr95_units_startup(settings));
    check_mode(RR_UNITS_AUTO);
    CHECK(saved_choice(settings) == RR_UNITS_AUTO);
    CHECK(rr_settings_close(settings) == RR_OK);

    const uint32_t locales[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    HFONT font = CreateFontA(24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, "Arial Narrow");
    HDC dc = CreateCompatibleDC(NULL);
    CHECK(font && dc);
    if (font && dc) {
        HGDIOBJ previous = SelectObject(dc, font);
        for (unsigned i = 0; i < 6; ++i) {
            rr95_display_locale_loaded(locales[i], (void *)(uintptr_t)1);
            for (int choice = RR_UNITS_AUTO; choice < RR_UNITS_COUNT; ++choice) {
                char *text = rr95_units_name((RRUnits)choice);
                SIZE size;
                CHECK(*text && GetTextExtentPoint32A(dc, text, (int)strlen(text), &size));
                CHECK(size.cx + 4 <= 180 && size.cy + 4 <= 30);
            }
            for (int text = RR_UNITS_MENU; text <= RR_UNITS_ERROR; ++text) CHECK(*rr95_units_text((RRUnitsText)text));
        }
        SelectObject(dc, previous);
    }
    if (dc) DeleteDC(dc);
    if (font) DeleteObject(font);
    DeleteFileA(ini);
    puts("Automatic and forced units, persistence, rollback, retired switch and translated labels checked.");
    return failures ? 1 : 0;
}
