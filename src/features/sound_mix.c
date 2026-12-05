#include "sound_mix.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include <windows.h>
#include "MIXERUI.H"

enum { MIXER_LEVEL = 4, MIXER_MUTED = 5, ROW_MASTER = 0 };

extern BYTE g_bSwapSpeakers, g_bMixerHeader;
extern LONG g_alMusicVolumeCurve[128];

static const BYTE level_curve[101] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 7, 11, 14, 17, 20, 23, 25, 27,
    30, 32, 34, 36, 38, 39, 41, 43, 44, 46, 47, 49, 50, 51, 53, 54, 55, 56, 57, 59,
    60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 69, 70, 71, 72, 73, 74, 74, 75, 76, 77,
    77, 78, 79, 79, 80, 81, 81, 82, 83, 83, 84, 85, 85, 86, 86, 87, 88, 88, 89, 89,
    90, 90, 91, 91, 92, 92, 93, 93, 94, 94, 95, 95, 96, 96, 97, 97, 98, 98, 99, 99, 100
};

static RRSettings *store;
static int menu_music = RR95_MENU_MUSIC_DEFAULT, pedestrian = RR95_PEDESTRIAN_DEFAULT;
static bool menu_muted, pedestrian_muted;

static int clamp_level(uint32_t value) { return value > 100 ? 100 : (int)value; }

static RRStatus read_level(RRSettingsKey *key, const char *name, int *value)
{
    uint8_t bytes[4] = {0};
    size_t size = sizeof bytes;
    RRSettingType type;
    RRStatus status = rr_settings_get(key, name, &type, bytes, &size);
    if (status != RR_OK) return status;
    if (size != 4 || (type != RR_SETTING_UINT32 && type != RR_SETTING_BINARY)) return RR_ERROR_ARGUMENT;
    *value = clamp_level(bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24);
    return RR_OK;
}

static RRStatus write_level(RRSettingsKey *key, const char *name, int value)
{
    return rr_feature_value_put(key, name, (uint32_t)value & 0xff, false);
}

static RRStatus write_mute(RRSettingsKey *key, const char *name, bool muted)
{
    return rr_feature_value_put(key, name, muted, true);
}

bool rr95_sound_mix_startup(RRSettings *settings)
{
    store = settings;
    menu_music = RR95_MENU_MUSIC_DEFAULT;
    pedestrian = RR95_PEDESTRIAN_DEFAULT;
    menu_muted = pedestrian_muted = false;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    const char *names[] = {"RR95MenuMusicVolume", "RR95PedestrianVolume"};
    int *values[] = {&menu_music, &pedestrian};
    RRStatus status = RR_OK;
    for (int i = 0; i < 2 && status == RR_OK; ++i) {
        RRStatus found = read_level(key, names[i], values[i]);
        if (found == RR_ERROR_NOT_FOUND) status = write_level(key, names[i], *values[i]);
        else if (found != RR_OK) status = write_level(key, names[i], *values[i]);
    }
    const char *mute_names[] = {"RR95MenuMusicMuted", "RR95PedestrianMuted"};
    bool *mutes[] = {&menu_muted, &pedestrian_muted};
    for (int i = 0; i < 2 && status == RR_OK; ++i) {
        uint8_t bytes[4] = {0};
        size_t size = sizeof bytes;
        RRSettingType type;
        RRStatus found = rr_settings_get(key, mute_names[i], &type, bytes, &size);
        if (found == RR_OK && (size == 1 || size == 4) &&
            (type == RR_SETTING_UINT32 || type == RR_SETTING_BINARY) &&
            bytes[0] <= 1 && !bytes[1] && !bytes[2] && !bytes[3])
            *mutes[i] = bytes[0] != 0;
        else status = write_mute(key, mute_names[i], false);
    }
    rr_settings_close_key(key);
    return status == RR_OK && rr_settings_flush(settings) == RR_OK;
}

int rr95_menu_music_volume(void) { return menu_music; }
int rr95_pedestrian_volume(void) { return pedestrian; }
bool rr95_menu_music_muted(void) { return menu_muted; }
bool rr95_pedestrian_muted(void) { return pedestrian_muted; }

void rr95_sound_mix_mute(bool menu, bool voices)
{
    menu_muted = menu;
    pedestrian_muted = voices;
}

void rr95_sound_mix_set(int menu, int voices)
{
    menu_music = menu < 0 ? 0 : menu > 100 ? 100 : menu;
    pedestrian = voices < 0 ? 0 : voices > 100 ? 100 : voices;
}

bool rr95_sound_mix_save(void)
{
    if (!store) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    uint8_t blob[64];
    DWORD values[16];
    values[0] = g_bMixerHeader;
    values[1] = g_bSwapSpeakers;
    for (int row = 0; row < MIXER_ROW_COUNT; ++row) {
        values[2 + row * 2] = g_aMixerRows[row][MIXER_LEVEL];
        values[3 + row * 2] = (BYTE)g_aMixerRows[row][MIXER_MUTED];
    }
    for (int i = 0; i < 16; ++i)
        for (int b = 0; b < 4; ++b) blob[i * 4 + b] = (uint8_t)(values[i] >> (b * 8));
    RRStatus status = rr_settings_set(key, "Mixer", RR_SETTING_BINARY, blob, sizeof blob);
    if (status == RR_OK) status = write_level(key, "RR95MenuMusicVolume", menu_music);
    if (status == RR_OK) status = write_level(key, "RR95PedestrianVolume", pedestrian);
    if (status == RR_OK) status = write_mute(key, "RR95MenuMusicMuted", menu_muted);
    if (status == RR_OK) status = write_mute(key, "RR95PedestrianMuted", pedestrian_muted);
    rr_settings_close_key(key);
    return status == RR_OK && rr_settings_flush(store) == RR_OK;
}

int rr95_menu_music_level(int level)
{
    return menu_muted ? 0 : level * menu_music / 100;
}

int rr95_music_curve_index(int level)
{
    enum { STEPS = 128 };
    /* Full volume is the zero-attenuation entry, not the word before the table. */
    if (level >= 100) return 0;
    if (level <= 0) return STEPS - 1;
    return STEPS - 1 - level * STEPS / 100;
}

int rr95_pedestrian_stream_volume(void)
{
    if ((BYTE)g_aMixerRows[ROW_MASTER][MIXER_MUTED] || pedestrian_muted || !pedestrian) return 0;
    int level = clamp_level(g_aMixerRows[ROW_MASTER][MIXER_LEVEL] * (uint32_t)pedestrian / 100);
    return level_curve[level] * RR95_PEDESTRIAN_CEILING;
}

int rr95_movie_volume(void)
{
    return -g_alMusicVolumeCurve[rr95_music_curve_index(clamp_level(g_aMixerRows[ROW_MASTER][MIXER_LEVEL]))];
}
