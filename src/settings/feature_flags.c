#include "feature_flags.h"
#include "settings_schema.h"

RRStatus rr_feature_flag_read(RRSettingsKey *key, const char *name, uint8_t *value)
{
    RRSettingType type;
    size_t size = 1;
    RRStatus status = rr_settings_get(key, name, &type, value, &size);
    if (status == RR_OK && (type != RR_SETTING_BINARY || size != 1 || *value > 1))
        return RR_ERROR_ARGUMENT;
    return status;
}

bool rr_feature_flag_load(RRSettings *settings, const char *name, bool *value)
{
    return rr_feature_flag_load_default(settings, name, false, value);
}

bool rr_feature_flag_load_default(RRSettings *settings, const char *name, bool fallback, bool *value)
{
    if (!settings || !value) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    uint8_t flag = fallback;
    RRStatus status = rr_feature_flag_read(key, name, &flag);
    if (status == RR_ERROR_NOT_FOUND || status == RR_ERROR_ARGUMENT || status == RR_ERROR_BUFFER_SIZE) {
        flag = fallback;
        status = rr_settings_set(key, name, RR_SETTING_BINARY, &flag, sizeof flag);
    }
    rr_settings_close_key(key);
    if (status != RR_OK || rr_settings_flush(settings) != RR_OK) return false;
    *value = flag != 0;
    return true;
}

bool rr_feature_flag_save(RRSettings *settings, const char *name, bool value)
{
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) != RR_OK) return false;
    uint8_t previous = 0, flag = value;
    RRStatus status = rr_feature_flag_read(key, name, &previous);
    if (status != RR_OK) { rr_settings_close_key(key); return false; }
    status = rr_settings_set(key, name, RR_SETTING_BINARY, &flag, sizeof flag);
    if (status == RR_OK) status = rr_settings_flush(settings);
    if (status != RR_OK)
        rr_settings_set(key, name, RR_SETTING_BINARY, &previous, sizeof previous);
    rr_settings_close_key(key);
    return status == RR_OK;
}

RRStatus rr_feature_value_get(RRSettingsKey *key, const char *name, uint32_t *value, bool flag)
{
    uint8_t bytes[4] = {0};
    size_t size = sizeof bytes;
    RRSettingType type;
    RRStatus status = rr_settings_get(key, name, &type, bytes, &size);
    if (status == RR_OK) {
        if (size != (flag ? 1u : 4u) || (type != RR_SETTING_UINT32 && type != RR_SETTING_BINARY))
            return RR_ERROR_ARGUMENT;
        *value = bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
    }
    return status;
}

RRStatus rr_feature_value_put(RRSettingsKey *key, const char *name, uint32_t value, bool flag)
{
    uint8_t bytes[4] = {(uint8_t)value, (uint8_t)(value >> 8), (uint8_t)(value >> 16), (uint8_t)(value >> 24)};
    return rr_settings_set(key, name, flag ? RR_SETTING_BINARY : RR_SETTING_UINT32, bytes, flag ? 1 : 4);
}

RRStatus rr_feature_choice_get(RRSettingsKey *key, const char *name, uint32_t count, uint32_t *value)
{
    uint8_t bytes[4] = {0};
    size_t size = sizeof bytes;
    RRSettingType type;
    RRStatus status = rr_settings_get(key, name, &type, bytes, &size);
    if (status != RR_OK) return status;
    if (size != 4 || (type != RR_SETTING_UINT32 && type != RR_SETTING_BINARY) || bytes[1] || bytes[2] || bytes[3] ||
        bytes[0] >= count)
        return RR_ERROR_CORRUPT_DATA;
    *value = bytes[0];
    return RR_OK;
}
