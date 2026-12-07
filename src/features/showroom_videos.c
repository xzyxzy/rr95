#include "showroom_videos.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

#include <stdio.h>
#include <string.h>

static bool enabled, available[RR95_SHOWROOM_TYPES];
static RRSettings *store;
static uint32_t quality;
static char directory[260], retail_directory[260];
static const char *const bikes[] = {
    "RAT/BANZAI", "RAT/CORSAIR", "RAT/KAMIKAZE", "RAT/KILLER", "RAT/PERRO",
    "SPORT/DIABLO", "SPORT/KAMIKAZE", "SPORT/STILETTO", "SPORT/DMG", "SPORT/PERRO",
    "SUPER/BANZAI", "SUPER/DIABLO", "SUPER/STILETTO", "SUPER/CORSAIR", "SUPER/KAMIKAZE"
};

static bool path_for(const char *bike, uint32_t type, char *path, size_t size)
{
    int n = type == RR95_SHOWROOM_ORIGINAL ? snprintf(path, size, "%s/VIDEO/%s.AVI", retail_directory, bike)
        : snprintf(path, size, "%s/%s/%s.mp4", directory, type == RR95_SHOWROOM_UPSCALED ? "SHOWROOM_UP" : "SHOWROOM", bike);
    return n >= 0 && (size_t)n < size;
}

void rr95_showroom_scan(void)
{
    memset(available, 0, sizeof available);
    for (unsigned type = 0; type < RR95_SHOWROOM_TYPES; ++type) {
        for (unsigned i = 0; i < sizeof bikes / sizeof *bikes && !available[type]; ++i) {
            char path[260];
            FILE *file = path_for(bikes[i], type, path, sizeof path) ? fopen(path, "rb") : NULL;
            if (file) { available[type] = true; fclose(file); }
        }
    }
}

static uint32_t effective(void)
{
    if (available[quality]) return quality;
    for (int type = RR95_SHOWROOM_UPSCALED; type >= RR95_SHOWROOM_ORIGINAL; --type)
        if (available[type]) return (uint32_t)type;
    return RR95_SHOWROOM_ORIGINAL;
}

static RRStatus put_quality(RRSettingsKey *key, uint32_t value)
{
    return rr_feature_value_put(key, "RR95ShowroomQuality", value & 0xff, false);
}

bool rr95_showroom_startup(RRSettings *settings, const char *exe_folder, const char *data_directory)
{
    enabled = false;
    store = settings;
    quality = RR95_SHOWROOM_UPSCALED;
    int n = exe_folder ? snprintf(directory, sizeof directory, "%s%srr95data/VIDEOS", exe_folder,
        *exe_folder && exe_folder[strlen(exe_folder) - 1] != '/' && exe_folder[strlen(exe_folder) - 1] != '\\' ? "/" : "") : -1;
    if (!data_directory || strlen(data_directory) >= sizeof retail_directory || n < 0 || n >= (int)sizeof directory)
        return false;
    strcpy(retail_directory, data_directory);
    rr95_showroom_scan();
    if (!rr_feature_flag_load_default(settings, "RR95ShowroomVideos", true, &enabled)) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint8_t bytes[4] = {0};
    size_t size = sizeof bytes;
    RRSettingType type;
    status = rr_settings_get(key, "RR95ShowroomQuality", &type, bytes, &size);
    if (status == RR_ERROR_NOT_FOUND) status = put_quality(key, quality);
    else if (status == RR_OK) {
        if (type != RR_SETTING_UINT32 || size != 4 || bytes[1] || bytes[2] || bytes[3] || bytes[0] >= RR95_SHOWROOM_TYPES)
            status = RR_ERROR_ARGUMENT;
        else quality = bytes[0];
    }
    rr_settings_close_key(key);
    return status == RR_OK && rr_settings_flush(store) == RR_OK;
}

bool rr95_showroom_enabled(void) { return enabled; }
int rr95_showroom_choice(void) { return (int)effective(); }
bool rr95_showroom_available(int choice)
{
    return choice >= 0 && choice < RR95_SHOWROOM_TYPES && available[choice];
}

bool rr95_showroom_select(int choice)
{
    if (!enabled || !store || !rr95_showroom_available(choice)) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put_quality(key, (uint32_t)choice);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status == RR_OK) quality = (uint32_t)choice;
    else put_quality(key, quality);
    rr_settings_close_key(key);
    return status == RR_OK;
}

static bool same_path_prefix(const char *path, const char *prefix, size_t size)
{
    for (size_t i = 0; i < size; ++i) {
        char a = path[i], b = prefix[i];
        if (!a) return false;
        if (a == '\\') a = '/';
        if (b == '\\') b = '/';
        if (_strnicmp(&a, &b, 1)) return false;
    }
    return true;
}

const char *rr95_showroom_bike(const char *requested, const char *data_directory)
{
    if (!requested) return NULL;
    const char *relative = requested;
    size_t prefix = data_directory ? strlen(data_directory) : 0;
    while (prefix && (data_directory[prefix - 1] == '/' || data_directory[prefix - 1] == '\\')) --prefix;
    if (prefix && same_path_prefix(relative, data_directory, prefix) &&
        (relative[prefix] == '/' || relative[prefix] == '\\')) relative += prefix + 1;
    if (!same_path_prefix(relative, "VIDEO/", 6)) return NULL;
    relative += 6;
    for (unsigned i = 0; i < sizeof bikes / sizeof *bikes; ++i) {
        size_t length = strlen(bikes[i]);
        if (same_path_prefix(relative, bikes[i], length) && !_stricmp(relative + length, ".AVI")) return bikes[i];
    }
    return NULL;
}

int rr95_showroom_play(const char *stem)
{
    char path[260];
    int n = stem ? snprintf(path, sizeof path, "VIDEO/%s.AVI", stem) : -1;
    return enabled && n >= 0 && n < (int)sizeof path && rr95_showroom_bike(path, NULL) != NULL;
}

bool rr95_showroom_candidate(const char *requested, const char *bike, unsigned index, char *path, size_t size)
{
    if (!enabled || !requested || !bike || !path || !size || index >= RR95_SHOWROOM_TYPES) return false;
    uint32_t order[RR95_SHOWROOM_TYPES] = {quality};
    unsigned count = 1;
    for (int type = RR95_SHOWROOM_UPSCALED; type >= RR95_SHOWROOM_ORIGINAL; --type)
        if ((uint32_t)type != quality) order[count++] = (uint32_t)type;
    if (order[index] != RR95_SHOWROOM_ORIGINAL) return path_for(bike, order[index], path, size);
    int n = snprintf(path, size, "%s", requested);
    return n >= 0 && (size_t)n < size;
}

bool rr95_showroom_fit(uint32_t width, uint32_t height, RRRect *destination)
{
    if (!width || !height || !destination) return false;
    /* Every quality is the same shot, not the extended sides of the wide still. */
    *destination = (RRRect){0, 20, 640, 344};
    return true;
}
