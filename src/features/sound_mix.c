#include "sound_mix.h"
#include "../audio/mixer.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include <windows.h>
#include "MIXERUI.H"

enum { MIXER_LEVEL = 4, MIXER_MUTED = 5, ROW_MASTER = 0, ROW_MENU_SONGS = 1, MIXER_BLOB_BYTES = 64,
       BLOB_MENU_SONGS_LEVEL = 16, BLOB_MENU_SONGS_MUTED = 20 };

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
static int menu_music = RR95_MENU_MUSIC_DEFAULT, pedestrian = RR95_PEDESTRIAN_DEFAULT, video = RR95_VIDEO_DEFAULT;
static bool menu_muted, pedestrian_muted, video_muted;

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

static bool read_mute(RRSettingsKey *key, const char *name, bool *muted)
{
    uint8_t bytes[4] = {0};
    size_t size = sizeof bytes;
    RRSettingType type;
    if (rr_settings_get(key, name, &type, bytes, &size) != RR_OK || (size != 1 && size != 4) ||
        (type != RR_SETTING_UINT32 && type != RR_SETTING_BINARY) || bytes[0] > 1 || bytes[1] || bytes[2] || bytes[3])
        return false;
    *muted = bytes[0] != 0;
    return true;
}

static uint32_t blob_word(const uint8_t *blob, int offset)
{
    return blob[offset] | (uint32_t)blob[offset + 1] << 8 | (uint32_t)blob[offset + 2] << 16 |
           (uint32_t)blob[offset + 3] << 24;
}

static bool fold_menu_songs(RRSettingsKey *key, bool menu_found, bool *rewrite_menu, bool *rewrite_mutes)
{
    uint8_t blob[MIXER_BLOB_BYTES];
    size_t size = sizeof blob;
    RRSettingType type;
    if (rr_settings_get(key, "Mixer", &type, blob, &size) != RR_OK || size != sizeof blob ||
        type != RR_SETTING_BINARY)
        return true;
    uint32_t raw_level = blob_word(blob, BLOB_MENU_SONGS_LEVEL), raw_muted = blob_word(blob, BLOB_MENU_SONGS_MUTED);
    bool muted = (raw_muted & 0xff) != 0;
    int folded = (menu_found ? menu_music : 100) * clamp_level(raw_level) / 100;
    if (folded != menu_music || !menu_found) {
        menu_music = folded;
        *rewrite_menu = true;
    }
    if (muted) {
        menu_muted = video_muted = true;
        *rewrite_mutes = true;
    }
    if (raw_level == 100 && !raw_muted) return true;
    for (int i = 0; i < 8; ++i) blob[BLOB_MENU_SONGS_LEVEL + i] = i ? 0 : 100;
    return rr_settings_set(key, "Mixer", RR_SETTING_BINARY, blob, sizeof blob) == RR_OK;
}

bool rr95_sound_mix_startup(RRSettings *settings)
{
    store = settings;
    menu_music = RR95_MENU_MUSIC_DEFAULT;
    pedestrian = RR95_PEDESTRIAN_DEFAULT;
    video = RR95_VIDEO_DEFAULT;
    menu_muted = pedestrian_muted = video_muted = false;
    g_aMixerRows[ROW_MENU_SONGS][MIXER_LEVEL] = 100;
    g_aMixerRows[ROW_MENU_SONGS][MIXER_MUTED] = 0;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    const char *names[] = {"RR95MenuMusicVolume", "RR95PedestrianVolume", "RR95VideoVolume"};
    int *values[] = {&menu_music, &pedestrian, &video};
    bool found[3];
    for (int i = 0; i < 3; ++i) found[i] = read_level(key, names[i], values[i]) == RR_OK;
    const char *mute_names[] = {"RR95MenuMusicMuted", "RR95PedestrianMuted", "RR95VideoMuted"};
    bool *mutes[] = {&menu_muted, &pedestrian_muted, &video_muted};
    bool mute_found[3];
    for (int i = 0; i < 3; ++i) mute_found[i] = read_mute(key, mute_names[i], mutes[i]);
    bool rewrite_menu = false, rewrite_mutes = false;
    RRStatus status = fold_menu_songs(key, found[0], &rewrite_menu, &rewrite_mutes) ? RR_OK : RR_ERROR_IO;
    if (rewrite_menu) found[0] = false;
    if (rewrite_mutes) mute_found[0] = mute_found[2] = false;
    for (int i = 0; i < 3 && status == RR_OK; ++i)
        if (!found[i]) status = write_level(key, names[i], *values[i]);
    for (int i = 0; i < 3 && status == RR_OK; ++i)
        if (!mute_found[i]) status = write_mute(key, mute_names[i], *mutes[i]);
    rr_settings_close_key(key);
    return status == RR_OK && rr_settings_flush(settings) == RR_OK;
}

int rr95_menu_music_volume(void) { return menu_music; }
int rr95_pedestrian_volume(void) { return pedestrian; }
int rr95_video_volume(void) { return video; }
bool rr95_menu_music_muted(void) { return menu_muted; }
bool rr95_pedestrian_muted(void) { return pedestrian_muted; }
bool rr95_video_muted(void) { return video_muted; }

void rr95_sound_mix_mute(bool menu, bool voices, bool videos)
{
    menu_muted = menu;
    pedestrian_muted = voices;
    video_muted = videos;
}

void rr95_sound_mix_set(int menu, int voices, int videos)
{
    menu_music = menu < 0 ? 0 : menu > 100 ? 100 : menu;
    pedestrian = voices < 0 ? 0 : voices > 100 ? 100 : voices;
    video = videos < 0 ? 0 : videos > 100 ? 100 : videos;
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
        values[2 + row * 2] = row == ROW_MENU_SONGS ? 100 : g_aMixerRows[row][MIXER_LEVEL];
        values[3 + row * 2] = row == ROW_MENU_SONGS ? 0 : (BYTE)g_aMixerRows[row][MIXER_MUTED];
    }
    for (int i = 0; i < 16; ++i)
        for (int b = 0; b < 4; ++b) blob[i * 4 + b] = (uint8_t)(values[i] >> (b * 8));
    RRStatus status = rr_settings_set(key, "Mixer", RR_SETTING_BINARY, blob, sizeof blob);
    if (status == RR_OK) status = write_level(key, "RR95MenuMusicVolume", menu_music);
    if (status == RR_OK) status = write_level(key, "RR95PedestrianVolume", pedestrian);
    if (status == RR_OK) status = write_level(key, "RR95VideoVolume", video);
    if (status == RR_OK) status = write_mute(key, "RR95MenuMusicMuted", menu_muted);
    if (status == RR_OK) status = write_mute(key, "RR95PedestrianMuted", pedestrian_muted);
    if (status == RR_OK) status = write_mute(key, "RR95VideoMuted", video_muted);
    rr_settings_close_key(key);
    return status == RR_OK && rr_settings_flush(store) == RR_OK;
}

int rr95_menu_music_level(void)
{
    return menu_muted ? 0 : menu_music;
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
    if (video_muted) return RR_VOLUME_MIN;
    int level = clamp_level(g_aMixerRows[ROW_MASTER][MIXER_LEVEL] * (uint32_t)video / 100);
    return -g_alMusicVolumeCurve[rr95_music_curve_index(level)];
}
