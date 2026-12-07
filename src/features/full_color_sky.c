#include "full_color_sky.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

void shim_log(const char *format, ...);

enum { SLOTS = 3, MAX_SIDE = 4096, MAX_CLOUDS = 128 };

typedef struct Slot {
    const void *surface;
    bool used, shown;
    uint64_t serial;
    RRRaceSky sky;
    uint8_t *written;
    size_t capacity;
    RRRaceSkyCloud clouds[MAX_CLOUDS];
} Slot;

static bool enabled = true;
static const char *const filter_words[RR_SKY_FILTER_COUNT] = {"smooth", "crisp"};
static RRSkyFilter filter = RR_SKY_FILTER_SMOOTH;
static RRSettings *filter_store;
static uint8_t *horizon;
static uint16_t *open_rows;
static int horizon_width, horizon_height;
static bool horizon_open;
static uint64_t generation, serial;
static Slot slots[SLOTS];
static RRRaceSkyGradient gradient;

bool rr95_sky_startup(RRSettings *settings)
{
    enabled = true;
    rr95_sky_reset();
    bool ok = rr_feature_flag_load_default(settings, "RR95FullColorSky", true, &enabled);
    shim_log("full-color sky: %s", enabled ? "on" : "off, the sky stays in the race palette");
    return ok;
}

bool rr95_sky_enabled(void)
{
    return enabled;
}

const char *rr95_sky_filter_word(RRSkyFilter value)
{
    return value >= 0 && value < RR_SKY_FILTER_COUNT ? filter_words[value] : "";
}

static RRStatus put_filter(RRSettingsKey *key, RRSkyFilter value)
{
    return rr_feature_value_put(key, "RR95SkyFilter", (uint32_t)value, false);
}

bool rr95_sky_filter_startup(RRSettings *settings)
{
    filter_store = settings;
    filter = RR_SKY_FILTER_SMOOTH;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, "RR95SkyFilter", RR_SKY_FILTER_COUNT, &stored);
    if (found == RR_ERROR_NOT_FOUND) status = put_filter(key, filter);
    else if (found == RR_OK) filter = (RRSkyFilter)stored;
    else shim_log("sky filter: unreadable setting, using smooth");
    rr_settings_close_key(key);
    if (status == RR_OK) status = rr_settings_flush(settings);
    shim_log("sky filter: %s", filter_words[filter]);
    return status == RR_OK;
}

RRSkyFilter rr95_sky_filter_choice(void)
{
    return filter;
}

bool rr95_sky_filter_select(RRSkyFilter value)
{
    if (!filter_store || value < 0 || value >= RR_SKY_FILTER_COUNT) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(filter_store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put_filter(key, value);
    if (status == RR_OK) status = rr_settings_flush(filter_store);
    if (status != RR_OK) put_filter(key, filter);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    filter = value;
    shim_log("sky filter: %s", filter_words[filter]);
    return true;
}

void rr95_sky_reset(void)
{
    for (int i = 0; i < SLOTS; ++i) {
        slots[i].used = slots[i].shown = false;
        slots[i].surface = NULL;
    }
}

void rr95_sky_set_gradient(const RRRaceSkyGradient *value)
{
    gradient = value ? *value : (RRRaceSkyGradient){0};
}

const RRRaceSkyGradient *rr95_sky_current_gradient(void)
{
    return &gradient;
}

void rr95_sky_horizon(const uint8_t *pixels, int width, int height, const short *skyline, int limit)
{
    rr95_sky_reset();
    horizon_width = horizon_height = 0;
    horizon_open = false;
    if (!pixels || width <= 0 || height <= 0 || width > MAX_SIDE || height > MAX_SIDE) return;
    uint8_t *copy = realloc(horizon, (size_t)width * height);
    if (!copy) return;
    horizon = copy;
    uint16_t *rows = realloc(open_rows, (size_t)width * sizeof *rows);
    if (!rows) return;
    open_rows = rows;
    memcpy(horizon, pixels, (size_t)width * height);
    for (int x = 0; skyline && x < width; ++x) {
        int row = skyline[x] < limit ? skyline[x] : limit;
        open_rows[x] = (uint16_t)(row < 0 ? 0 : row > height ? height : row);
    }
    horizon_open = skyline != NULL;
    horizon_width = width;
    horizon_height = height;
    generation++;
}

bool rr95_sky_ready(void)
{
    return enabled && horizon_width > 0;
}

static Slot *slot_for(const void *surface)
{
    Slot *oldest = &slots[0];
    for (int i = 0; i < SLOTS; ++i)
        if (slots[i].used && slots[i].surface == surface) return &slots[i];
    for (int i = 0; i < SLOTS; ++i) {
        if (!slots[i].used) return &slots[i];
        if (slots[i].serial < oldest->serial) oldest = &slots[i];
    }
    return oldest;
}

bool rr95_sky_record(const RRSkyBand *band, const RRRaceSkyCloud *clouds, int count, const RRRaceSkyArt *art,
                     int art_count, uint64_t art_generation)
{
    if (!rr95_sky_ready() || !band || !band->surface || !band->bits || band->width <= 0 || band->rows <= 0 ||
        band->x < 0 || band->y < 0 || band->width > MAX_SIDE || band->rows > horizon_height)
        return false;
    Slot *slot = slot_for(band->surface);
    slot->used = slot->shown = false;
    size_t need = band->by_tag ? 0 : (size_t)band->width * band->rows;
    if (slot->capacity < need) {
        uint8_t *grown = realloc(slot->written, need);
        if (!grown) return false;
        slot->written = grown;
        slot->capacity = need;
    }
    for (int y = 0; need && y < band->rows; ++y)
        memcpy(slot->written + (size_t)y * band->width, band->bits + (ptrdiff_t)(band->y + y) * band->pitch + band->x,
               (size_t)band->width);
    if (!horizon_open || count < 0 || !clouds || !art || art_count <= 0) count = 0;
    if (count > MAX_CLOUDS) count = MAX_CLOUDS;
    if (count) memcpy(slot->clouds, clouds, (size_t)count * sizeof *clouds);
    slot->sky = (RRRaceSky){band->x, band->y, (uint32_t)band->width, (uint32_t)band->rows, need ? slot->written : NULL,
                            (uint32_t)band->width, horizon, horizon_open ? open_rows : NULL, (uint32_t)horizon_width,
                            (uint32_t)horizon_height, generation, band->pan, count ? art : NULL,
                            count ? (uint32_t)art_count : 0, art_generation, {255, 255, 255, 255},
                            slot->clouds, (uint32_t)count, gradient, band->by_tag,
                            filter == RR_SKY_FILTER_CRISP};
    slot->surface = band->surface;
    slot->serial = ++serial;
    slot->used = true;
    return true;
}

const RRRaceSky *rr95_sky_presented(const void *surface, RRColor tint)
{
    if (!enabled || !surface) return NULL;
    Slot *match = NULL;
    for (int i = 0; i < SLOTS; ++i) {
        if (!slots[i].used) continue;
        if (slots[i].surface == surface) match = &slots[i];
        else if (slots[i].shown) slots[i].used = slots[i].shown = false;
    }
    if (!match) return NULL;
    match->shown = true;
    match->sky.art_tint = tint;
    return &match->sky;
}
