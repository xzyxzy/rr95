#include "bike_shadows.h"
#include "../compat/bike_shadows_bridge.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

#include <string.h>

void shim_log(const char *format, ...);

extern unsigned char g_abFullBrightPalette[1024];

static const char *const words[RR_BIKE_SHADOWS_COUNT] = {"solid", "3do"};
static const int tint[3] = {8, 24, 41};
static RRSettings *store;
static RRBikeShadows choice = RR_BIKE_SHADOWS_3DO;
static uint8_t table[256], table_palette[1024];
static bool table_ready;

const char *rr95_bike_shadows_word(RRBikeShadows value)
{
    return value >= 0 && value < RR_BIKE_SHADOWS_COUNT ? words[value] : "";
}

static RRStatus put(RRSettingsKey *key, RRBikeShadows value)
{
    return rr_feature_value_put(key, "RR95BikeShadows", (uint32_t)value, false);
}

bool rr95_bike_shadows_startup(RRSettings *settings)
{
    store = settings;
    choice = RR_BIKE_SHADOWS_3DO;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, "RR95BikeShadows", RR_BIKE_SHADOWS_COUNT, &stored);
    if (found == RR_ERROR_NOT_FOUND) status = put(key, choice);
    else if (found == RR_OK) choice = (RRBikeShadows)stored;
    else shim_log("bike shadows: unreadable setting, using 3do");
    rr_settings_close_key(key);
    if (status == RR_OK) status = rr_settings_flush(settings);
    shim_log("bike shadows: %s", words[choice]);
    return status == RR_OK;
}

RRBikeShadows rr95_bike_shadows_choice(void)
{
    return choice;
}

bool rr95_bike_shadows_select(RRBikeShadows value)
{
    if (!store || value < 0 || value >= RR_BIKE_SHADOWS_COUNT) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put(key, value);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) put(key, choice);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    choice = value;
    shim_log("bike shadows: %s", words[choice]);
    return true;
}

static long luma(const uint8_t *color)
{
    return 299L * color[0] + 587L * color[1] + 114L * color[2];
}

void rr95_bike_shadows_table(const uint8_t palette[1024], uint8_t out[256])
{
    for (int i = 0; i < 256; ++i) {
        const uint8_t *under = palette + i * 4;
        long limit = luma(under), best = -1;
        int target[3], pick = 1;
        for (int k = 0; k < 3; ++k) target[k] = under[k] + tint[k];
        for (int j = 1; j < 256; ++j) {
            const uint8_t *color = palette + j * 4;
            if (j == RR_BIKE_SHADOW_SKY || luma(color) > limit) continue;
            long distance = 0;
            for (int k = 0; k < 3; ++k) {
                long d = 2L * color[k] - target[k];
                distance += d * d;
            }
            if (best < 0 || distance < best) {
                best = distance;
                pick = j;
            }
        }
        if (best < 0) {
            for (int j = 1; j < 256; ++j)
                if (j != RR_BIKE_SHADOW_SKY && luma(palette + j * 4) < luma(palette + pick * 4)) pick = j;
        }
        out[i] = (uint8_t)pick;
    }
}

const uint8_t *rr95_bike_shadows_for(bool skin, unsigned sprite, const uint8_t palette[1024])
{
    if (choice != RR_BIKE_SHADOWS_3DO || !skin || !palette ||
        (sprite != RR_BIKE_SHADOW_COP && sprite != RR_BIKE_SHADOW_RIDER))
        return NULL;
    if (!table_ready || memcmp(table_palette, palette, sizeof table_palette)) {
        memcpy(table_palette, palette, sizeof table_palette);
        rr95_bike_shadows_table(palette, table);
        table_ready = true;
    }
    return table;
}

void rr95_bike_shadows_quad(int skin, unsigned sprite)
{
    rr95_bike_shadow_lut = rr95_bike_shadows_for(skin != 0, sprite, g_abFullBrightPalette);
}
