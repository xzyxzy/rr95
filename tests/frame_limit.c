#include "../src/features/frame_limit.h"
#include "../src/settings/settings_schema.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>

static int failures, fail_flush, warnings;
static bool native_enabled = true;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

bool rr95_native120_enabled(void) { return native_enabled; }
void rr95_native120_configure(bool value) { native_enabled = value; }
void shim_log(const char *format, ...) { (void)format; ++warnings; }
RRStatus __real_rr_settings_flush(RRSettings *settings);
RRStatus __wrap_rr_settings_flush(RRSettings *settings)
{
    if (fail_flush) { --fail_flush; return RR_ERROR_IO; }
    return __real_rr_settings_flush(settings);
}

static RRSettings *start(const char *path, const char *text, bool native)
{
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fputs(text, file); fclose(file); }
    RRSettings *settings = NULL;
    native_enabled = native;
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    CHECK(rr95_frame_limit_startup(settings));
    return settings;
}

static void stored(RRSettings *settings, uint32_t frames, uint8_t native)
{
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) == RR_OK);
    uint32_t cap = 0;
    uint8_t flag = 2;
    RRSettingType type;
    size_t bytes = sizeof cap;
    CHECK(rr_settings_get(key, "RR95FrameLimit", &type, &cap, &bytes) == RR_OK);
    CHECK(type == RR_SETTING_UINT32 && bytes == sizeof cap && cap == frames);
    bytes = sizeof flag;
    CHECK(rr_settings_get(key, "RR95Native120Hz", &type, &flag, &bytes) == RR_OK);
    CHECK(type == RR_SETTING_BINARY && bytes == sizeof flag && flag == native);
    rr_settings_close_key(key);
}

int main(int argc, char **argv)
{
    if (argc > 2) return 2;
    const char *path = argc > 1 ? argv[1] : "frame-limit-test.ini";
    RRSettings *settings = start(path, "[Features]\nnative_120hz = true\n", true);
    CHECK(rr95_frame_limit_choice() == 120);
    CHECK(rr95_frame_limit_physics() == 120 && rr95_frame_limit_presentation(0) == 120);
    CHECK(rr95_frame_limit_presentation(90) == 90);
    CHECK(rr95_frame_limit_select(30) && !native_enabled);
    CHECK(rr95_frame_limit_choice() == 30 && rr95_frame_limit_physics() == 60);
    CHECK(rr95_frame_limit_presentation(0) == 30 && rr95_frame_limit_presentation(90) == 60);
    stored(settings, 30, 0);
    CHECK(rr95_frame_limit_select(60) && !native_enabled);
    CHECK(rr95_frame_limit_choice() == 60 && rr95_frame_limit_physics() == 60);
    CHECK(rr95_frame_limit_select(120) && native_enabled);
    CHECK(!rr95_frame_limit_select(90) && !rr95_frame_limit_select(0) && !rr95_frame_limit_select(144));
    stored(settings, 120, 1);
    fail_flush = 1;
    CHECK(!rr95_frame_limit_select(30));
    CHECK(native_enabled && rr95_frame_limit_choice() == 120);
    stored(settings, 120, 1);
    CHECK(rr_settings_close(settings) == RR_OK);
    settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    stored(settings, 120, 1);
    CHECK(rr_settings_close(settings) == RR_OK);

    settings = start(path, "[Features]\nnative_120hz = false\n", false);
    CHECK(rr95_frame_limit_choice() == 60 && rr95_frame_limit_physics() == 60);
    stored(settings, 60, 0);
    CHECK(rr_settings_close(settings) == RR_OK);
    settings = start(path, "[Features]\nnative_120hz = false\n[Display]\nframe_limit = 120\n", false);
    CHECK(!native_enabled && rr95_frame_limit_choice() == 60);
    CHECK(rr95_frame_limit_presentation(120) == 60);
    stored(settings, 120, 0);
    CHECK(rr_settings_close(settings) == RR_OK);
    settings = start(path, "[Features]\nnative_120hz = true\n[Display]\nframe_limit = 30\n", true);
    CHECK(rr95_frame_limit_physics() == 60 && rr95_frame_limit_presentation(0) == 30);
    CHECK(rr_settings_close(settings) == RR_OK);
    settings = start(path, "[Features]\nnative_120hz = true\nframe_limiter = false\n[Display]\nframe_limit = 30\n", true);
    CHECK(rr95_frame_limit_choice() == 30 && rr95_frame_limit_physics() == 60);
    CHECK(rr95_frame_limit_presentation(0) == 30 && rr95_frame_limit_select(60));
    CHECK(rr_settings_close(settings) == RR_OK);
    int previous_warnings = warnings;
    settings = start(path, "[Features]\nnative_120hz = true\n[Display]\nframe_limit = 90\n", true);
    CHECK(rr95_frame_limit_choice() == 120 && warnings > previous_warnings);
    stored(settings, 120, 1);
    CHECK(rr_settings_close(settings) == RR_OK);
    puts("FPS presets: 30/60/120, old settings, native override, retired switch and atomic rollback checked.");
    return failures ? 1 : 0;
}
