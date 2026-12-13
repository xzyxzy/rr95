#include "../src/settings/display_settings.h"
#include "../src/settings/settings_schema.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static int parse(const char *option, const char *value, RRDisplaySettings *settings, unsigned *mask)
{
    char *argv[] = {"rr95", (char *)option, (char *)value};
    int index = 1;
    return rr_display_parse_option(value ? 3 : 2, argv, &index, settings, mask);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "display-test.ini";
    RRDisplaySettings defaults, overrides;
    rr_display_defaults(&defaults);
    CHECK(defaults.window.width == 1280 && defaults.window.height == 960);
    CHECK(defaults.window.fullscreen && defaults.window.monitor == 0 && !defaults.integer_scaling);
    unsigned mask = 0;
    rr_display_defaults(&overrides);
    CHECK(parse("--window-size", "1000x700", &overrides, &mask) == 1);
    CHECK(parse("--fullscreen", NULL, &overrides, &mask) == 1);
    CHECK(parse("--monitor", "2", &overrides, &mask) == 1);
    CHECK(parse("--no-integer-scaling", NULL, &overrides, &mask) == 1);
    rr_display_override(&defaults, &overrides, mask);
    CHECK(defaults.window.width == 1000 && defaults.window.height == 700);
    CHECK(defaults.window.fullscreen && defaults.window.monitor == 2 && !defaults.integer_scaling);
    CHECK(parse("--windowed", NULL, &overrides, &mask) == 1);
    CHECK(parse("--integer-scaling", NULL, &overrides, &mask) == 1);
    rr_display_override(&defaults, &overrides, mask);
    CHECK(!defaults.window.fullscreen && defaults.integer_scaling);
    const char *bad[] = {"", "-640x480", "+640x480", "640", "640x", "640x480junk", "319x240",
                         "320x239", "16385x480", "99999999999999999999x480", " 640x480", "640x-480"};
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        CHECK(parse("--window-size", bad[i], &overrides, &mask) == -1);
    CHECK(parse("--window-size", NULL, &overrides, &mask) == -1);
    CHECK(parse("--monitor", "256", &overrides, &mask) == -1);
    CHECK(parse("--monitor", "-1", &overrides, &mask) == -1);
    CHECK(parse("--monitor", "1x", &overrides, &mask) == -1);
    CHECK(parse("--monitor", NULL, &overrides, &mask) == -1);
    CHECK(parse("--other", NULL, &overrides, &mask) == 0);
    CHECK(parse("--window-size", "320X240", &overrides, &mask) == 1);

    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (!file) return 1;
    fputs("; keep this comment\n[Display]\nwindow_mode = borderless\nwindow_width = 900\n"
          "window_height = 650\nfullscreen_monitor = 3\ninteger_scaling = off\n"
          "high_res_races = false\ninset_view = true\nunknown_display = kept\n", file);
    fclose(file);
    RRSettings *store = NULL;
    bool default_size = true;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_display_load_initial(store, &defaults, &default_size) == RR_OK && !default_size);
    CHECK(defaults.window.width == 900 && defaults.window.height == 650 && defaults.window.fullscreen);
    CHECK(defaults.window.monitor == 3 && !defaults.integer_scaling);
    overrides = defaults;
    overrides.window.fullscreen = false;
    rr_display_override(&defaults, &overrides, RR_DISPLAY_MODE);
    rr_settings_discard(store);
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_display_load(store, &defaults) == RR_OK && defaults.window.fullscreen);
    defaults.window.width = 1280;
    CHECK(rr_display_save(store, &defaults) == RR_OK);
    CHECK(rr_settings_close(store) == RR_OK);
    char contents[8192] = {0};
    file = fopen(path, "rb");
    CHECK(file != NULL);
    if (file) { CHECK(fread(contents, 1, sizeof contents - 1, file) > 0); fclose(file); }
    CHECK(strstr(contents, "; keep this comment") != NULL);
    CHECK(strstr(contents, "unknown_display = kept") != NULL);
    CHECK(strstr(contents, "high_res_races = false") != NULL);
    CHECK(strstr(contents, "inset_view = true") != NULL);
    CHECK(strstr(contents, "window_width = 1280") != NULL);
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_display_load(store, &defaults) == RR_OK && defaults.window.width == 1280);
    defaults.integer_scaling = true;
    CHECK(rr_display_save(store, &defaults) == RR_OK);
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_display_load(store, &defaults) == RR_OK && defaults.integer_scaling);
    defaults.window.width = 319;
    CHECK(rr_display_save(store, &defaults) == RR_ERROR_ARGUMENT);
    rr_settings_discard(store);

    file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fputs("[Display]\nwindow_width = -10\nwindow_height = 999999\nwindow_mode = invalid\n", file); fclose(file); }
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_display_load(store, &defaults) == RR_OK);
    CHECK(defaults.window.width == 320 && defaults.window.height == 16384 && defaults.window.fullscreen);
    CHECK(!defaults.integer_scaling && defaults.window.monitor == 0);
    CHECK(rr_settings_warning_count(store) >= 3);
    CHECK(rr_settings_close(store) == RR_OK);

    file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fputs("[Display]\nwindow_mode = windowed\n", file); fclose(file); }
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_display_load_initial(store, &defaults, &default_size) == RR_OK && default_size);
    CHECK(!defaults.window.fullscreen && defaults.window.width == 1280 && defaults.window.height == 960);
    CHECK(rr_display_load_initial(store, &defaults, &default_size) == RR_OK && !default_size);
    rr_settings_discard(store);

    file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fputs("[Display]\nwindow_width = 960\nwindow_height = 720\n", file); fclose(file); }
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_display_load_initial(store, &defaults, &default_size) == RR_OK && !default_size);
    CHECK(defaults.window.fullscreen && defaults.window.width == 960 && defaults.window.height == 720);
    rr_settings_discard(store);

    file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fputs("[Display]\nwindow_width = 900\n", file); fclose(file); }
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_display_load_initial(store, &defaults, &default_size) == RR_OK && !default_size);
    CHECK(defaults.window.width == 900 && defaults.window.height == 960);
    rr_settings_discard(store);

    remove(path);
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_display_load_initial(store, &defaults, &default_size) == RR_OK && default_size);
    CHECK(defaults.window.fullscreen && defaults.window.width == 1280 && defaults.window.height == 960);
    rr_display_defaults(&overrides);
    mask = 0;
    CHECK(parse("--windowed", NULL, &overrides, &mask) == 1);
    CHECK(parse("--window-size", "960x720", &overrides, &mask) == 1);
    rr_display_override(&defaults, &overrides, mask);
    CHECK(!defaults.window.fullscreen && defaults.window.width == 960 && defaults.window.height == 720);
    CHECK(rr_display_load(store, &defaults) == RR_OK && defaults.window.fullscreen);
    CHECK(defaults.window.width == 1280 && defaults.window.height == 960);
    CHECK(rr_settings_close(store) == RR_OK);
    remove(path);
    puts("Display settings, validation, persistence and launch overrides checked.");
    return failures ? 1 : 0;
}
