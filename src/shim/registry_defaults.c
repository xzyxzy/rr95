#include "registry_defaults.h"

#include <string.h>

typedef struct Default {
    const char *name;
    RRSettingType type;
    uint32_t value;
} Default;

static const Default defaults[] = {
    {"HiRes", RR_SETTING_BINARY, 1},
    {"HiResBikers", RR_SETTING_BINARY, 1},
    {"HiResCars", RR_SETTING_BINARY, 1},
    {"Inset", RR_SETTING_BINARY, 0},
    {"AlternateArtwork", RR_SETTING_BINARY, 0},
    {"OpponentList", RR_SETTING_BINARY, 0},
    {"MiniDash", RR_SETTING_BINARY, 0},
    {"ChatState", RR_SETTING_BINARY, 0},
    {"CheckDialup", RR_SETTING_BINARY, 0},
    {"VideoMode", RR_SETTING_UINT32, 2},
    {"Group", RR_SETTING_UINT32, 0},
    {"Track", RR_SETTING_UINT32, 0},
};

RRStatus rr95_seed_registry_defaults(RRSettings *settings, const char *data_directory)
{
    if (!settings || !data_directory) {
        return RR_ERROR_ARGUMENT;
    }
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR95_GAME_KEY, true, &key);
    if (status != RR_OK) {
        return status;
    }
    status = rr_settings_set(key, "Path", RR_SETTING_STRING, data_directory, strlen(data_directory) + 1);
    for (size_t i = 0; status == RR_OK && i < sizeof defaults / sizeof defaults[0]; ++i) {
        size_t bytes = 0;
        RRStatus existing = rr_settings_get(key, defaults[i].name, NULL, NULL, &bytes);
        if (existing == RR_OK) {
            continue;
        }
        if (existing != RR_ERROR_NOT_FOUND) {
            status = existing;
            break;
        }
        uint8_t data[4] = {
            (uint8_t)defaults[i].value, (uint8_t)(defaults[i].value >> 8),
            (uint8_t)(defaults[i].value >> 16), (uint8_t)(defaults[i].value >> 24),
        };
        status = rr_settings_set(key, defaults[i].name, defaults[i].type, data,
                                 defaults[i].type == RR_SETTING_UINT32 ? 4 : 1);
    }
    rr_settings_close_key(key);
    return status;
}
