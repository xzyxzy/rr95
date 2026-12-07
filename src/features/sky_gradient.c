#include "sky_gradient.h"
#include "full_color_sky.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

#include <ctype.h>
#include <stddef.h>
#include <string.h>

void shim_log(const char *format, ...);

enum { MAX_ROWS = 1024 };

typedef struct Course {
    const char *name;
    uint32_t rows, reach;
    const RRColor *stops;
} Course;

static const char *const words[RR_SKY_STYLE_COUNT] = {"flat", "saturn"};
static const RRColor reference = {147, 175, 255, 255};
static const RRColor saturn[RR_SKY_GRADIENT_STOPS] = {
    {123, 173, 197, 255}, {126, 173, 197, 255}, {136, 173, 199, 255}, {146, 181, 206, 255}, {156, 183, 207, 255},
    {166, 189, 214, 255}, {176, 195, 216, 255}, {186, 197, 222, 255}, {196, 205, 222, 255},
};
static const RRColor saturn_sierra[RR_SKY_GRADIENT_STOPS] = {
    {128, 173, 197, 255}, {136, 173, 199, 255}, {145, 180, 206, 255}, {153, 181, 206, 255}, {162, 189, 213, 255},
    {170, 190, 214, 255}, {179, 197, 218, 255}, {187, 198, 222, 255}, {196, 205, 222, 255},
};
static const Course courses[] = {
    {"CITY", 108, 274, saturn},
    {"NAPA", 77, 289, saturn},
    {"PCH", 84, 283, saturn},
    {"PENIN", 85, 294, saturn},
    {"SIERRA", 83, 283, saturn_sierra},
};
static const Course fallback = {"", 80, 283, saturn};

static RRSettings *store;
static RRSkyStyle choice = RR_SKY_FLAT;

const char *rr95_sky_style_word(RRSkyStyle style)
{
    return style >= 0 && style < RR_SKY_STYLE_COUNT ? words[style] : "";
}

static RRStatus put(RRSettingsKey *key, RRSkyStyle style)
{
    return rr_feature_value_put(key, "RR95Sky", (uint32_t)style, false);
}

bool rr95_sky_style_startup(RRSettings *settings)
{
    store = settings;
    choice = RR_SKY_FLAT;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, "RR95Sky", RR_SKY_STYLE_COUNT, &stored);
    if (found == RR_ERROR_NOT_FOUND) status = put(key, choice);
    else if (found == RR_OK) choice = (RRSkyStyle)stored;
    else shim_log("sky: unreadable setting, using the flat sky");
    rr_settings_close_key(key);
    if (status == RR_OK) status = rr_settings_flush(settings);
    shim_log("sky: %s%s", words[choice],
             choice == RR_SKY_SATURN && !rr95_sky_enabled() ? ", flat while full_color_sky is off" : "");
    return status == RR_OK;
}

RRSkyStyle rr95_sky_style_choice(void)
{
    return choice;
}

bool rr95_sky_style_available(RRSkyStyle style)
{
    return style == RR_SKY_FLAT || (style == RR_SKY_SATURN && rr95_sky_enabled());
}

bool rr95_sky_style_select(RRSkyStyle style)
{
    if (!store || style < 0 || style >= RR_SKY_STYLE_COUNT || !rr95_sky_style_available(style)) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put(key, style);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) put(key, choice);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    choice = style;
    shim_log("sky: %s", words[choice]);
    return true;
}

static bool same_name(const char *a, const char *b, size_t length)
{
    for (size_t i = 0; i < length; ++i)
        if (toupper((unsigned char)a[i]) != toupper((unsigned char)b[i])) return false;
    return !b[length];
}

bool rr95_sky_gradient_for(const char *horizon_path, uint32_t depth, RRRaceSkyGradient *out)
{
    if (!out) return false;
    const char *base = horizon_path ? horizon_path : "";
    for (const char *p = base; *p; ++p)
        if (*p == '/' || *p == '\\') base = p + 1;
    const char *dot = strrchr(base, '.');
    size_t length = dot ? (size_t)(dot - base) : strlen(base);
    const Course *course = &fallback;
    for (size_t i = 0; i < sizeof courses / sizeof *courses; ++i)
        if (same_name(base, courses[i].name, length) ||
            (length > 1 && toupper((unsigned char)base[0]) == 'L' && same_name(base + 1, courses[i].name, length - 1)))
            course = &courses[i];
    uint32_t skyline = depth ? depth : course->rows;
    uint32_t rows = (skyline * course->reach + 128) / 256;
    *out = (RRRaceSkyGradient){rows < MAX_ROWS ? rows : MAX_ROWS, RR_SKY_INDEX, {{0}}, reference};
    memcpy(out->stops, course->stops, sizeof out->stops);
    return course != &fallback;
}

uint32_t rr95_sky_gradient_depth(const unsigned char *pixels, int width, int height, uint8_t index)
{
    uint32_t counts[MAX_ROWS + 1] = {0};
    if (!pixels || width <= 0 || height <= 0 || height > MAX_ROWS) return 0;
    for (int x = 0; x < width; ++x) {
        int y = height - 1;
        while (y >= 0 && pixels[(size_t)y * width + x] != index) --y;
        ++counts[y + 1];
    }
    uint32_t seen = 0, wanted = (uint32_t)width / 10;
    for (int row = 0; row <= height; ++row) {
        seen += counts[row];
        if (seen > wanted) return (uint32_t)row;
    }
    return 0;
}
