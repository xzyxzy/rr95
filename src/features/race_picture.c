#include "race_picture.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

#include <stdint.h>

void shim_log(const char *format, ...);

static const char *const words[RR_RACE_PICTURE_COUNT] = {"crisp", "smooth"};
static RRSettings *store;
static RRRacePicture choice = RR_RACE_PICTURE_CRISP;

const char *rr95_race_picture_word(RRRacePicture value)
{
    return value >= 0 && value < RR_RACE_PICTURE_COUNT ? words[value] : "";
}

static RRStatus put(RRSettingsKey *key, RRRacePicture value)
{
    return rr_feature_value_put(key, "RR95RacePicture", (uint32_t)value, false);
}

bool rr95_race_picture_startup(RRSettings *settings)
{
    store = settings;
    choice = RR_RACE_PICTURE_CRISP;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, "RR95RacePicture", RR_RACE_PICTURE_COUNT, &stored);
    if (found == RR_ERROR_NOT_FOUND) status = put(key, choice);
    else if (found == RR_OK) choice = (RRRacePicture)stored;
    else shim_log("race picture: unreadable setting, using crisp");
    rr_settings_close_key(key);
    if (status == RR_OK) status = rr_settings_flush(settings);
    shim_log("race picture: %s", words[choice]);
    return status == RR_OK;
}

RRRacePicture rr95_race_picture_choice(void)
{
    return choice;
}

bool rr95_race_picture_select(RRRacePicture value)
{
    if (!store || value < 0 || value >= RR_RACE_PICTURE_COUNT) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put(key, value);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) put(key, choice);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    choice = value;
    shim_log("race picture: %s", words[choice]);
    return true;
}
