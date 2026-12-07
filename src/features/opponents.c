#include <stdint.h>

#include "opponents.h"
#include "opponents_grid.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

void shim_log(const char *format, ...);

static RRSettings *store;
static int opponents = RR_OPPONENTS_STOCK, start_place = RR_START_ORIGINAL;
static bool enabled = true;

static RRStatus put(RRSettingsKey *key, const char *name, int value)
{
    return rr_feature_value_put(key, name, (uint32_t)value & 0xffff, false);
}

static RRStatus load(RRSettingsKey *key, const char *name, int fallback, int high, int *value)
{
    uint8_t bytes[4] = {0};
    size_t size = sizeof bytes;
    RRSettingType type;
    RRStatus found = rr_settings_get(key, name, &type, bytes, &size);
    *value = fallback;
    if (found == RR_ERROR_NOT_FOUND) return put(key, name, fallback);
    int number = bytes[0] | bytes[1] << 8;
    if (found == RR_OK && size == 4 && (type == RR_SETTING_UINT32 || type == RR_SETTING_BINARY) &&
        !bytes[2] && !bytes[3] && number <= high)
        *value = number;
    else shim_log("opponents: unreadable %s, using %d", name, fallback);
    return RR_OK;
}

static RRStatus load_flag(RRSettingsKey *key, bool *value)
{
    uint8_t flag = 1;
    RRStatus found = rr_feature_flag_read(key, "RR95OpponentOptions", &flag);
    if (found == RR_ERROR_NOT_FOUND) {
        flag = 1;
        found = rr_feature_value_put(key, "RR95OpponentOptions", flag, true);
    } else if (found != RR_OK) {
        shim_log("opponents: unreadable RR95OpponentOptions, the rows stay on");
        flag = 1;
        found = RR_OK;
    }
    *value = flag != 0;
    return found;
}

bool rr95_opponents_startup(RRSettings *settings)
{
    store = settings;
    opponents = RR_OPPONENTS_STOCK;
    start_place = RR_START_ORIGINAL;
    enabled = true;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = load_flag(key, &enabled);
    if (status == RR_OK) status = load(key, "RR95Opponents", RR_OPPONENTS_STOCK, RR_OPPONENTS_MAX, &opponents);
    if (status == RR_OK) status = load(key, "RR95StartPosition", RR_START_ORIGINAL, RR_OPPONENTS_MAX + 1, &start_place);
    start_place = rr_opponents_start(start_place, opponents);
    rr_settings_close_key(key);
    if (status != RR_OK || rr_settings_flush(settings) != RR_OK) return false;
    shim_log("opponents: %d computer riders, start %s%d%s", opponents, start_place ? "place " : "original ",
             start_place, enabled ? "" : ", options off so races keep the original field");
    return true;
}

bool rr95_opponents_enabled(void) { return enabled; }

const char *rr95_opponents_original_reason(bool network, int game_mode)
{
    if (!enabled) return "opponent options off";
    if (network) return "network race";
    if (game_mode != RR95_MODE_THRASH && game_mode != RR95_MODE_BIG_GAME) return "game mode";
    return NULL;
}

int rr95_opponents_choice(void) { return opponents; }
int rr95_opponents_start_choice(void) { return start_place; }

static bool save(int count, int start)
{
    if (!store) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put(key, "RR95Opponents", count);
    if (status == RR_OK) status = put(key, "RR95StartPosition", start);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) {
        put(key, "RR95Opponents", opponents);
        put(key, "RR95StartPosition", start_place);
        rr_settings_close_key(key);
        shim_log("opponents: could not save the choice (status %d)", (int)status);
        return false;
    }
    rr_settings_close_key(key);
    opponents = count;
    start_place = start;
    shim_log("opponents: %d computer riders, start %s%d saved", opponents, start_place ? "place " : "original ",
             start_place);
    return true;
}

bool rr95_opponents_select(int count)
{
    if (count < 0 || count > RR_OPPONENTS_MAX) return false;
    return save(count, rr_opponents_start(start_place, count));
}

bool rr95_opponents_select_start(int start)
{
    if (start < 0 || start > opponents + 1) return false;
    return save(opponents, start);
}
