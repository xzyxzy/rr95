#include "odometer.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

void shim_log(const char *format, ...);

static bool show_remaining;
static RRSettings *store;

static RRStatus put(RRSettingsKey *key, bool remaining)
{
    return rr_feature_value_put(key, "RR95Odometer", remaining ? 1u : 0u, false);
}

bool rr95_odometer_startup(RRSettings *settings)
{
    store = settings;
    show_remaining = false;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, "RR95Odometer", 2, &stored);
    if (found == RR_ERROR_NOT_FOUND) status = put(key, false);
    else if (found == RR_OK) show_remaining = stored == 1;
    else shim_log("odometer: unreadable setting, showing distance ridden");
    rr_settings_close_key(key);
    if (status == RR_OK) status = rr_settings_flush(settings);
    shim_log("odometer: distance %s", show_remaining ? "remaining" : "ridden");
    return status == RR_OK;
}

bool rr95_odometer_remaining(void) { return show_remaining; }

bool rr95_odometer_select_remaining(bool value)
{
    if (!store) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put(key, value);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) put(key, show_remaining);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    show_remaining = value;
    shim_log("odometer: distance %s", show_remaining ? "remaining" : "ridden");
    return true;
}

int rr95_distance_remaining_tenths(int remaining, bool metric)
{
    int unit = metric ? RR_DISTANCE_TENTH_KM : RR_DISTANCE_TENTH_MILE;

    if (remaining <= 0) return 0;
    return remaining / unit + (remaining % unit != 0);
}

int rr95_distance_ridden_tenths(int draw_z, bool metric)
{
    int tenths = metric ? ((draw_z >> 5) - 400) / 165 : ((draw_z >> 8) - 50) / 33;
    return tenths > 0 ? tenths : 0;
}

static int ridden;

void rr95_distance_record(int draw_z, int metric) { ridden = rr95_distance_ridden_tenths(draw_z, metric != 0); }

int rr95_distance_ridden(void) { return ridden; }

int rr95_distance_shown(int odometer, int remaining, int metric)
{
    return show_remaining ? rr95_distance_remaining_tenths(remaining, metric != 0) : odometer;
}
