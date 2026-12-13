#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rr95/settings.h"
#include "../src/renderer/pixel_convert.h"
#include "../src/renderer/wide_layout.h"
#include "../src/shim/keymap.h"
#include "../src/settings/settings_schema.h"
#include "../src/shim/registry_defaults.h"

static int failures;

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

static void test_pixels(void)
{
    uint8_t rgb565[4] = {0x00, 0xf8, 0xe0, 0x07};
    uint8_t rgb555[4] = {0x1f, 0x00, 0xff, 0x7f};
    uint32_t out[2];
    CHECK(rr_convert_row_xrgb8888(RR_PIXEL_RGB565, rgb565, 2, NULL, out));
    CHECK(out[0] == 0x00ff0000u);
    CHECK(out[1] == 0x0000ff00u);
    CHECK(rr_convert_row_xrgb8888(RR_PIXEL_RGB555, rgb555, 2, NULL, out));
    CHECK(out[0] == 0x000000ffu);
    CHECK(out[1] == 0x00ffffffu);
    uint8_t mid565[2] = {0x10, 0x84};
    CHECK(rr_convert_row_xrgb8888(RR_PIXEL_RGB565, mid565, 1, NULL, out));
    CHECK(out[0] == 0x00848284u);
    RRColor palette[256];
    memset(palette, 0, sizeof palette);
    palette[7] = (RRColor){0x12, 0x34, 0x56, 0xff};
    uint8_t indices[2] = {7, 0};
    CHECK(!rr_convert_row_xrgb8888(RR_PIXEL_INDEX8, indices, 2, NULL, out));
    CHECK(rr_convert_row_xrgb8888(RR_PIXEL_INDEX8, indices, 2, palette, out));
    CHECK(out[0] == 0x00123456u && out[1] == 0);
    RRPixelFormatInfo info;
    CHECK(rr_pixel_format_info(RR_PIXEL_RGB565, &info) && info.red_mask == 0xf800 && info.bits_per_pixel == 16);
    CHECK(rr_pixel_format_info(RR_PIXEL_RGB555, &info) && info.green_mask == 0x03e0);
    CHECK(rr_pixel_bytes(RR_PIXEL_INDEX8) == 1 && rr_pixel_bytes(RR_PIXEL_ARGB8888) == 4);
}

static void test_keys(void)
{
    CHECK(rr_key_to_vk(RR_KEY_A) == 'A');
    CHECK(rr_key_to_vk(RR_KEY_0) == '0');
    CHECK(rr_key_to_vk(RR_KEY_RETURN) == 0x0d && rr_key_to_vk(RR_KEY_KP_ENTER) == 0x0d);
    CHECK(rr_key_to_vk(RR_KEY_ESCAPE) == 0x1b);
    CHECK(rr_key_to_vk(RR_KEY_LEFT) == 0x25 && rr_key_to_vk(RR_KEY_UP) == 0x26);
    CHECK(rr_key_to_vk(RR_KEY_RIGHT) == 0x27 && rr_key_to_vk(RR_KEY_DOWN) == 0x28);
    CHECK(rr_key_to_vk(RR_KEY_F10) == 0x79 && rr_key_to_vk(RR_KEY_PAUSE) == 0x13);
    CHECK(rr_key_to_vk(RR_KEY_KP_8) == 0x68 && rr_key_to_vk(RR_KEY_PRINT_SCREEN) == 0x2c);
    CHECK(rr_key_to_vk(RR_KEY_UNKNOWN) == 0);
    CHECK(rr_key_to_scancode(RR_KEY_A) == 0x1e);
    CHECK(rr_key_to_scancode(RR_KEY_LEFT) == 0x14b);
    CHECK(rr_key_to_scancode(RR_KEY_RIGHT_CTRL) == 0x11d);
    CHECK(rr_key_to_scancode(RR_KEY_KP_ENTER) == 0x11c && rr_key_to_scancode(RR_KEY_RETURN) == 0x1c);
    RRKeyboardState state;
    memset(&state, 0, sizeof state);
    state.pressed[RR_KEY_RIGHT_SHIFT] = true;
    state.pressed[RR_KEY_LEFT_CTRL] = true;
    state.pressed[RR_KEY_X] = true;
    state.modifiers = RR_MOD_CAPS_LOCK;
    uint8_t vk[256];
    rr_keyboard_to_vk_state(&state, vk);
    CHECK(vk[0xa1] == 0x80 && vk[0x10] == 0x80 && vk[0xa0] == 0);
    CHECK(vk[0xa2] == 0x80 && vk[0x11] == 0x80);
    CHECK(vk['X'] == 0x80 && vk['Y'] == 0);
    CHECK(vk[0x14] == 0x01 && vk[0x12] == 0);
}

static void test_settings(const char *directory)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/rr95.ini", directory);
    remove(path);
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(store, "HKEY_LOCAL_MACHINE\\SOFTWARE\\Test", false, &key) == RR_ERROR_NOT_FOUND);
    CHECK(rr_settings_open_key(store, "HKEY_LOCAL_MACHINE\\SOFTWARE\\Test\\Sub", true, &key) == RR_OK);
    uint8_t flag = 1;
    uint8_t blob[5] = {0x00, 0xff, 0x0a, 0x22, 0x5c};
    uint8_t dword[4] = {0x02, 0x00, 0x00, 0x80};
    const char text[] = "C:\\Road \"Rash\"\n";
    CHECK(rr_settings_set(key, "HiRes", RR_SETTING_BINARY, &flag, 1) == RR_OK);
    CHECK(rr_settings_set(key, "Blob", RR_SETTING_BINARY, blob, sizeof blob) == RR_OK);
    CHECK(rr_settings_set(key, "VideoMode", RR_SETTING_UINT32, dword, 4) == RR_OK);
    CHECK(rr_settings_set(key, "Path", RR_SETTING_STRING, text, sizeof text) == RR_OK);
    CHECK(rr_settings_set(key, "Empty", RR_SETTING_BINARY, NULL, 0) == RR_OK);
    CHECK(rr_settings_set(key, "Bad", RR_SETTING_UINT32, dword, 3) == RR_ERROR_ARGUMENT);
    CHECK(rr_settings_set(key, "BadText", RR_SETTING_STRING, "ab", 2) == RR_ERROR_ARGUMENT);
    rr_settings_close_key(key);
    CHECK(rr_settings_close(store) == RR_OK);

    store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_settings_open_key(store, "hkey_local_machine\\software\\test\\SUB", false, &key) == RR_OK);
    RRSettingType type;
    uint8_t buffer[64];
    size_t bytes = sizeof buffer;
    CHECK(rr_settings_get(key, "hires", &type, buffer, &bytes) == RR_OK);
    CHECK(type == RR_SETTING_BINARY && bytes == 1 && buffer[0] == 1);
    bytes = sizeof buffer;
    CHECK(rr_settings_get(key, "Blob", &type, buffer, &bytes) == RR_OK);
    CHECK(bytes == sizeof blob && !memcmp(buffer, blob, sizeof blob));
    bytes = sizeof buffer;
    CHECK(rr_settings_get(key, "VideoMode", &type, buffer, &bytes) == RR_OK);
    CHECK(type == RR_SETTING_UINT32 && bytes == 4 && !memcmp(buffer, dword, 4));
    bytes = sizeof buffer;
    CHECK(rr_settings_get(key, "Path", &type, buffer, &bytes) == RR_OK);
    CHECK(type == RR_SETTING_STRING && bytes == sizeof text && !memcmp(buffer, text, sizeof text));
    bytes = 0;
    CHECK(rr_settings_get(key, "Empty", &type, NULL, &bytes) == RR_OK && bytes == 0);
    bytes = 2;
    memset(buffer, 0xee, sizeof buffer);
    CHECK(rr_settings_get(key, "Blob", NULL, buffer, &bytes) == RR_ERROR_BUFFER_SIZE);
    CHECK(bytes == sizeof blob && buffer[0] == 0xee);
    bytes = 0;
    CHECK(rr_settings_get(key, "Path", NULL, NULL, &bytes) == RR_OK && bytes == sizeof text);
    CHECK(rr_settings_get(key, "Missing", NULL, NULL, &bytes) == RR_ERROR_NOT_FOUND);
    char name[32];
    size_t name_bytes = sizeof name;
    size_t data_bytes = sizeof buffer;
    CHECK(rr_settings_enum_value(key, 0, name, &name_bytes, &type, buffer, &data_bytes) == RR_OK);
    CHECK(!strcmp(name, "HiRes") && name_bytes == 6 && data_bytes == 1);
    name_bytes = sizeof name;
    CHECK(rr_settings_enum_value(key, 5, name, &name_bytes, NULL, NULL, NULL) == RR_ERROR_NOT_FOUND);
    rr_settings_close_key(key);

    RRSettingsKey *parent = NULL;
    CHECK(rr_settings_open_key(store, "HKEY_LOCAL_MACHINE\\SOFTWARE\\Test", false, &parent) == RR_OK);
    name_bytes = sizeof name;
    CHECK(rr_settings_enum_key(parent, 0, name, &name_bytes) == RR_OK && !strcmp(name, "Sub"));
    name_bytes = sizeof name;
    CHECK(rr_settings_enum_key(parent, 1, name, &name_bytes) == RR_ERROR_NOT_FOUND);
    CHECK(rr_settings_delete_key(store, "HKEY_LOCAL_MACHINE\\SOFTWARE\\Test") == RR_OK);
    bytes = 0;
    CHECK(rr_settings_get(parent, "x", NULL, NULL, &bytes) == RR_ERROR_NOT_FOUND);
    rr_settings_close_key(parent);
    CHECK(rr_settings_close(store) == RR_OK);

    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) {
        fputs("[HKEY_LOCAL_MACHINE\\X]\n\"A\"=uint32:01 02\n", file);
        fclose(file);
    }
    store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_ERROR_CORRUPT_DATA && store == NULL);
    char error[256];
    store = NULL;
    CHECK(rr_settings_open_reporting(path, &store, error, sizeof error) == RR_ERROR_CORRUPT_DATA);
    CHECK(store == NULL && !strcmp(error, "line 2: malformed value data"));

    file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) {
        fputs("; ok\n[HKEY_LOCAL_MACHINE\\\\X]\n", file);
        fclose(file);
    }
    CHECK(rr_settings_open_reporting(path, &store, error, sizeof error) == RR_ERROR_CORRUPT_DATA);
    CHECK(!strcmp(error, "line 2: invalid key path"));

    file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) {
        fputs("[Display]\n; ", file);
        for (int i = 0; i < 9000; ++i) {
            fputc('x', file);
        }
        fputs("\n", file);
        fclose(file);
    }
    CHECK(rr_settings_open_reporting(path, &store, error, sizeof error) == RR_ERROR_CORRUPT_DATA);
    CHECK(!strcmp(error, "line 2: longer than 8190 characters"));
    CHECK(rr_settings_open_reporting(path, &store, error, 5) == RR_ERROR_CORRUPT_DATA && !strcmp(error, "line"));
    CHECK(rr_settings_open_reporting(NULL, &store, error, sizeof error) == RR_ERROR_ARGUMENT && error[0]);
    remove(path);
    CHECK(rr_settings_open_reporting(path, &store, error, sizeof error) == RR_OK && store && !error[0]);
    rr_settings_discard(store);
}

static void test_registry_defaults(const char *directory)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/defaults.ini", directory);
    remove(path);
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(store, RR95_GAME_KEY, true, &key) == RR_OK);
    uint8_t mine = 0;
    CHECK(rr_settings_set(key, "HiRes", RR_SETTING_BINARY, &mine, 1) == RR_OK);
    rr_settings_close_key(key);
    CHECK(rr95_seed_registry_defaults(store, "D:\\Games\\RoadRash") == RR_OK);
    CHECK(rr95_seed_registry_defaults(store, "E:\\Moved") == RR_OK);
    CHECK(rr_settings_open_key(store, RR95_GAME_KEY, false, &key) == RR_OK);
    uint8_t buffer[64];
    size_t bytes = sizeof buffer;
    RRSettingType type;
    CHECK(rr_settings_get(key, "HiRes", &type, buffer, &bytes) == RR_OK && bytes == 1 && buffer[0] == 0);
    bytes = sizeof buffer;
    CHECK(rr_settings_get(key, "HiResCars", &type, buffer, &bytes) == RR_OK);
    CHECK(type == RR_SETTING_BINARY && bytes == 1 && buffer[0] == 1);
    bytes = sizeof buffer;
    CHECK(rr_settings_get(key, "VideoMode", &type, buffer, &bytes) == RR_OK);
    CHECK(type == RR_SETTING_UINT32 && bytes == 4 && buffer[0] == 2 && buffer[3] == 0);
    bytes = sizeof buffer;
    CHECK(rr_settings_get(key, "Path", &type, buffer, &bytes) == RR_OK);
    CHECK(type == RR_SETTING_STRING && bytes == sizeof "E:\\Moved" && !strcmp((char *)buffer, "E:\\Moved"));
    rr_settings_close_key(key);
    CHECK(rr_settings_close(store) == RR_OK);
}

static void write_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) {
        fputs(text, file);
        fclose(file);
    }
}

static char *read_text(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        return NULL;
    }
    fseek(file, 0, SEEK_END);
    long length = ftell(file);
    fseek(file, 0, SEEK_SET);
    char *text = malloc((size_t)length + 1);
    if (text) {
        text[fread(text, 1, (size_t)length, file)] = 0;
    }
    fclose(file);
    return text;
}

static bool has_line(const char *text, const char *line)
{
    size_t length = strlen(line);
    for (const char *p = text; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
        if (!strncmp(p, line, length) && (p[length] == '\n' || p[length] == '\r' || !p[length])) {
            return true;
        }
    }
    return false;
}

static void set_value(RRSettings *store, const char *path, const char *name, RRSettingType type,
                      const void *data, size_t bytes)
{
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(store, path, true, &key) == RR_OK);
    CHECK(rr_settings_set(key, name, type, data, bytes) == RR_OK);
    rr_settings_close_key(key);
}

static bool value_is(RRSettings *store, const char *path, const char *name, RRSettingType type,
                     const void *data, size_t bytes)
{
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, path, false, &key) != RR_OK) {
        return false;
    }
    unsigned char buffer[256];
    size_t size = sizeof buffer;
    RRSettingType kind;
    bool same = rr_settings_get(key, name, &kind, buffer, &size) == RR_OK && kind == type && size == bytes &&
                !memcmp(buffer, data, bytes);
    rr_settings_close_key(key);
    return same;
}

static bool value_missing(RRSettings *store, const char *name)
{
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR95_GAME_KEY, false, &key) != RR_OK) {
        return true;
    }
    size_t size = 0;
    bool missing = rr_settings_get(key, name, NULL, NULL, &size) == RR_ERROR_NOT_FOUND;
    rr_settings_close_key(key);
    return missing;
}

#define FLAG_IS(store, name, v) value_is(store, RR95_GAME_KEY, name, RR_SETTING_BINARY, (uint8_t[]){v}, 1)
#define DWORD_IS(store, name, v) value_is(store, RR95_GAME_KEY, name, RR_SETTING_UINT32, (uint8_t[]){v, 0, 0, 0}, 4)
#define TEXT_IS(store, name, v) value_is(store, RR95_GAME_KEY, name, RR_SETTING_STRING, v, sizeof v)

typedef struct GameValue {
    const char *name;
    RRSettingType type;
    const void *data;
    size_t bytes;
} GameValue;

static void test_friendly_round_trip(const char *directory)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/friendly.ini", directory);
    remove(path);
    CHECK(!strcmp(RR_SCHEMA_KEY, RR95_GAME_KEY));
    static const char game_path[] = "C:\\Games\\Road Rash";
    static const char name[] = "Natasha";
    static const char tricky[] = " Eat \"dirt\" ; loser\x01 ";
    static const char plain[] = "Nice bike";
    static const uint8_t one = 1, zero = 0, two = 2;
    static const uint8_t video[4] = {1, 0, 0, 0}, group[4] = {5, 0, 0, 0}, track[4] = {13, 0, 0, 0};
    static const uint8_t controls[22] = {0, 0x94, 0, 0x96, 0, 0x93, 0, 0x84, 0, 0x6e, 0, 0x85, 0, 0x0d, 0, 0x20,
                                         0, 0x64, 0, 0x95, 0, 0x81};
    uint8_t mixer[64];
    for (size_t i = 0; i < sizeof mixer; ++i) {
        mixer[i] = (uint8_t)(i * 7);
    }
    static const uint8_t mystery[3] = {0xde, 0xad, 0x00};
    const GameValue values[] = {
        {"Path", RR_SETTING_STRING, game_path, sizeof game_path},
        {"HiRes", RR_SETTING_BINARY, &one, 1},
        {"RR95RaceHeight", RR_SETTING_UINT32, (uint8_t[]){3, 0, 0, 0}, 4},
        {"RR95ExtendedResolutions", RR_SETTING_BINARY, &one, 1},
        {"RR95WindowWidth", RR_SETTING_UINT32, (uint8_t[]){0x00, 0x05, 0, 0}, 4},
        {"RR95WindowHeight", RR_SETTING_UINT32, (uint8_t[]){0xc0, 0x03, 0, 0}, 4},
        {"RR95WindowMode", RR_SETTING_UINT32, video, 4},
        {"RR95WindowX", RR_SETTING_UINT32, (uint8_t[]){0xec, 0xeb, 0xff, 0xff}, 4},
        {"RR95WindowY", RR_SETTING_UINT32, (uint8_t[]){0x3c, 0, 0, 0}, 4},
        {"RR95WindowMaximized", RR_SETTING_BINARY, &one, 1},
        {"RR95Monitor", RR_SETTING_UINT32, track, 4},
        {"RR95FrameLimit", RR_SETTING_UINT32, (uint8_t[]){30, 0, 0, 0}, 4},
        {"RR95Vsync", RR_SETTING_BINARY, &one, 1},
        {"RR95IntegerScaling", RR_SETTING_BINARY, &one, 1},
        {"RR95Widescreen", RR_SETTING_BINARY, &zero, 1},
        {"RR95Language", RR_SETTING_UINT32, video, 4},
        {"RR95Units", RR_SETTING_UINT32, (uint8_t[]){2, 0, 0, 0}, 4},
        {"RR95VideoQuality", RR_SETTING_UINT32, video, 4},
        {"RR95AnniversaryVideos", RR_SETTING_BINARY, &one, 1},
        {"RR95ShowroomVideos", RR_SETTING_BINARY, &one, 1},
        {"RR95ShowroomQuality", RR_SETTING_UINT32, (uint8_t[]){2, 0, 0, 0}, 4},
#ifdef RR95_PORTABLE_GDI
        {"RR95MenuFonts", RR_SETTING_UINT32, (uint8_t[]){1, 0, 0, 0}, 4},
#endif
        {"RR95MenuArt", RR_SETTING_BINARY, &one, 1},
        {"RR95SharpText", RR_SETTING_BINARY, &one, 1},
        {"RR95FullColorSky", RR_SETTING_BINARY, &one, 1},
        {"RR95FullColorTwin", RR_SETTING_BINARY, &one, 1},
        {"RR95FullColorPictures", RR_SETTING_BINARY, &zero, 1},
        {"RR95BikeColors", RR_SETTING_UINT32, video, 4},
        {"RR95RiderColors", RR_SETTING_BINARY, &zero, 1},
        {"RR95RiderColorsAutoSpin", RR_SETTING_BINARY, &zero, 1},
        {"RR95Clouds", RR_SETTING_UINT32, video, 4},
        {"RR95Sky", RR_SETTING_UINT32, video, 4},
        {"RR95SkyFilter", RR_SETTING_UINT32, video, 4},
        {"RR95RacePicture", RR_SETTING_UINT32, video, 4},
        {"RR95BikeShadows", RR_SETTING_UINT32, video, 4},
        {"RR95InsetShape", RR_SETTING_UINT32, video, 4},
        {"RR95DistanceHaze", RR_SETTING_UINT32, video, 4},
        {"RR95RaceMusicSource", RR_SETTING_UINT32, video, 4},
        {"RR95RaceMusic", RR_SETTING_BINARY, &one, 1},
        {"RR95PS1Music", RR_SETTING_BINARY, &one, 1},
        {"RR95CDPlayer", RR_SETTING_UINT32, video, 4},
        {"RR95CDSpinNoise", RR_SETTING_BINARY, &one, 1},
        {"RR95CDRememberSettings", RR_SETTING_BINARY, &one, 1},
        {"RR95CDRememberSong", RR_SETTING_BINARY, &zero, 1},
        {"RR95CDOrder", RR_SETTING_UINT32, (uint8_t[]){2, 0, 0, 0}, 4},
        {"RR95CDRepeat", RR_SETTING_BINARY, &one, 1},
        {"RR95CDDisc", RR_SETTING_UINT32, (uint8_t[]){2, 0, 0, 0}, 4},
        {"RR95CDTrack", RR_SETTING_UINT32, (uint8_t[]){7, 0, 0, 0}, 4},
        {"RR95CDPosition", RR_SETTING_UINT32, (uint8_t[]){0x40, 0xe2, 0x01, 0}, 4},
        {"RR95PS1Engines", RR_SETTING_BINARY, &zero, 1},
        {"RR95RevAtStart", RR_SETTING_UINT32, video, 4},
        {"RR95Siren", RR_SETTING_UINT32, video, 4},
        {"RR95HQMusic", RR_SETTING_BINARY, &zero, 1},
        {"RR95FastMidiChanges", RR_SETTING_BINARY, &one, 1},
        {"RR95SkipMusicSilence", RR_SETTING_BINARY, &one, 1},
        {"RR95JessieVideoHQAudio", RR_SETTING_BINARY, &one, 1},
        {"RR95HQEffects", RR_SETTING_BINARY, &one, 1},
        {"RR95SkipIntroCredits", RR_SETTING_BINARY, &zero, 1},
        {"RR95GameInBackground", RR_SETTING_BINARY, &one, 1},
        {"RR95Opponents", RR_SETTING_UINT32, (uint8_t[]){250, 0, 0, 0}, 4},
        {"RR95StartPosition", RR_SETTING_UINT32, (uint8_t[]){0, 0, 0, 0}, 4},
        {"RR95CopFrequency", RR_SETTING_UINT32, (uint8_t[]){2, 0, 0, 0}, 4},
        {"RR95CopAggression", RR_SETTING_UINT32, (uint8_t[]){2, 0, 0, 0}, 4},
        {"RR95RiderAggression", RR_SETTING_UINT32, (uint8_t[]){3, 0, 0, 0}, 4},
        {"RR95OpponentOptions", RR_SETTING_BINARY, &one, 1},
        {"RR95KlubGrudgeFix", RR_SETTING_BINARY, &one, 1},
        {"RR95GrudgeSheet", RR_SETTING_BINARY, &zero, 1},
        {"RR95Native120Hz", RR_SETTING_BINARY, &one, 1},
        {"RR95FullRaceDetail", RR_SETTING_BINARY, &zero, 1},
        {"RR95DrawDistance", RR_SETTING_UINT32, (uint8_t[]){2, 0, 0, 0}, 4},
        {"RR95LeanFix", RR_SETTING_BINARY, &zero, 1},
        {"RR95PunchShadowFix", RR_SETTING_BINARY, &zero, 1},
        {"RR95FarTextureColors", RR_SETTING_BINARY, &zero, 1},
        {"RR95TiledBuildingEnds", RR_SETTING_BINARY, &zero, 1},
        {"RR95BikeMenuOrderRat", RR_SETTING_UINT32, (uint8_t[]){0, 0, 0, 0}, 4},
        {"RR95BikeMenuOrderSport", RR_SETTING_UINT32, video, 4},
        {"RR95BikeMenuOrderSuper", RR_SETTING_UINT32, (uint8_t[]){2, 0, 0, 0}, 4},
        {"RR95Achievements", RR_SETTING_UINT32, (uint8_t[]){1, 0, 0, 0}, 4},
        {"RR95SymmetricSteering", RR_SETTING_BINARY, &one, 1},
        {"RR95ForkCopFix", RR_SETTING_BINARY, &zero, 1},
        {"RR95CityPedestrianFix", RR_SETTING_BINARY, &zero, 1},
        {"RR95EveryRestroomPicture", RR_SETTING_BINARY, &one, 1},
        {"RR95MenuNavigation", RR_SETTING_BINARY, &one, 1},
        {"RR95PS1Controls", RR_SETTING_BINARY, &zero, 1},
        {"RR95Vibration", RR_SETTING_BINARY, &zero, 1},
        {"RR95TauntAngersRiders", RR_SETTING_BINARY, &one, 1},
        {"RR95Odometer", RR_SETTING_UINT32, (uint8_t[]){1, 0, 0, 0}, 4},
        {"RR95MenuMusicVolume", RR_SETTING_UINT32, (uint8_t[]){60, 0, 0, 0}, 4},
        {"RR95PedestrianVolume", RR_SETTING_UINT32, (uint8_t[]){82, 0, 0, 0}, 4},
        {"RR95VideoVolume", RR_SETTING_UINT32, (uint8_t[]){35, 0, 0, 0}, 4},
        {"RR95MenuMusicMuted", RR_SETTING_BINARY, &one, 1},
        {"RR95PedestrianMuted", RR_SETTING_BINARY, &zero, 1},
        {"RR95VideoMuted", RR_SETTING_BINARY, &one, 1},
        {"Inset", RR_SETTING_BINARY, &zero, 1},
        {"HiResBikers", RR_SETTING_BINARY, &one, 1},
        {"HiResCars", RR_SETTING_BINARY, &zero, 1},
        {"AlternateArtwork", RR_SETTING_BINARY, &one, 1},
        {"OpponentList", RR_SETTING_BINARY, &one, 1},
        {"RR95CourseMap", RR_SETTING_BINARY, &one, 1},
        {"MiniDash", RR_SETTING_BINARY, &two, 1},
        {"ChatState", RR_SETTING_BINARY, &one, 1},
        {"CheckDialup", RR_SETTING_BINARY, &one, 1},
        {"RR95LanAddress", RR_SETTING_STRING, "192.168.50.23", 14},
        {"VideoMode", RR_SETTING_UINT32, video, 4},
        {"Group", RR_SETTING_UINT32, group, 4},
        {"Track", RR_SETTING_UINT32, track, 4},
        {"Name", RR_SETTING_STRING, name, sizeof name},
        {"RR95RiderLivery", RR_SETTING_STRING, "helmet c81e1e +1, stripe own, suit pc 3, bike own, stripe matches suit", 71},
        {"RR95Livery1", RR_SETTING_STRING, "Outfit 1: helmet own, stripe own, suit own, bike own", 53},
        {"RR95Livery2", RR_SETTING_STRING, "Outfit 2: helmet own, stripe own, suit own, bike own", 53},
        {"RR95Livery3", RR_SETTING_STRING, "Outfit 3: helmet own, stripe own, suit own, bike own", 53},
        {"RR95Livery4", RR_SETTING_STRING, "Outfit 4: helmet own, stripe own, suit own, bike own", 53},
        {"RR95Livery5", RR_SETTING_STRING, "Outfit 5: helmet own, stripe own, suit own, bike own", 53},
        {"RR95Livery6", RR_SETTING_STRING, "Outfit 6: helmet own, stripe own, suit own, bike own", 53},
        {"RR95Livery7", RR_SETTING_STRING, "Outfit 7: helmet own, stripe own, suit own, bike own", 53},
        {"RR95Livery8", RR_SETTING_STRING, "Outfit 8: helmet own, stripe own, suit own, bike own", 53},
        {"ChatF1", RR_SETTING_STRING, tricky, sizeof tricky},
        {"ChatF2", RR_SETTING_STRING, plain, sizeof plain},
        {"ChatF3", RR_SETTING_STRING, "", 1},
        {"ChatF4", RR_SETTING_STRING, plain, sizeof plain},
        {"ChatF5", RR_SETTING_STRING, plain, sizeof plain},
        {"ChatF6", RR_SETTING_STRING, plain, sizeof plain},
        {"ChatF7", RR_SETTING_STRING, plain, sizeof plain},
        {"ChatF8", RR_SETTING_STRING, plain, sizeof plain},
        {"Controls", RR_SETTING_BINARY, controls, sizeof controls},
        {"RR95ClassicControls", RR_SETTING_BINARY, (uint8_t[]){1,3,0x28,5,4,8,7,2,0,0x26,6}, 11},
        {"RR95MusicControls", RR_SETTING_BINARY, (uint8_t[]){0x86,10,10}, 3},
        {"RR95TauntControls", RR_SETTING_BINARY, (uint8_t[]){0x74,9,9,1}, 4},
        {"Mixer", RR_SETTING_BINARY, mixer, sizeof mixer},
        {"Redial", RR_SETTING_STRING, "pb3", 4},
        {"Reconnect", RR_SETTING_STRING, "ipx1", 5},
        {"Mystery", RR_SETTING_BINARY, mystery, sizeof mystery},
        {"Unnamed", RR_SETTING_UINT32, video, 4},
    };
    const size_t count = sizeof values / sizeof values[0];
    for (size_t f = 0; f < rr_schema_field_count; ++f) {
        bool covered = false;
        for (size_t i = 0; i < count; ++i) {
            covered |= !strcmp(values[i].name, rr_schema_fields[f].value);
        }
        CHECK(covered);
    }
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    for (size_t i = 0; i < count; ++i) {
        set_value(store, RR95_GAME_KEY, values[i].name, values[i].type, values[i].data, values[i].bytes);
    }
    static const char entry[] = "Biff";
    set_value(store, RR95_GAME_KEY "\\Phonebook\\pb3", "Name", RR_SETTING_STRING, entry, sizeof entry);
    RRSettingsKey *hosts = NULL;
    CHECK(rr_settings_open_key(store, RR95_GAME_KEY "\\IPX Hosts", true, &hosts) == RR_OK);
    rr_settings_close_key(hosts);
    CHECK(rr_settings_close(store) == RR_OK);

    char *first = read_text(path);
    CHECK(first != NULL);
    if (!first) return;
    CHECK(has_line(first, "data_folder = C:\\Games\\Road Rash"));
    CHECK(has_line(first, "high_res_races = true"));
    CHECK(strstr(first, "race_height = 1080p") && has_line(first, "extended_resolutions = true"));
    CHECK(has_line(first, "high_res_cars = false"));
    CHECK(has_line(first, "videos = small            ; off, small, full"));
    CHECK(has_line(first, "dashboard = off           ; full, mini, off"));
    CHECK(has_line(first, "chat = small              ; off, small, large"));
    CHECK(has_line(first, "opponents = 250           ; computer riders, 0 to 250; 14 is the original"));
    CHECK(has_line(first, "start_position = 0        ; 0: original grid, or your place from 1 to opponents + 1"));
    CHECK(has_line(first, "cop_frequency = lots      ; off, normal, more, lots"));
    CHECK(has_line(first, "cop_aggression = mean     ; calm, normal, mean"));
    CHECK(has_line(first, "rider_aggression = none   ; none, calm, normal, mean"));
    CHECK(has_line(first, "check_dialup = true"));
    CHECK(has_line(first, "lan_address = 192.168.50.23 ; auto, or this PC's IPv4 address to use for LAN races"));
    CHECK(has_line(first, "group = 5                 ; 0 to 5"));
    CHECK(has_line(first, "track = 13                ; 0 to 13"));
    CHECK(strstr(first, "\ncd_order = shuffle_all") && strstr(first, "\ncd_repeat = true"));
    CHECK(strstr(first, "\ncd_disc = band") && strstr(first, "\ncd_track = 7 ") && strstr(first, "\ncd_position = 123456 "));
    CHECK(has_line(first, "cd_remember_settings = true") && has_line(first, "cd_remember_song = false"));
    CHECK(has_line(first, "name = Natasha            ; up to 19 characters"));
    CHECK(has_line(first, "rider_livery = helmet c81e1e +1, stripe own, suit pc 3, bike own, stripe matches suit ; the colors from Options > Gameplay > Custom Rider"));
    CHECK(has_line(first, "livery_8 = Outfit 8: helmet own, stripe own, suit own, bike own"));
    CHECK(has_line(first, "rider_colors = false"));
    CHECK(has_line(first, "rider_colors_auto_spin = false"));
    CHECK(has_line(first, "chat_f1 = \" Eat \\\"dirt\\\" ; loser\\x01 \""));
    CHECK(has_line(first, "chat_f2 = Nice bike"));
    CHECK(has_line(first, "chat_f3 ="));
    CHECK(has_line(first, "controls = 00 94 00 96 00 93 00 84 00 6e 00 85 00 0d 00 20 00 64 00 95 00 81"));
    CHECK(has_line(first, "music_controls = 86 0a 0a"));
    CHECK(has_line(first, "last_dialed = pb3"));
    CHECK(has_line(first, "last_ipx_host = ipx1"));
    CHECK(has_line(first, "\"Mystery\"=binary:de ad 00"));
    CHECK(has_line(first, "\"Unnamed\"=uint32:01 00 00 00"));
    CHECK(has_line(first, "[Features]"));
    CHECK(strstr(first, "units = imperial") != NULL);
#ifdef RR95_PORTABLE_GDI
    CHECK(strstr(first, "\nmenu_fonts = windows") != NULL);
#endif
    CHECK(has_line(first, "native_120hz = true"));
    CHECK(has_line(first, "full_race_detail = false"));
    CHECK(has_line(first, "draw_distance = very_high ; normal (100%), high (150%), very_high (200%)"));
    const char *const retired[] = {"unit_selection", "language_selection", "options_shadow", "options_categories",
        "menu_help_shadow_fix", "frame_limiter", "race_pause_controls", "gamepad_glyphs"};
    for (size_t i = 0; i < sizeof retired / sizeof *retired; ++i) CHECK(!strstr(first, retired[i]));
    CHECK(strstr(first, "frame_limit = 30") != NULL);
    CHECK(has_line(first, "sky = saturn              ; flat, saturn"));
    CHECK(has_line(first, "sky_filter = crisp        ; smooth, crisp"));
    CHECK(has_line(first, "race_picture = smooth     ; crisp, smooth"));
    CHECK(has_line(first, "bike_shadows = 3do        ; solid, 3do"));
    CHECK(has_line(first, "distance_haze = 3do       ; off, 3do"));
    CHECK(has_line(first, "skip_intro_and_credits = false"));
    CHECK(has_line(first, "game_in_background = true"));
    CHECK(!strstr(first, "audio_in_background") && !strstr(first, "controller_in_background"));
    CHECK(has_line(first, "klub_grudge_fix = true"));
    CHECK(has_line(first, "grudge_sheet = false"));
    CHECK(has_line(first, "lean_fix = false"));
    CHECK(has_line(first, "punch_shadow_fix = false"));
    CHECK(has_line(first, "far_texture_colors = false"));
    CHECK(has_line(first, "tiled_building_ends = false"));
    CHECK(has_line(first, "bike_menu_order_rat = original ; original, left_to_right, right_to_left"));
    CHECK(has_line(first, "bike_menu_order_sport = left_to_right ; original, left_to_right, right_to_left"));
    CHECK(has_line(first, "bike_menu_order_super = right_to_left ; original, left_to_right, right_to_left"));
    CHECK(has_line(first, "achievements = quiet      ; on, quiet (no pop-ups), off (nothing is tracked)"));
    CHECK(has_line(first, "symmetric_steering = true"));
    CHECK(has_line(first, "fork_cop_fix = false"));
    CHECK(has_line(first, "city_pedestrian_fix = false"));
    CHECK(has_line(first, "every_restroom_picture = true"));
    CHECK(has_line(first, "vibration = false"));
    CHECK(has_line(first, "menu_navigation = true"));
    CHECK(strstr(first, "odometer = remaining") != NULL);
    CHECK(has_line(first, "[Sound]"));
    CHECK(strstr(first, "menu_music_volume = 60") != NULL);
    CHECK(strstr(first, "pedestrian_volume = 82") != NULL);
    CHECK(strstr(first, "video_volume = 35") != NULL && has_line(first, "video_muted = true"));
    CHECK(has_line(first, "[HKEY_LOCAL_MACHINE\\SOFTWARE\\Electronic Arts\\RoadRash 95\\Phonebook\\pb3]"));
    CHECK(has_line(first, "\"Name\"=string:\"Biff\\x00\""));
    CHECK(has_line(first, "[HKEY_LOCAL_MACHINE\\SOFTWARE\\Electronic Arts\\RoadRash 95\\IPX Hosts]"));
    CHECK(!strstr(first, "\"HiRes\"") && !strstr(first, "\"Path\"") && !strstr(first, "[HKEY_LOCAL_MACHINE]"));

    store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_settings_warning_count(store) == 0);
    for (size_t i = 0; i < count; ++i) {
        CHECK(value_is(store, RR95_GAME_KEY, values[i].name, values[i].type, values[i].data, values[i].bytes));
    }
    CHECK(value_is(store, RR95_GAME_KEY "\\Phonebook\\pb3", "Name", RR_SETTING_STRING, entry, sizeof entry));
    hosts = NULL;
    CHECK(rr_settings_open_key(store, RR95_GAME_KEY "\\IPX Hosts", false, &hosts) == RR_OK);
    rr_settings_close_key(hosts);
    set_value(store, RR95_GAME_KEY, "VideoMode", RR_SETTING_BINARY, (uint8_t[]){0, 0, 0, 0}, 4);
    CHECK(rr_settings_close(store) == RR_OK);
    char *second = read_text(path);
    CHECK(second && has_line(second, "videos = off              ; off, small, full"));
    store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(DWORD_IS(store, "VideoMode", 0));
    set_value(store, RR95_GAME_KEY, "VideoMode", RR_SETTING_UINT32, video, 4);
    CHECK(rr_settings_close(store) == RR_OK);
    char *third = read_text(path);
    CHECK(third && !strcmp(first, third));
    free(first);
    free(second);
    free(third);
}

static void test_forgiving(const char *directory)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/forgiving.ini", directory);
    static const char start[] = "\xef\xbb\xbf; written by hand\r\n\r\n[ display ]\r\nHIGH_RES_RACES = Yes\r\n";
    write_text(path,
               "\xef\xbb\xbf; written by hand\r\n"
               "\r\n"
               "[ display ]\r\n"
               "HIGH_RES_RACES = Yes\r\n"
               "inset_view=ON   ; inline note\r\n"
               "\thigh_res_bikers\t=\t0\r\n"
               "high_res_cars = FALSE\r\n"
               "alternate_artwork = 1 # hash note\r\n"
               "videos = Small\r\n"
               "# hash comment\r\n"
               "[RACE]\r\n"
               "dashboard = MINI\r\n"
               "chat = 2\r\n"
               "opponent_list = no\r\n"
               "[Player]\r\n"
               "name = \"  Max;Pain \"\r\n"
               "[Music]\r\n"
               "group = +3\r\n"
               "track = 07\r\n"
               "[Game files]\r\n"
               "data_folder = D:\\Road;Rash # here\r\n");
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    if (!store) return;
    CHECK(rr_settings_warning_count(store) == 0);
    CHECK(FLAG_IS(store, "HiRes", 1));
    CHECK(FLAG_IS(store, "Inset", 1));
    CHECK(FLAG_IS(store, "HiResBikers", 0));
    CHECK(FLAG_IS(store, "HiResCars", 0));
    CHECK(FLAG_IS(store, "AlternateArtwork", 1));
    CHECK(DWORD_IS(store, "VideoMode", 1));
    CHECK(FLAG_IS(store, "MiniDash", 1));
    CHECK(FLAG_IS(store, "ChatState", 2));
    CHECK(FLAG_IS(store, "OpponentList", 0));
    CHECK(TEXT_IS(store, "Name", "  Max;Pain "));
    CHECK(DWORD_IS(store, "Group", 3));
    CHECK(DWORD_IS(store, "Track", 7));
    CHECK(TEXT_IS(store, "Path", "D:\\Road;Rash"));
    CHECK(rr_settings_close(store) == RR_OK);
    char *text = read_text(path);
    CHECK(text && !strncmp(text, start, sizeof start - 1));
    CHECK(text && has_line(text, "track = 07") && has_line(text, "[Features]"));
    CHECK(text && strstr(text, "[Features]\r\n"));
    free(text);
}

static void test_comment_preservation(const char *directory)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/comments.ini", directory);
    write_text(path,
               "; my own notes stay put\n"
               "\n"
               "[Music]\n"
               "track = 4     ; my favorite\n"
               "group = 1\n"
               "\n"
               "[Display]\n"
               "; graphics\n"
               "videos = small   ; keep this note\n"
               "high_res_races = yes\n"
               "\n"
               "[Player]\n"
               "name = Biff ; who I am\n"
               "\n"
               "[Features]\n"
               "future_switch = on\n"
               "\n"
               "[Mine]\n"
               "anything = goes\n");
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    if (!store) return;
    CHECK(rr_settings_warning_count(store) == 1);
    set_value(store, RR95_GAME_KEY, "Track", RR_SETTING_BINARY, (uint8_t[]){9, 0, 0, 0}, 4);
    set_value(store, RR95_GAME_KEY, "Name", RR_SETTING_STRING, "Zed", 4);
    set_value(store, RR95_GAME_KEY, "HiResCars", RR_SETTING_BINARY, (uint8_t[]){1}, 1);
    set_value(store, RR95_GAME_KEY, "ChatF1", RR_SETTING_STRING, "Hi", 3);
    CHECK(rr_settings_close(store) == RR_OK);
    static const char expected[] =
        "; my own notes stay put\n"
        "\n"
        "[Music]\n"
        "track = 9     ; my favorite\n"
        "group = 1\n"
        "\n"
        "[Display]\n"
        "; graphics\n"
        "videos = small   ; keep this note\n"
        "high_res_races = yes\n"
        "high_res_cars = true\n"
        "\n"
        "[Player]\n"
        "name = Zed  ; who I am\n"
        "\n"
        "[Features]\n"
        "future_switch = on\n"
        "\n"
        "[Mine]\n"
        "anything = goes\n"
        "\n"
        "[Game files]\n"
        "; Where your Road Rash files are. rr95 finds them and keeps the folder here.\n"
        "\n"
        "[Race]\n"
        "\n"
        "[Multiplayer]\n"
        "; chat_f1 to chat_f8 appear once you set the quick chat lines in the game.\n"
        "chat_f1 = Hi\n"
        "\n"
        "[Sound]\n"
        "; Sound Mix levels (0 to 100) and independent mutes.\n"
        "\n"
        "[Language]\n"
        "; Automatic follows the system language, with English as the fallback.\n"
        "\n"
        "[Saved by the game, do not edit]\n"
        "; Control bindings, mixer levels and anything rr95 has no name for yet.\n";
    char *text = read_text(path);
    CHECK(text && !strcmp(text, expected));
    if (text && strcmp(text, expected)) {
        fprintf(stderr, "comment preservation wrote:\n%s\n", text);
    }
    free(text);
    store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_settings_warning_count(store) == 1);
    CHECK(rr_settings_close(store) == RR_OK);
    text = read_text(path);
    CHECK(text && !strcmp(text, expected));
    free(text);
}

static void test_old_format_upgrade(const char *directory)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/legacy.ini", directory);
    write_text(path,
               "; rr95 settings. Values keep their exact bytes: string:\"...\", uint32:LE, binary:hex\n"
               "\n[HKEY_LOCAL_MACHINE]\n"
               "\n[HKEY_LOCAL_MACHINE\\SOFTWARE]\n"
               "\n[HKEY_LOCAL_MACHINE\\SOFTWARE\\Electronic Arts]\n"
               "\n[HKEY_LOCAL_MACHINE\\SOFTWARE\\Electronic Arts\\RoadRash 95]\n"
               "\"Path\"=string:\"C:\\\\Games\\\\ROADRASH\\x00\"\n"
               "\"HiRes\"=binary:01\n"
               "\"HiResBikers\"=binary:01\n"
               "\"HiResCars\"=binary:01\n"
               "\"Inset\"=binary:00\n"
               "\"AlternateArtwork\"=binary:00\n"
               "\"OpponentList\"=binary:00\n"
               "\"MiniDash\"=binary:01\n"
               "\"ChatState\"=binary:00\n"
               "\"CheckDialup\"=binary:00\n"
               "\"VideoMode\"=uint32:02 00 00 00\n"
               "\"Group\"=binary:03 00 00 00\n"
               "\"Track\"=uint32:00 00 00 00\n"
               "\"Controls\"=binary:00 94 00 96\n"
               "\"Inset2\"=binary:07\n"
               "\"HiResCars2\"=string:\"x\\x00\"\n"
               "\n[HKEY_LOCAL_MACHINE\\SOFTWARE\\Electronic Arts\\RoadRash 95\\Phonebook]\n"
               "\n[HKEY_LOCAL_MACHINE\\SOFTWARE\\Electronic Arts\\RoadRash 95\\Phonebook\\a1]\n"
               "\"Number\"=string:\"555\\x00\"\n");
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    if (!store) return;
    CHECK(TEXT_IS(store, "Path", "C:\\Games\\ROADRASH"));
    CHECK(FLAG_IS(store, "MiniDash", 1));
    CHECK(value_is(store, RR95_GAME_KEY, "Group", RR_SETTING_BINARY, (uint8_t[]){3, 0, 0, 0}, 4));
    CHECK(rr_settings_flush(store) == RR_OK);
    char *text = read_text(path);
    CHECK(text && !strncmp(text, "; Road Rash settings for rr95.", 30));
    CHECK(text && has_line(text, "data_folder = C:\\Games\\ROADRASH"));
    CHECK(text && has_line(text, "dashboard = mini          ; full, mini, off"));
    CHECK(text && has_line(text, "group = 3                 ; 0 to 5"));
    CHECK(text && has_line(text, "controls = 00 94 00 96"));
    CHECK(text && has_line(text, "\"Inset2\"=binary:07"));
    CHECK(text && has_line(text, "\"HiResCars2\"=string:\"x\\x00\""));
    CHECK(text && has_line(text, "[HKEY_LOCAL_MACHINE\\SOFTWARE\\Electronic Arts\\RoadRash 95\\Phonebook\\a1]"));
    CHECK(text && !strstr(text, "Values keep their exact bytes") && !strstr(text, "\"HiRes\"=") &&
          !strstr(text, "[HKEY_LOCAL_MACHINE\\SOFTWARE]") &&
          !strstr(text, "[HKEY_LOCAL_MACHINE\\SOFTWARE\\Electronic Arts\\RoadRash 95]"));
    CHECK(rr_settings_close(store) == RR_OK);
    store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_settings_warning_count(store) == 0);
    CHECK(TEXT_IS(store, "Path", "C:\\Games\\ROADRASH"));
    CHECK(FLAG_IS(store, "HiRes", 1) && FLAG_IS(store, "Inset", 0) && FLAG_IS(store, "MiniDash", 1));
    CHECK(DWORD_IS(store, "VideoMode", 2) && DWORD_IS(store, "Group", 3) && DWORD_IS(store, "Track", 0));
    CHECK(value_is(store, RR95_GAME_KEY, "Controls", RR_SETTING_BINARY, (uint8_t[]){0, 0x94, 0, 0x96}, 4));
    CHECK(value_is(store, RR95_GAME_KEY, "Inset2", RR_SETTING_BINARY, (uint8_t[]){7}, 1));
    CHECK(value_is(store, RR95_GAME_KEY "\\Phonebook\\a1", "Number", RR_SETTING_STRING, "555", 4));
    RRSettingsKey *book = NULL;
    CHECK(rr_settings_open_key(store, RR95_GAME_KEY "\\Phonebook", false, &book) == RR_OK);
    rr_settings_close_key(book);
    CHECK(rr_settings_close(store) == RR_OK);
    char *again = read_text(path);
    CHECK(text && again && !strcmp(text, again));
    free(text);
    free(again);
}

static void test_clamping(const char *directory)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/clamp.ini", directory);
    write_text(path,
               "stray = 1\n"
               "[Display]\n"
               "high_res_races = maybe\n"
               "videos = 7\n"
               "inset_view\n"
               "[Race]\n"
               "dashboard = 99\n"
               "chat = loud\n"
               "[Player]\n"
               "name = ABCDEFGHIJKLMNOPQRSTUVWXYZ\n"
               "[Music]\n"
               "group = 9\n"
               "track = -4\n"
               "mystery = 1\n"
               "[Bogus]\n"
               "what = ever\n"
               "[Saved by the game, do not edit]\n"
               "controls = zz\n"
               "mixer = \"unterminated\n"
               "\"HiResBikers\"=binary:05\n");
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    if (!store) return;
    CHECK(rr_settings_warning_count(store) == 13);
    for (size_t i = 0; i < rr_settings_warning_count(store); ++i) {
        CHECK(rr_settings_warning(store, i) && !strncmp(rr_settings_warning(store, i), "line ", 5));
    }
    CHECK(rr_settings_warning(store, 99) == NULL);
    CHECK(value_missing(store, "HiRes"));
    CHECK(DWORD_IS(store, "VideoMode", 2));
    CHECK(FLAG_IS(store, "MiniDash", 2));
    CHECK(value_missing(store, "ChatState"));
    CHECK(TEXT_IS(store, "Name", "ABCDEFGHIJKLMNOPQRS"));
    CHECK(DWORD_IS(store, "Group", 5));
    CHECK(DWORD_IS(store, "Track", 0));
    CHECK(value_missing(store, "Controls") && value_missing(store, "Mixer"));
    CHECK(FLAG_IS(store, "HiResBikers", 5));
    CHECK(rr95_seed_registry_defaults(store, "D:\\RR") == RR_OK);
    CHECK(FLAG_IS(store, "HiRes", 1) && FLAG_IS(store, "ChatState", 0));
    CHECK(rr_settings_close(store) == RR_OK);
    char *text = read_text(path);
    CHECK(text != NULL);
    if (!text) return;
    CHECK(has_line(text, "stray = 1") && has_line(text, "inset_view") && has_line(text, "what = ever"));
    CHECK(has_line(text, "high_res_races = true") && has_line(text, "videos = full"));
    CHECK(has_line(text, "dashboard = off") && has_line(text, "chat = off"));
    CHECK(has_line(text, "name = ABCDEFGHIJKLMNOPQRS"));
    CHECK(has_line(text, "group = 5") && has_line(text, "track = 0") && has_line(text, "mystery = 1"));
    CHECK(has_line(text, "controls = zz") && has_line(text, "mixer = \"unterminated"));
    CHECK(has_line(text, "\"HiResBikers\"=binary:05") && !strstr(text, "high_res_bikers"));
    free(text);
    store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(FLAG_IS(store, "HiResBikers", 5) && DWORD_IS(store, "Group", 5));
    CHECK(rr_settings_close(store) == RR_OK);
}

static void test_first_run_file(const char *directory)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/first.ini", directory);
    remove(path);
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_seed_registry_defaults(store, "C:\\Games\\Road Rash") == RR_OK);
    CHECK(rr_settings_close(store) == RR_OK);
    static const char expected[] =
        "; Road Rash settings for rr95. Edit this file while the game is closed.\n"
        "; Switches take true or false (yes/no, on/off and 1/0 work too). Other settings\n"
        "; take a number or one of the words listed beside them.\n"
        "\n"
        "[Game files]\n"
        "; Where your Road Rash files are. rr95 finds them and keeps the folder here.\n"
        "data_folder = C:\\Games\\Road Rash\n"
        "\n"
        "[Display]\n"
        "high_res_races = true\n"
        "inset_view = false\n"
        "high_res_bikers = true\n"
        "high_res_cars = true\n"
        "alternate_artwork = false\n"
        "videos = full             ; off, small, full\n"
        "\n"
        "[Race]\n"
        "dashboard = full          ; full, mini, off\n"
        "opponent_list = false\n"
        "chat = off                ; off, small, large\n"
        "\n"
        "[Multiplayer]\n"
        "; chat_f1 to chat_f8 appear once you set the quick chat lines in the game.\n"
        "check_dialup = false\n"
        "\n"
        "[Player]\n"
        "; name appears once you enter it in the game.\n"
        "\n"
        "[Music]\n"
        "; The jukebox group and track the game played last.\n"
        "group = 0                 ; 0 to 5\n"
        "track = 0                 ; 0 to 13\n"
        "\n"
        "[Sound]\n"
        "; Sound Mix levels (0 to 100) and independent mutes.\n"
        "\n"
        "[Language]\n"
        "; Automatic follows the system language, with English as the fallback.\n"
        "\n"
        "[Features]\n"
        "; Optional rr95 features. Turn a switch off to restore the original behavior.\n"
        "\n"
        "[Saved by the game, do not edit]\n"
        "; Control bindings, mixer levels and anything rr95 has no name for yet.\n";
    char *text = read_text(path);
    CHECK(text && !strcmp(text, expected));
    if (text && strcmp(text, expected)) {
        fprintf(stderr, "first run wrote:\n%s\n", text);
    }
    free(text);
}

static void test_retired_note(const char *directory)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/retired.ini", directory);
    write_text(path,
               "[Game files]\n"
               "; Set from --data-dir every time the game starts.\n"
               "data_folder = C:\\Games\\Road Rash\n"
               "; Set from --data-dir every time the game starts, as I noted.\n");
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr_settings_close(store) == RR_OK);
    char *text = read_text(path);
    CHECK(text && has_line(text, "; Where your Road Rash files are. rr95 finds them and keeps the folder here."));
    CHECK(text && !has_line(text, "; Set from --data-dir every time the game starts."));
    CHECK(text && has_line(text, "; Set from --data-dir every time the game starts, as I noted."));
    CHECK(text && has_line(text, "data_folder = C:\\Games\\Road Rash"));
    free(text);
}

static bool fit_is(uint32_t output_width, uint32_t output_height, uint32_t width, uint32_t height, bool whole,
                   int32_t x, int32_t y, uint32_t w, uint32_t h)
{
    RRLayoutRect r = rr_wide_fit(output_width, output_height, width, height, whole);
    if (r.x == x && r.y == y && (uint32_t)r.width == w && (uint32_t)r.height == h) return true;
    fprintf(stderr, "fit %ux%u in %ux%u: %d,%d %dx%d\n", width, height, output_width, output_height, r.x, r.y,
            r.width, r.height);
    return false;
}

static void test_video_fit(void)
{
    CHECK(fit_is(1920, 1080, 1458, 1080, false, 231, 0, 1458, 1080));
    CHECK(fit_is(2560, 1440, 1458, 1080, false, 308, 0, 1944, 1440));
    CHECK(fit_is(3440, 1440, 1458, 1080, false, 748, 0, 1944, 1440));
    CHECK(fit_is(1280, 960, 1458, 1080, false, 0, 6, 1280, 948));
    CHECK(fit_is(800, 1000, 1458, 1080, false, 0, 203, 800, 593));
    CHECK(fit_is(1920, 1080, 320, 192, false, 60, 0, 1800, 1080));
    CHECK(fit_is(1920, 1080, 320, 192, true, 160, 60, 1600, 960));
    CHECK(fit_is(1920, 1080, 320, 172, true, 0, 24, 1920, 1032));
    CHECK(fit_is(1280, 960, 320, 192, true, 0, 96, 1280, 768));
    CHECK(fit_is(300, 200, 320, 192, true, 0, 10, 300, 180));
    CHECK(fit_is(1458, 1080, 1458, 1080, true, 0, 0, 1458, 1080));
    CHECK(fit_is(0, 1080, 1458, 1080, false, 0, 0, 0, 0));
    CHECK(fit_is(1920, 1080, 0, 1080, true, 0, 0, 0, 0));
}

int main(int argc, char **argv)
{
    const char *directory = argc > 1 ? argv[1] : ".";
    if (argc > 1) {
#ifdef _WIN32
        char command[1100];
        snprintf(command, sizeof command, "mkdir \"%s\" 2>nul", directory);
        system(command);
#else
        mkdir(directory, 0777);
#endif
    }
    test_pixels();
    test_video_fit();
    test_keys();
    test_settings(directory);
    test_registry_defaults(directory);
    test_friendly_round_trip(directory);
    test_forgiving(directory);
    test_comment_preservation(directory);
    test_old_format_upgrade(directory);
    test_clamping(directory);
    test_first_run_file(directory);
    test_retired_note(directory);
    if (failures) {
        fprintf(stderr, "%d port unit checks failed\n", failures);
        return 1;
    }
    puts("Pixel conversion, video fit, key mapping, rr95.ini round trips, the friendly format, the upgrade and first-run defaults passed.");
    return 0;
}
