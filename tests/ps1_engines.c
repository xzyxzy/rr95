#include "../src/features/ps1_engines.c"
#include "ps1_music_fixture.h"
#include "GAMEEVENT.H"
#include <direct.h>
#include <math.h>

struct Racer *g_pPlayerRacer;
struct RingSegment *g_pSegmentTable[128];
int g_anCameraFrame[10], g_anRenderCameraSnapshot[10];
DWORD g_adwRaceMixLevels[10];
BYTE g_bSwapSpeakers;
extern BYTE g_bPlayerInTunnel;
SoundStreamTable g_SoundEffectTable;
void UpdatePlayerAudioEvents(void);
void __fastcall CalculateAudioProperties(struct Racer *racer, struct AudioEvent *event,
                                         int *frequency, int *volume, int *pan);
static RRMixer *test_mixer;
static CRITICAL_SECTION test_lock;
static void mix_lock(void *user) { EnterCriticalSection(user); }
static void mix_unlock(void *user) { LeaveCriticalSection(user); }
static struct Entity *first, *second;
static int failures, stops, legacy_rpm, fallbacks;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
void __fastcall UpdateEngineRpm(struct Racer *racer)
{ if (racer) { ++legacy_rpm; racer->nEngineLevel = 0x9ffe; } }
void __fastcall FindClosestAudioRacer(struct Entity **a, struct Entity **b) { *a = first; *b = second; }
int __fastcall ComputeVectorAngle(int x, int y) { (void)x; return y < 0 ? 224 : y > 0 ? 32 : 0; }
void __fastcall LogSkidEvent(struct Racer *racer) { (void)racer; }
void __fastcall QueueAudioEvent(DWORD type, const DWORD *position, const DWORD *velocity)
{ (void)type; (void)position; (void)velocity; }
void __fastcall StopAudioStream(SoundEffect *track) { track->dwLooping = 0; ++stops; }
RRMixer *shim_audio_mixer(void) { return test_mixer; }
void shim_log(const char *format, ...) { if (strstr(format, "using PC Sound")) ++fallbacks; }
int rr95_rev_at_start_ps1_note(struct Racer *racer, int note) { (void)racer; return note; }

static PS1Fixture base;
static uint8_t header[32 + 2048 + 4 * 512 + 512];
static void fixture(void)
{
    base = ps1_fixture(37, 64, false);
    memcpy(header, base.header, 32);
    ps1_le32(header + 12, sizeof header + sizeof base.body);
    ps1_le16(header + 18, 4); ps1_le16(header + 20, 4);
    const unsigned programs[] = {1, 3, 4, 5};
    for (unsigned i = 0; i < 4; ++i) {
        unsigned id = programs[i];
        memcpy(header + 32 + id * 16, base.header + 32 + 37 * 16, 16);
        uint8_t *tone = header + 2080 + i * 512;
        memcpy(tone, base.header + 2080, 32);
        ps1_le16(tone + 20, id);
        tone[6] = 0; tone[7] = 127;
        tone[4] = id == 5 ? 84 : 60;
        tone[1] = id == 4 ? 4 : 0;
        ps1_le16(tone + 16, 0x00ff); ps1_le16(tone + 18, 0x1fc0);
    }
    memcpy(header + sizeof header - 512, base.header + sizeof base.header - 512, 512);
}
static void write_file(const char *path, const void *data, size_t bytes)
{
    FILE *file = fopen(path, "wb"); CHECK(file != NULL);
    if (file) { CHECK(fwrite(data, 1, bytes, file) == bytes); fclose(file); }
}
static float peak(const float *p, unsigned count)
{
    float max = 0;
    for (unsigned i = 0; i < count; ++i) if (fabsf(p[i]) > max) max = fabsf(p[i]);
    return max;
}
static void math_tests(void)
{
    RRPS1EngineRpm r = {5120, 0};
    CHECK(rr95_ps1_engine_rpm(&r, 0, 0, 0, 0) == 5120);
    CHECK(rr95_ps1_engine_rpm(&r, 1024, 0, 0, 0) == 6432);
    CHECK(rr95_ps1_engine_rpm(&r, 2048, 0, 1, 1024) == 8160);
    CHECK(rr95_ps1_engine_rpm(&r, 1024, 0, 2, 1024) == 7875);
    CHECK(rr95_ps1_engine_rpm(&r, 1023, 0, 2, 1024) == 7590);
    r = (RRPS1EngineRpm){10740, 0};
    CHECK(rr95_ps1_engine_rpm(&r, 800, 101, 0, 0) == 10783);
    CHECK(rr95_ps1_engine_rpm(&r, 800, 101, 0, 0) == 10783);
    r = (RRPS1EngineRpm){6000, 800};
    CHECK(rr95_ps1_engine_rpm(&r, 800, 101, 0, 0) == 6000);
    RRPS1EngineSpatial s = rr95_ps1_engine_spatial(0, 0, 0, 0, 0);
    CHECK(s.volume == 219 && s.doppler == 256 && s.pan == 64);
    CHECK(rr95_ps1_engine_spatial(8680, 0, 0, 0, 0).volume == 0);
    CHECK(rr95_ps1_engine_spatial(-8680, 0, 0, 0, 0).volume == 0);
    CHECK(rr95_ps1_engine_spatial(0, 8680, 0, 0, 0).volume == 0);
    CHECK(rr95_ps1_engine_spatial(100, 0, 10000, 20000, 0).doppler == 256);
    CHECK(rr95_ps1_engine_spatial(101, 0, 10000, 20000, 0).doppler > 256);
    CHECK(rr95_ps1_engine_spatial(-101, 0, 10000, 20000, 0).doppler < 256);
    CHECK(rr95_ps1_engine_spatial(101, 0, 0x13b00, 0, 0).doppler == 256);
    CHECK(rr95_ps1_engine_spatial(0, 0, 0, 0, 192).pan == 0);
    CHECK(rr95_ps1_engine_spatial(0, 0, 0, 0, 64).pan == 128);
    CHECK(rr95_ps1_engine_car_note(500, 256) == 54 * 128);
    CHECK(rr95_ps1_engine_car_note(501, 256) == 60 * 128);
    CHECK(rr95_ps1_engine_car_note(501, 128) == 30 * 128);
    RRPS1Tone t = {.center = 60};
    CHECK(rr_ps1_effect_pitch(&t, 60 * 128) == 4096);
    CHECK(rr_ps1_effect_pitch(&t, 72 * 128) == 8192);
    CHECK(rr_ps1_effect_pitch(&t, 60 * 128 + 7) == 4096);
    CHECK(rr_ps1_effect_pitch(&t, 60 * 128 + 8) == 4110);
    t.shift = 8; CHECK(rr_ps1_effect_pitch(&t, 60 * 128) == 4110);
    t.shift = 0; CHECK(rr_ps1_effect_pitch(&t, 0) == 128);
    CHECK(engine_gain(0) == 0.0f && engine_gain(1640) == 0.0f);
    CHECK(engine_gain(1641) > 0.0f);
    CHECK(engine_gain(0x4000) == 1.0f && engine_gain(0x5000) == 1.0f);
    const int mix_levels[] = {4, 20, 56, 69, 84, 97, 100};
    for (unsigned i = 0; i < sizeof mix_levels / sizeof mix_levels[0]; ++i) {
        int volume = 225 * 0x9ffe / 0xef10 * mix_levels[i];
        int attenuation = volume * 10000 / 0x4000 - 10000;
        float expected = attenuation <= -9000 ? 0.0f : powf(10.0f, attenuation / 2000.0f);
        CHECK(fabsf(engine_gain(volume) - expected) < 0.000001f);
    }
}
static void position_tests(void)
{
    struct RingSegment camera_next = {.nBranchGap = 600}, source_next = {.nBranchGap = 700};
    struct RingSegment camera = {.pNext = &camera_next, .nBranchGap = 200};
    struct RingSegment segment = {.pNext = &source_next, .nBranchGap = 500};
    struct RoadTile player_tile = {.bLaneFlags = 1}, source_tile = {.pSegment = &segment, .bLaneFlags = 1};
    struct Racer player = {.pTile = (BYTE *)&player_tile};
    struct Racer source = {.pTile = (BYTE *)&source_tile, .nZ = 0x280};
    g_pPlayerRacer = &player;
    g_nCameraZ = 0x180;
    unsigned camera_index = TILE_RING_INDEX(g_nCameraZ);
    g_pSegmentTable[camera_index] = &camera;

    CHECK(GetMeanBranchGap((struct Entity *)&source) == 500);
    CalculateRacerAudio((struct Entity *)&source);
    CHECK(source.nAudioVolume == 210 && source.nAudioPan == 0 && source.nDopplerScale == 256);
    source_tile.bLaneFlags = 2;
    CalculateRacerAudio((struct Entity *)&source);
    CHECK(source.nAudioVolume == 189 && source.nAudioPan == 3136 && source.nDopplerScale == 256);

    struct AudioEvent event = {.nZ = source.nZ};
    int frequency = 0, volume = 0, pan = 0;
    CalculateAudioProperties(&source, &event, &frequency, &volume, &pan);
    CHECK(volume == 220 * 220 * 0x4fff / 0x10000 && pan == 3136 && frequency == 0x8000);
    g_pSegmentTable[camera_index] = NULL;
    g_nCameraZ = 0;
    g_pPlayerRacer = NULL;
}

static volatile LONG running;
static DWORD WINAPI mix_thread(void *unused)
{
    (void)unused;
    float pcm[512];
    while (InterlockedCompareExchange(&running, 0, 0)) rr_mixer_mix(test_mixer, pcm, 256);
    return 0;
}
static void music_generator(void *unused, float *pcm, uint32_t frames)
{
    (void)unused;
    for (uint32_t i = 0; i < frames * 2; ++i) pcm[i] += 0.25f;
}
static void runtime_tests(const char *folder)
{
    char path[512];
    _mkdir(folder);
    snprintf(path, sizeof path, "%s/rr95data", folder); _mkdir(path);
    snprintf(path, sizeof path, "%s/rr95data/PS1", folder); _mkdir(path);
    snprintf(path, sizeof path, "%s/rr95data/PS1/MUSIC", folder); _mkdir(path);
    char ini[512]; snprintf(ini, sizeof ini, "%s/engine.ini", folder); remove(ini);
    RRSettings *settings = NULL; CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_ps1_engines_startup(settings, folder));
    CHECK(!enabled); rr95_ps1_engines_begin(); CHECK(!active && !rr95_ps1_engines_service());
    write_file(header_path, header, sizeof header); write_file(body_path, base.body, sizeof base.body);
    CHECK(rr95_ps1_engines_available());
    CHECK(rr95_ps1_engines_select(true) && enabled);
    InitializeCriticalSection(&test_lock);
    RRMixerLock lock = {mix_lock, mix_unlock, &test_lock};
    test_mixer = rr_mixer_create(44100, &lock); CHECK(test_mixer != NULL);
    struct Racer player = {0}, bike = {0}; struct Entity car = {0};
    struct RoadTile tile = {.bLaneFlags = 3};
    player.dwKind = bike.dwKind = 4; car.dwKind = 0x10;
    player.pTile = bike.pTile = car.pTile = (BYTE *)&tile;
    player.nSpeed = 1024; bike.nSpeed = 2048; car.nVelForward = 600;
    g_pPlayerRacer = &player; first = (struct Entity *)&bike; second = &car;
    g_adwRaceMixLevels[0] = g_adwRaceMixLevels[6] = 100;
    SoundEffect tracks[7] = {0};
    for (int i = 0; i < 7; ++i) { g_SoundEffectTable.apTracks[i] = &tracks[i]; tracks[i].dwLooping = 1; }
    rr95_ps1_engines_begin(); CHECK(active && rr95_ps1_engines_range() == 8680);
    CHECK(rr95_ps1_engines_service() && stops == 7 && legacy_rpm == 2);
    CHECK(voices[0].program == 1 && voices[1].program == 1 && voices[2].program == 5);
    float pcm[8192], split[8192];
    rr_mixer_mix(test_mixer, pcm, 4096); CHECK(peak(pcm, 8192) > 0.01f);
    const int mix_levels[] = {0, 4, 20, 56, 69, 84, 97, 100};
    for (unsigned i = 0; i < sizeof mix_levels / sizeof mix_levels[0]; ++i) {
        g_adwRaceMixLevels[0] = g_adwRaceMixLevels[6] = mix_levels[i];
        rr95_ps1_engines_service(); rr95_ps1_engines_service();
        for (unsigned voice = 0; voice < VOICES; ++voice) {
            int volume = voice == 2 ? 225 * 0x4fff / 0x6400 : 225 * 0x9ffe / 0xef10;
            float gain = engine_gain(volume * mix_levels[i]);
            CHECK(voices[voice].active == (gain > 0.0f));
            if (gain > 0.0f) {
                int32_t expected = (int32_t)(127 * 258 * gain);
                CHECK(voices[voice].gain[1] == expected);
            }
        }
    }
    rr95_ps1_engines_service(); rr95_ps1_engines_service();
    CHECK(voices[0].gain[1] == (int32_t)(127 * 258 * engine_gain(15000)));
    g_adwRaceMixLevels[0] = 56;
    rr95_ps1_engines_service(); rr95_ps1_engines_service();
    CHECK(voices[0].gain[1] < voices[1].gain[1] / 50);
    CHECK(voices[1].gain[1] == (int32_t)(127 * 258 * engine_gain(15000)));
    g_adwRaceMixLevels[0] = 100;
    rr95_ps1_engines_service(); rr95_ps1_engines_service();
    rr95_ps1_engines_pause(true); RRPS1Voice saved = voices[0];
    rr_mixer_mix(test_mixer, pcm, 4096); CHECK(peak(pcm, 8192) == 0 && !memcmp(&saved, &voices[0], sizeof saved));
    rr95_ps1_engines_pause(false);
    rr95_ps1_engines_gate(false); rr_mixer_mix(test_mixer, pcm, 4096); CHECK(peak(pcm, 8192) == 0);
    rr95_ps1_engines_gate(true);
    g_adwRaceMixLevels[3] = 1;
    player.bFlags |= RACER_NITRO_ACTIVE;
    rr95_ps1_engines_service(); rr95_ps1_engines_service(); CHECK(voices[0].program == 3);
    player.bFlags &= ~RACER_NITRO_ACTIVE;
    player.pStepToTile = (BYTE *)&tile; tile.bShape = 3;
    UpdatePlayerAudioEvents(); CHECK(g_bPlayerInTunnel);
    rr95_ps1_engines_service(); rr95_ps1_engines_service(); CHECK(voices[0].program == 4 && voices[0].tone->mode == 4);
    tile.bShape = 0;
    UpdatePlayerAudioEvents(); CHECK(!g_bPlayerInTunnel);
    rr95_ps1_engines_service(); rr95_ps1_engines_service(); CHECK(voices[0].program == 1);
    g_adwRaceMixLevels[1] = g_adwRaceMixLevels[7] = 1;
    rr95_ps1_engines_service(); rr95_ps1_engines_service();
    CHECK(!voices[0].active && !voices[1].active && !voices[2].active);
    g_adwRaceMixLevels[1] = g_adwRaceMixLevels[7] = 0;
    first = second = NULL;
    rr95_ps1_engines_service(); rr95_ps1_engines_service(); CHECK(!voices[1].active && !voices[2].active);
    player.nLane = -256;
    rr95_ps1_engines_service(); rr95_ps1_engines_service(); CHECK(voices[0].gain[0] > voices[0].gain[1]);
    g_bSwapSpeakers = 1;
    rr95_ps1_engines_service(); rr95_ps1_engines_service(); CHECK(voices[0].gain[1] > voices[0].gain[0]);
    g_bSwapSpeakers = 0; player.nLane = 0;
    {
        struct RingSegment gap_next = {.nBranchGap = 2000}, gap = {.pNext = &gap_next, .nBranchGap = 2000};
        struct RoadTile branch = {.pSegment = &gap, .bLaneFlags = 1};
        unsigned camera_index = TILE_RING_INDEX(g_nCameraZ);
        g_pSegmentTable[camera_index] = &gap;
        first = (struct Entity *)&bike; bike.pTile = (BYTE *)&branch; tile.bLaneFlags = 2;
        rr95_ps1_engines_service(); rr95_ps1_engines_service();
        CHECK(voices[1].active && voices[1].gain[0] * 3 < voices[1].gain[1] * 2);
        branch.bLaneFlags = 3; tile.bLaneFlags = 3;
        rr95_ps1_engines_service(); rr95_ps1_engines_service();
        CHECK(voices[1].active && voices[1].gain[0] * 3 > voices[1].gain[1] * 2);
        first = NULL; bike.pTile = (BYTE *)&tile; g_pSegmentTable[camera_index] = NULL;
    }
    rr95_ps1_engines_begin(); rr95_ps1_engines_service(); rr_mixer_mix(test_mixer, pcm, 4096);
    rr95_ps1_engines_begin(); rr95_ps1_engines_service();
    for (unsigned at = 0; at < 4096;) {
        unsigned count = 1 + at % 179;
        if (count > 4096 - at) count = 4096 - at;
        rr_mixer_mix(test_mixer, split + at * 2, count); at += count;
    }
    CHECK(!memcmp(pcm, split, sizeof pcm));
    rr_mixer_set_generator(test_mixer, music_generator, NULL);
    rr95_ps1_engines_stop(); rr_mixer_mix(test_mixer, pcm, 4096); CHECK(pcm[0] == 0.25f);
    rr95_ps1_engines_begin(); rr95_ps1_engines_service(); rr_mixer_mix(test_mixer, pcm, 4096); CHECK(pcm[0] >= 0.25f && peak(pcm, 8192) > 0.25f);
    rr_mixer_set_generator(test_mixer, NULL, NULL);
    running = 1; HANDLE thread = CreateThread(NULL, 0, mix_thread, NULL, 0, NULL); CHECK(thread != NULL);
    Sleep(10); rr95_ps1_engines_stop(); InterlockedExchange(&running, 0);
    if (thread) { CHECK(WaitForSingleObject(thread, 3000) == WAIT_OBJECT_0); CloseHandle(thread); }
    rr95_ps1_engines_begin(); CHECK(active);
    rr95_ps1_engines_stop(); write_file(body_path, base.body, 3);
    rr95_ps1_engines_begin(); CHECK(!active && enabled && fallbacks == 1);
    CHECK(!rr95_ps1_engines_service() && !rr95_ps1_engines_available());
    write_file(body_path, base.body, sizeof base.body);
    remove(ini); CHECK(_mkdir(ini) == 0);
    CHECK(!rr95_ps1_engines_select(false) && enabled);
    _rmdir(ini); CHECK(rr95_ps1_engines_select(false) && !enabled);
    CHECK(rr_settings_flush(settings) == RR_OK);
    rr95_ps1_engines_shutdown();
    CHECK(rr95_ps1_engines_startup(settings, folder) && !enabled);
    rr95_ps1_engines_shutdown(); rr_settings_close(settings);
    rr_mixer_destroy(test_mixer); test_mixer = NULL;
    DeleteCriticalSection(&test_lock);
}
int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    fixture(); math_tests(); position_tests(); runtime_tests(argv[1]);
    return failures ? 1 : 0;
}
