#include "../src/features/sound_mix.h"
#include "../src/compat/sound_mix_bridge.h"
#include "../src/settings/settings_schema.h"
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "MIXERUI.H"
#include "RECORDS.H"
#include "GAMEEVENT.H"
#include "SOUNDLOAD.H"

static int failures;
enum { SFX_VOICE_ID_BIAS = 68 };
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

DWORD g_aMixerRows[7][6] = {{3002, 3003, 3004, 3001, 100, 0}, {3007, 3008, 3009, 3006, 80, 0},
                            {3017, 3018, 3019, 3016, 80, 0}, {3027, 3028, 3029, 3026, 80, 0},
                            {3012, 3013, 3014, 3011, 80, 0}, {3022, 3023, 3024, 3021, 80, 0},
                            {3032, 3033, 3034, 3031, 80, 0}};
BYTE g_bSwapSpeakers, g_bMixerHeader = 7;
DWORD g_adwRaceMixLevels[10];
LPDIRECTSOUNDBUFFER g_pMusicBuffer;
struct Racer *g_pPlayerRacer;
SoundStreamTable g_SoundEffectTable;
DWORD g_dwPlayerVoiceOffset;
extern LONG g_alMusicVolumeCurve[128];
static struct AudioEvent queue[8];
static int queued, played, last_volume = -1, last_track = -1;
static LONG music_volume = 1;
static SoundEffect tracks[SOUND_EFFECT_SLOTS];

void PauseMusicStream(void) {}
int ResumeMusicStream(void) { return 0; }
struct AudioEvent *DequeueAudioEvent(void) { return queued ? &queue[--queued] : NULL; }
int GetRandomInt(void) { return 0; }
void __fastcall CalculateAudioProperties(struct Racer *racer, struct AudioEvent *event, int *frequency, int *volume, int *pan)
{ (void)racer; (void)event; *frequency = 0x2b11; *volume = 0; *pan = 0; }
void __fastcall ProcessRiderSlideLoop(struct AudioEvent *event) { (void)event; }
void __fastcall ProcessCopSiren(struct AudioEvent *event) { (void)event; }
void __fastcall PlayOffRoadSkidSound(struct AudioEvent *event) { (void)event; }
void __fastcall PlayAudioStream(SoundEffect *track, int volume, int pan, int frequency, DWORD flags)
{
    (void)pan; (void)frequency; (void)flags;
    ++played;
    last_volume = volume;
    last_track = track ? (int)(track - tracks) : -1;
}
void UpdateMusicVolume(void);
void ProcessAudioEvents(void);

static HRESULT STDMETHODCALLTYPE fake_set_volume(IDirectSoundBuffer *buffer, LONG volume)
{
    (void)buffer;
    music_volume = volume;
    return 0;
}

static double decibels(int volume) { return volume * 100.0 / 16384.0 - 100.0; }

static void post(int type, int voice)
{
    memset(&queue[queued], 0, sizeof queue[queued]);
    queue[queued].nType = type;
    queue[queued].nZ = voice;
    ++queued;
}

static int pedestrian_play(void)
{
    played = 0;
    last_volume = -1;
    post(22, SFX_VOICE_ID_BIAS + 5);
    ProcessAudioEvents();
    return played ? last_volume : 0;
}

static bool stored(RRSettings *settings, const char *name, const void *data, size_t bytes)
{
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) != RR_OK) return false;
    uint8_t value[64];
    size_t size = sizeof value;
    RRSettingType type;
    RRStatus status = rr_settings_get(key, name, &type, value, &size);
    rr_settings_close_key(key);
    return status == RR_OK && size == bytes && !memcmp(value, data, bytes);
}

static bool mixer_absent(RRSettings *settings)
{
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) != RR_OK) return false;
    uint8_t value[64];
    size_t size = sizeof value;
    RRSettingType type;
    RRStatus status = rr_settings_get(key, "Mixer", &type, value, &size);
    rr_settings_close_key(key);
    return status == RR_ERROR_NOT_FOUND;
}

static RRSettings *old_mix(const char *path, int interface_level, bool interface_muted, int menu_music)
{
    remove(path);
    RRSettings *settings = NULL;
    if (rr_settings_open(path, &settings) != RR_OK) return NULL;
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) == RR_OK);
    uint8_t blob[64] = {7};
    for (int row = 0; row < 7; ++row) blob[8 + row * 8] = (uint8_t)(70 + row);
    blob[16] = (uint8_t)interface_level;
    blob[20] = interface_muted;
    CHECK(rr_settings_set(key, "Mixer", RR_SETTING_BINARY, blob, sizeof blob) == RR_OK);
    if (menu_music >= 0) {
        const uint8_t level[4] = {(uint8_t)menu_music, 0, 0, 0};
        CHECK(rr_settings_set(key, "RR95MenuMusicVolume", RR_SETTING_BINARY, level, sizeof level) == RR_OK);
    }
    rr_settings_close_key(key);
    g_aMixerRows[1][4] = (DWORD)interface_level;
    g_aMixerRows[1][5] = interface_muted;
    return settings;
}

static void test_interface_fold(const char *path)
{
    uint8_t folded[64] = {7};
    for (int row = 0; row < 7; ++row) folded[8 + row * 8] = (uint8_t)(70 + row);
    folded[16] = 100;
    const uint8_t zero[1] = {0}, one[1] = {1}, thirty[4] = {30, 0, 0, 0}, seventy[4] = {70, 0, 0, 0},
                  fifty_six[4] = {56, 0, 0, 0}, eighty[4] = {80, 0, 0, 0};

    RRSettings *settings = old_mix(path, 50, false, 60);
    CHECK(settings && rr95_sound_mix_startup(settings));
    CHECK(rr95_menu_music_volume() == 30 && !rr95_menu_music_muted() && !rr95_video_muted());
    CHECK(rr95_video_volume() == 80 && rr95_pedestrian_volume() == 80);
    CHECK(g_aMixerRows[1][4] == 100 && !g_aMixerRows[1][5]);
    CHECK(stored(settings, "Mixer", folded, 64) && stored(settings, "RR95MenuMusicVolume", thirty, 4));
    CHECK(stored(settings, "RR95MenuMusicMuted", zero, 1) && stored(settings, "RR95VideoMuted", zero, 1));
    CHECK(rr95_sound_mix_startup(settings) && rr95_menu_music_volume() == 30);
    CHECK(stored(settings, "Mixer", folded, 64) && stored(settings, "RR95MenuMusicVolume", thirty, 4));
    CHECK(rr_settings_close(settings) == RR_OK);
    settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_sound_mix_startup(settings));
    CHECK(rr95_menu_music_volume() == 30 && !rr95_menu_music_muted() && stored(settings, "Mixer", folded, 64));
    CHECK(rr_settings_close(settings) == RR_OK);

    settings = old_mix(path, 70, true, -1);
    CHECK(settings && rr95_sound_mix_startup(settings));
    CHECK(rr95_menu_music_volume() == 70 && rr95_menu_music_muted() && rr95_video_muted());
    CHECK(rr95_video_volume() == 80 && !rr95_pedestrian_muted());
    CHECK(g_aMixerRows[1][4] == 100 && !g_aMixerRows[1][5]);
    CHECK(stored(settings, "Mixer", folded, 64) && stored(settings, "RR95MenuMusicVolume", seventy, 4));
    CHECK(stored(settings, "RR95MenuMusicMuted", one, 1) && stored(settings, "RR95VideoMuted", one, 1));
    CHECK(stored(settings, "RR95PedestrianMuted", zero, 1));
    CHECK(rr95_sound_mix_startup(settings) && rr95_menu_music_volume() == 70);
    CHECK(rr95_menu_music_muted() && rr95_video_muted() && stored(settings, "Mixer", folded, 64));
    CHECK(rr_settings_close(settings) == RR_OK);

    settings = old_mix(path, 70, true, 80);
    CHECK(settings && rr95_sound_mix_startup(settings));
    CHECK(rr95_menu_music_volume() == 56 && rr95_menu_music_muted() && rr95_video_muted());
    CHECK(stored(settings, "RR95MenuMusicVolume", fifty_six, 4) && stored(settings, "RR95VideoMuted", one, 1));
    CHECK(rr_settings_close(settings) == RR_OK);

    settings = old_mix(path, 100, false, 80);
    CHECK(settings && rr95_sound_mix_startup(settings));
    CHECK(rr95_menu_music_volume() == 80 && !rr95_menu_music_muted() && !rr95_video_muted());
    CHECK(stored(settings, "Mixer", folded, 64) && stored(settings, "RR95MenuMusicVolume", eighty, 4));
    CHECK(rr_settings_close(settings) == RR_OK);

    remove(path);
    settings = NULL;
    g_aMixerRows[1][4] = 80;
    g_aMixerRows[1][5] = 1;
    CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_sound_mix_startup(settings));
    CHECK(rr95_menu_music_volume() == 80 && !rr95_menu_music_muted() && !rr95_video_muted());
    CHECK(mixer_absent(settings) && stored(settings, "RR95MenuMusicVolume", eighty, 4));
    CHECK(g_aMixerRows[1][4] == 100 && !g_aMixerRows[1][5]);
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(path);
    printf("Interface fold: 50 into Menu Music 60 gives 30, a muted 70 with no Menu Music gives 70 and mutes "
           "videos too; a second start changes nothing; no saved mix keeps 80\n");
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "sound-mix-test.ini";
    remove(path);
    for (int i = 0; i < SOUND_EFFECT_SLOTS; ++i) g_SoundEffectTable.apTracks[i] = &tracks[i];
    static IDirectSoundBufferVtbl vtbl;
    vtbl.SetVolume = fake_set_volume;
    IDirectSoundBuffer buffer = {&vtbl};
    g_pMusicBuffer = &buffer;
    static struct Racer racer;
    g_pPlayerRacer = &racer;

    RRSettings *settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_sound_mix_startup(settings));
    CHECK(rr95_menu_music_volume() == 80 && rr95_pedestrian_volume() == 80 && rr95_video_volume() == 80);
    const uint8_t menu_default[4] = {80, 0, 0, 0}, eighty_two[4] = {80, 0, 0, 0};
    CHECK(stored(settings, "RR95MenuMusicVolume", menu_default, 4) && stored(settings, "RR95PedestrianVolume", eighty_two, 4));
    CHECK(stored(settings, "RR95VideoVolume", menu_default, 4));
    const uint8_t zero[1] = {0};
    CHECK(stored(settings, "RR95MenuMusicMuted", zero, 1) && stored(settings, "RR95PedestrianMuted", zero, 1));
    CHECK(stored(settings, "RR95VideoMuted", zero, 1));

    UpdateMusicVolume();
    LONG full = music_volume;
    CHECK(!rr95_menu_music_muted() && !rr95_pedestrian_muted() && !rr95_video_muted());
    rr95_sound_mix_mute(true, false, false);
    UpdateMusicVolume();
    CHECK(music_volume < full && rr95_menu_music_level() == 0 && rr95_menu_music_volume() == 80);
    rr95_sound_mix_mute(false, false, false);
    UpdateMusicVolume();
    CHECK(music_volume == full);
    CHECK(rr95_menu_music_level() == 80 && g_aMixerRows[1][4] == 100 && !g_aMixerRows[1][5]);
    g_aMixerRows[4][4] = 10;
    UpdateMusicVolume();
    CHECK(music_volume == full);
    g_aMixerRows[4][4] = 80;
    rr95_sound_mix_set(50, 80, 80);
    UpdateMusicVolume();
    LONG half = music_volume;
    CHECK(half < full);
    rr95_sound_mix_set(50, 80, 0);
    rr95_sound_mix_mute(false, false, true);
    UpdateMusicVolume();
    CHECK(music_volume == half && rr95_video_volume() == 0 && rr95_video_muted());
    rr95_sound_mix_mute(false, false, false);
    rr95_sound_mix_set(0, 80, 80);
    UpdateMusicVolume();
    CHECK(music_volume < half);
    g_aMixerRows[1][4] = 40;
    rr95_sound_mix_set(50, 80, 80);
    UpdateMusicVolume();
    CHECK(music_volume == half);
    g_aMixerRows[1][4] = 100;
    UpdateMusicVolume();
    CHECK(music_volume == half);
    CHECK(rr95_music_curve_index(-1) == 127 && rr95_music_curve_index(101) == 0);
    for (int level = 0; level < 100; ++level) CHECK(rr95_music_curve_index(level) == 127 - level * 128 / 100);
    rr95_sound_mix_set(99, 80, 80);
    UpdateMusicVolume();
    CHECK(music_volume == -5);
    rr95_sound_mix_set(100, 80, 80);
    UpdateMusicVolume();
    CHECK(rr95_music_curve_index(100) == 0 && music_volume == 0);
    int movie_default = rr95_movie_volume();
    CHECK(movie_default == -g_alMusicVolumeCurve[127 - 80 * 128 / 100] && movie_default == -131);
    rr95_sound_mix_set(100, 80, 100);
    CHECK(rr95_movie_volume() == 0);
    g_aMixerRows[0][4] = 10;
    int movie_ten = rr95_movie_volume();
    CHECK(movie_ten == -g_alMusicVolumeCurve[127 - 10 * 128 / 100] && movie_ten < -1500);
    rr95_sound_mix_set(100, 80, 50);
    CHECK(rr95_movie_volume() == -g_alMusicVolumeCurve[127 - 5 * 128 / 100]);
    g_aMixerRows[0][4] = 50;
    int movie_quarter = rr95_movie_volume();
    CHECK(movie_quarter == -g_alMusicVolumeCurve[127 - 25 * 128 / 100]);
    rr95_sound_mix_set(100, 80, 0);
    CHECK(rr95_movie_volume() == -10000);
    rr95_sound_mix_set(100, 80, 80);
    g_aMixerRows[0][4] = 0;
    CHECK(rr95_movie_volume() == -10000);
    g_aMixerRows[0][4] = 100;
    rr95_sound_mix_mute(false, false, true);
    CHECK(rr95_movie_volume() == -10000 && rr95_video_volume() == 80);
    rr95_sound_mix_set(100, 80, 100);
    CHECK(rr95_movie_volume() == -10000);
    rr95_sound_mix_set(100, 80, 80);
    rr95_sound_mix_mute(false, false, false);
    CHECK(rr95_movie_volume() == movie_default);
    printf("videos: %d hundredths of a dB at the default Videos 80, %d at Master 10 and Videos 100, %d at "
           "Master 50 and Videos 50; silent at Master 0, at Videos 0 and with Videos muted\n",
           movie_default, movie_ten, movie_quarter);
    printf("menu music: attenuation %ld at 80, %ld at 50 (Master 100); Game music and the old Interface row have "
           "no effect\n",
           (long)full, (long)half);

    g_adwRaceMixLevels[2] = 90;
    int stock = 90 * 150, preset = pedestrian_play();
    CHECK(preset == 90 * RR95_PEDESTRIAN_CEILING && last_track == 5);
    rr95_sound_mix_mute(true, false, false);
    CHECK(pedestrian_play() == preset);
    rr95_sound_mix_mute(false, false, true);
    CHECK(pedestrian_play() == preset);
    rr95_sound_mix_mute(false, true, false);
    CHECK(pedestrian_play() == 0 && rr95_pedestrian_volume() == 80 && rr95_menu_music_level() == 100);
    CHECK(rr95_movie_volume() == -131);
    rr95_sound_mix_mute(false, false, false);
    CHECK(pedestrian_play() == preset);
    g_adwRaceMixLevels[2] = 30;
    CHECK(pedestrian_play() == preset);
    g_adwRaceMixLevels[3] = 1;
    CHECK(pedestrian_play() == preset);
    played = 0;
    post(0, 0);
    ProcessAudioEvents();
    CHECK(played == 0);
    g_adwRaceMixLevels[3] = 0;
    played = 0;
    post(0, 0);
    ProcessAudioEvents();
    CHECK(played == 1);
    rr95_sound_mix_set(100, 100, 80);
    int loudest = pedestrian_play();
    CHECK(loudest >= 16384);
    rr95_sound_mix_set(100, 0, 80);
    CHECK(pedestrian_play() == 0);
    rr95_sound_mix_set(100, 30, 80);
    int quiet = pedestrian_play();
    CHECK(quiet > 0 && quiet < preset);
    rr95_sound_mix_set(100, 80, 0);
    CHECK(pedestrian_play() == preset);
    rr95_sound_mix_set(100, 80, 80);
    g_aMixerRows[0][5] = 1;
    CHECK(pedestrian_play() == 0);
    g_aMixerRows[0][5] = 0;
    g_aMixerRows[0][4] = 50;
    CHECK(pedestrian_play() < preset);
    g_aMixerRows[0][4] = 100;
    printf("pedestrians: stock %.1f dB, default 80 %.1f dB, 30 %.1f dB, 100 %.1f dB (capped at 0)\n",
           decibels(stock), decibels(preset), decibels(quiet), fmin(0.0, decibels(loudest)));

    rr95_sound_mix_set(60, 45, 35);
    rr95_sound_mix_mute(true, true, true);
    g_aMixerRows[2][4] = 55;
    g_aMixerRows[6][5] = 1;
    g_aMixerRows[1][4] = 30;
    g_aMixerRows[1][5] = 1;
    CHECK(rr95_sound_mix_save());
    FILE *saved = fopen(path, "rb");
    CHECK(saved != NULL);
    if (saved) {
        char text[8192];
        size_t size = fread(text, 1, sizeof text - 1, saved);
        text[size] = 0;
        fclose(saved);
        CHECK(strstr(text, "menu_music_muted = true") && strstr(text, "pedestrian_muted = true"));
        CHECK(strstr(text, "video_volume = 35") && strstr(text, "video_muted = true"));
        CHECK(!strstr(text, "\"RR95MenuMusicMuted\"") && !strstr(text, "\"RR95PedestrianMuted\""));
        CHECK(!strstr(text, "\"RR95VideoVolume\"") && !strstr(text, "\"RR95VideoMuted\""));
    }
    uint8_t blob[64] = {7, 0, 0, 0, 0, 0, 0, 0};
    for (int row = 0; row < 7; ++row) {
        blob[8 + row * 8] = row == 1 ? 100 : (uint8_t)g_aMixerRows[row][4];
        blob[12 + row * 8] = row == 1 ? 0 : (uint8_t)g_aMixerRows[row][5];
    }
    CHECK(stored(settings, "Mixer", blob, 64));
    CHECK(rr_settings_close(settings) == RR_OK);
    settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_sound_mix_startup(settings));
    CHECK(rr95_menu_music_volume() == 60 && rr95_pedestrian_volume() == 45 && rr95_video_volume() == 35);
    CHECK(rr95_menu_music_muted() && rr95_pedestrian_muted() && rr95_video_muted());
    CHECK(g_aMixerRows[1][4] == 100 && !g_aMixerRows[1][5]);
    CHECK(rr95_movie_volume() == -10000);
    const uint8_t one[1] = {1};
    CHECK(stored(settings, "RR95MenuMusicMuted", one, 1) && stored(settings, "RR95PedestrianMuted", one, 1));
    CHECK(stored(settings, "RR95VideoMuted", one, 1));
    CHECK(stored(settings, "Mixer", blob, 64));
    HANDLE locked = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    rr95_sound_mix_set(10, 10, 10);
    CHECK(!rr95_sound_mix_save());
    CloseHandle(locked);
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(path);
    FILE *legacy = fopen(path, "wb");
    CHECK(legacy != NULL);
    if (legacy) {
        fputs("[Sound]\nmenu_music_volume = 73\npedestrian_volume = 82\n", legacy);
        fclose(legacy);
        CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_sound_mix_startup(settings));
        CHECK(rr95_menu_music_volume() == 73 && rr95_pedestrian_volume() == 82);
        CHECK(!rr95_menu_music_muted() && !rr95_pedestrian_muted());
        CHECK(rr95_video_volume() == 80 && !rr95_video_muted());
        CHECK(stored(settings, "RR95VideoVolume", menu_default, 4) && stored(settings, "RR95VideoMuted", zero, 1));
        RRSettingsKey *key = NULL;
        CHECK(rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) == RR_OK);
        const uint8_t muted = 1;
        CHECK(rr_settings_set(key, "RR95MenuMusicMuted", RR_SETTING_BINARY, &muted, 1) == RR_OK);
        CHECK(rr_settings_set(key, "RR95PedestrianMuted", RR_SETTING_BINARY, &muted, 1) == RR_OK);
        CHECK(rr_settings_set(key, "RR95VideoMuted", RR_SETTING_BINARY, &muted, 1) == RR_OK);
        rr_settings_close_key(key);
        CHECK(rr95_sound_mix_startup(settings) && rr95_menu_music_muted() && rr95_pedestrian_muted());
        CHECK(rr95_video_muted() && rr95_video_volume() == 80);
        CHECK(rr_settings_close(settings) == RR_OK);
    }
    remove(path);
    test_interface_fold(path);
    puts("Sound Mix levels, menu music apart from race music, pedestrian routing, video volume, saving and the "
         "Interface fold checked.");
    return failures ? 1 : 0;
}
