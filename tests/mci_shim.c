#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <mmsystem.h>
#include <digitalv.h>

#include "../src/platform/sdl3/platform_sdl3.h"
#include "../src/shim/shim.h"
#include "../src/shim/registry_defaults.h"
#include "../src/features/anniversary_videos.h"
#include "../src/features/showroom_videos.h"
#include "../src/features/jessie_video_audio.h"
#include "../src/audio/mp3.h"
#include "../src/audio/rrm.h"
#include "../src/settings/feature_flags.h"
#include "mp3_fixture.h"
#include "../src/compat/video_bridge.h"
#include "../src/video/mp4.h"
#include "avi_fixture.h"

ShimState g_shim;
int g_dwVideoMode = 2;

static int failures;
static bool hq_enabled, checking_jessie;
static char hq_path[MAX_PATH];
static int hq_opens;
static bool fail_hq_decode;
size_t __real_rr95_jessie_audio_ready(const RRJessieAudio *, bool *, bool *);
size_t __wrap_rr95_jessie_audio_ready(const RRJessieAudio *audio, bool *done, bool *failed)
{
    size_t ready = __real_rr95_jessie_audio_ready(audio, done, failed);
    if (audio && failed && fail_hq_decode) *failed = true;
    return ready;
}

bool __real_rr95_jessie_audio_wait(RRJessieAudio *, uint64_t);
bool __wrap_rr95_jessie_audio_wait(RRJessieAudio *audio, uint64_t at_us)
{
    return !fail_hq_decode && __real_rr95_jessie_audio_wait(audio, at_us);
}

bool rr95_hq_music_enabled(void) { return hq_enabled; }
static int movie_volume;
int rr95_movie_volume(void) { return movie_volume; }
RRMP3Stream *rr95_hq_music_open(const char *song)
{
    if (!hq_enabled || strcmp(song, "P_JESSIE")) return NULL;
    ++hq_opens;
    char error[160];
    return rr_mp3_stream_open(hq_path, error, sizeof error);
}

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

enum { FRAMES = 6, RATE = 8000, PER_FRAME = 800 };

static bool monotonic_decode;
static uint64_t last_decode_us;
static RRMP4 *last_clip;
bool __real_rr_mp4_decode_at(RRMP4 *, uint64_t, char *, size_t);
bool __wrap_rr_mp4_decode_at(RRMP4 *clip, uint64_t time, char *error, size_t size)
{
    if (monotonic_decode) CHECK(time >= last_decode_us);
    last_decode_us = time;
    last_clip = clip;
    return __real_rr_mp4_decode_at(clip, time, error, size);
}

static const HWND main_window = (HWND)(uintptr_t)0x00410004;
static const HWND video_window = (HWND)(uintptr_t)0x00410078;
static bool video_visible = true;
static bool close_pending;
static uint64_t fake_now;
static RRPlatformApi platform_api;
static RRMixer *mixer;
static RRSurface *primary;
static bool dirty;
static const char *directory;

typedef struct Posted {
    HWND hwnd;
    UINT message;
    WPARAM wparam;
    LPARAM lparam;
} Posted;

static Posted posted[64];
static int posted_count;
static int shows;

void shim_log(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}

void shim_trace(const char *format, ...)
{
    (void)format;
}

void shim_not_implemented(const char *function, const char *detail)
{
    fprintf(stderr, "not implemented: %s (%s)\n", function, detail);
}

HWND shim_window_from_word(WORD low_word)
{
    if (low_word == ((uintptr_t)video_window & 0xffff)) return video_window;
    if (low_word == ((uintptr_t)main_window & 0xffff)) return main_window;
    return NULL;
}

bool shim_window_screen_origin(HWND hwnd, POINT *origin)
{
    if (hwnd == video_window && video_visible) {
        origin->x = origin->y = 2;
        return true;
    }
    return false;
}

BOOL shim_window_show(HWND hwnd, int command)
{
    CHECK(hwnd == video_window && command == SW_SHOWNORMAL);
    ++shows;
    return FALSE;
}

BOOL shim_window_post(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (posted_count < 64) {
        posted[posted_count++] = (Posted){hwnd, message, wparam, lparam};
    }
    return TRUE;
}

bool shim_window_close_pending(void)
{
    return close_pending;
}

RRMixer *shim_audio_mixer(void)
{
    return mixer;
}

void shim_mark_display_dirty(void)
{
    dirty = true;
}

void shim_present_if_dirty(void)
{
    if (dirty) {
        dirty = false;
        CHECK(g_shim.renderer_api->present(g_shim.renderer, primary) == RR_OK);
    }
}

static uint64_t fake_ticks(RRPlatform *platform)
{
    (void)platform;
    return fake_now;
}

static uint32_t grey(uint32_t frame)
{
    uint32_t y = 20 + 30 * frame;
    return y << 16 | y << 8 | y;
}

static uint32_t screen(int x, int y)
{
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    if (!count) {
        return 0xdeadbeef;
    }
    char path[1024];
    snprintf(path, sizeof path, "%s/frame_%04u.png", directory, count - 1);
    SDL_Surface *image = SDL_LoadPNG(path);
    if (!image) {
        return 0xdeadbeef;
    }
    SDL_Surface *rgb = SDL_ConvertSurface(image, SDL_PIXELFORMAT_XRGB8888);
    SDL_DestroySurface(image);
    uint32_t value = ((uint32_t *)((uint8_t *)rgb->pixels + y * rgb->pitch))[x] & 0xffffff;
    SDL_DestroySurface(rgb);
    return value;
}

static float last_mixed;

static void step(uint32_t wall_ms, uint32_t audio_ms)
{
    fake_now += wall_ms;
    float stereo[2 * 8000];
    uint32_t frames = audio_ms * RATE / 1000;
    if (frames) {
        rr_mixer_mix(mixer, stereo, frames);
        last_mixed = stereo[2 * (frames - 1)];
    }
    shim_mci_pump();
}

static int clip_of(float sample)
{
    return (int)(sample * 32768.0f / 1000.0f + 0.5f);
}

static char clip_path[MAX_PATH], cut_path[MAX_PATH], broken_path[MAX_PATH], junk_path[MAX_PATH];

static void write_file(const char *path, const uint8_t *data, size_t size)
{
    FILE *file = fopen(path, "wb");
    fwrite(data, 1, size, file);
    fclose(file);
}

static void build_clips(void)
{
    static FixtureBuffer frames[FRAMES];
    static FixtureFrame list[FRAMES];
    static int16_t samples[FRAMES * PER_FRAME];
    const uint8_t indices[8] = {0};
    for (uint32_t i = 0; i < FRAMES; ++i) {
        CinepakEntry entry = {{(uint8_t)(20 + 30 * i), (uint8_t)(20 + 30 * i), (uint8_t)(20 + 30 * i),
                               (uint8_t)(20 + 30 * i)}, 0, 0};
        cinepak_frame(&frames[i], 16, 8, &entry, 1, indices, 8);
        list[i].data = frames[i].data;
        list[i].size = (uint32_t)frames[i].size;
        for (uint32_t s = 0; s < PER_FRAME; ++s) {
            samples[i * PER_FRAME + s] = (int16_t)((i + 1) * 1000);
        }
    }
    FixtureClip clip = {16, 8, FIXTURE_FOURCC('c', 'v', 'i', 'd'), 24, 1, 10, list, FRAMES, true, RATE, samples,
                        PER_FRAME, false};
    FixtureBuffer avi = {0};
    fixture_build(&avi, &clip);
    snprintf(clip_path, sizeof clip_path, "%s/clip.avi", directory);
    write_file(clip_path, avi.data, avi.size);

    const uint8_t *frame4 = NULL;
    for (size_t i = 0; i + frames[4].size <= avi.size; ++i) {
        if (!memcmp(avi.data + i, frames[4].data, frames[4].size)) {
            frame4 = avi.data + i;
            break;
        }
    }
    CHECK(frame4 != NULL);
    snprintf(cut_path, sizeof cut_path, "%s/cut.avi", directory);
    write_file(cut_path, avi.data, (size_t)(frame4 - avi.data) + 6);

    uint8_t garbage[64];
    memset(garbage, 0xa5, sizeof garbage);
    list[2].data = garbage;
    list[2].size = 30;
    FixtureBuffer broken = {0};
    fixture_build(&broken, &clip);
    snprintf(broken_path, sizeof broken_path, "%s/broken.avi", directory);
    write_file(broken_path, broken.data, broken.size);

    snprintf(junk_path, sizeof junk_path, "%s/junk.avi", directory);
    write_file(junk_path, garbage, sizeof garbage);
    free(avi.data);
    free(broken.data);
}

static MCIDEVICEID open_driver(void)
{
    MCI_DGV_OPEN_PARMSA open = {0, 0, "avivideo", NULL, NULL, 0, NULL};
    CHECK(mciSendCommandA(0, MCI_OPEN, MCI_OPEN_TYPE, (DWORD_PTR)&open) == 0);
    return open.wDeviceID;
}

static MCIERROR open_clip(const char *path, MCIDEVICEID *id)
{
    MCI_DGV_OPEN_PARMSA open = {0, 0, NULL, (LPSTR)path, NULL, WS_CHILD, video_window};
    MCIERROR result = mciSendCommandA(0, MCI_OPEN, MCI_OPEN_ELEMENT | MCI_DGV_OPEN_WS | MCI_DGV_OPEN_PARENT,
                                      (DWORD_PTR)&open);
    *id = open.wDeviceID;
    return result;
}

static void configure(MCIDEVICEID id)
{
    MCI_DGV_WINDOW_PARMSA window = {0, video_window, SW_SHOWNORMAL, NULL};
    CHECK(mciSendCommandA(id, MCI_WINDOW, MCI_DGV_WINDOW_HWND | MCI_DGV_WINDOW_STATE, (DWORD_PTR)&window) == 0);
    MCI_DGV_STATUS_PARMSA status = {0, 0, MCI_DGV_STATUS_HWND, 0, NULL, 0};
    CHECK(mciSendCommandA(id, MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&status) == 0);
    CHECK(status.dwReturn == (DWORD_PTR)video_window);
    MCI_DGV_RECT_PARMS natural;
    memset(&natural, 0, sizeof natural);
    CHECK(mciSendCommandA(id, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD_PTR)&natural) == 0);
    CHECK(natural.rc.left == 0 && natural.rc.top == 0 && natural.rc.right == 16 && natural.rc.bottom == 8);
    MCI_DGV_RECT_PARMS destination = {0, {0, 4, 32, 16}};
    CHECK(mciSendCommandA(id, MCI_PUT, MCI_DGV_PUT_DESTINATION | MCI_DGV_RECT | MCI_WAIT,
                          (DWORD_PTR)&destination) == 0);
    MCI_DGV_CUE_PARMS cue = {(DWORD_PTR)video_window & 0xffff, 0};
    CHECK(mciSendCommandA(id, MCI_CUE, MCI_DGV_CUE_OUTPUT | MCI_WAIT, (DWORD_PTR)&cue) == 0);
}

static void play(MCIDEVICEID id)
{
    MCI_PLAY_PARMS parms = {(DWORD_PTR)((uintptr_t)video_window & 0xffff), 0, 0};
    CHECK(mciSendCommandA(id, MCI_PLAY, MCI_NOTIFY, (DWORD_PTR)&parms) == 0);
}

static DWORD status(MCIDEVICEID id, DWORD item)
{
    MCI_DGV_STATUS_PARMSA parms = {0, 0, item, 0, NULL, 0};
    CHECK(mciSendCommandA(id, MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&parms) == 0);
    return (DWORD)parms.dwReturn;
}

static void close_all(MCIDEVICEID clip)
{
    MCI_GENERIC_PARMS generic = {0};
    CHECK(mciSendCommandA(clip, MCI_STOP, MCI_WAIT, (DWORD_PTR)&generic) == 0);
    CHECK(mciSendCommandA(clip, MCI_CLOSE, 0, (DWORD_PTR)&generic) == 0);
    MCIDEVICEID driver = mciGetDeviceIDA("avivideo");
    CHECK(driver != 0);
    CHECK(mciSendCommandA(driver, MCI_CLOSE, 0, (DWORD_PTR)&generic) == 0);
    CHECK(mciGetDeviceIDA("avivideo") == 0);
}

static bool notified(int index, WPARAM code, MCIDEVICEID id)
{
    return index < posted_count && posted[index].hwnd == video_window && posted[index].message == MM_MCINOTIFY &&
           posted[index].wparam == code && posted[index].lparam == (LPARAM)id;
}

static void test_game_sequence(void)
{
    posted_count = 0;
    fake_now = 1000;
    MCIDEVICEID driver = open_driver();
    MCIDEVICEID id = 0;
    CHECK(driver == 1);
    CHECK(open_clip(clip_path, &id) == 0 && id == 2);
    configure(id);
    CHECK(shows == 1);
    CHECK(status(id, MCI_STATUS_LENGTH) == FRAMES && status(id, MCI_STATUS_MODE) == MCI_MODE_STOP);
    play(id);
    CHECK(status(id, MCI_STATUS_MODE) == MCI_MODE_PLAY);
    CHECK(screen(10, 10) == grey(0));
    CHECK(screen(2, 6) == grey(0) && screen(33, 21) == grey(0));
    CHECK(screen(1, 6) == 0x400000 && screen(2, 5) == 0x400000 && screen(34, 21) == 0x400000);
    CHECK(screen(50, 40) == 0x400000);
    step(25, 25);
    for (uint32_t t = 25; t < 600; t += 50) {
        if (t > 25) {
            step(50, 50);
        }
        uint32_t frame = t / 100;
        CHECK(status(id, MCI_STATUS_POSITION) == frame);
        CHECK(screen(10, 10) == grey(frame));
        CHECK(clip_of(last_mixed) == (int)frame + 1);
        CHECK(posted_count == 0);
    }
    step(50, 50);
    CHECK(posted_count == 1 && notified(0, MCI_NOTIFY_SUCCESSFUL, id));
    CHECK(status(id, MCI_STATUS_MODE) == MCI_MODE_STOP && status(id, MCI_STATUS_POSITION) == FRAMES);
    CHECK(screen(10, 10) == grey(FRAMES - 1));
    step(100, 100);
    CHECK(posted_count == 1);
    close_all(id);
    CHECK(posted_count == 1);
    CHECK(screen(10, 10) == 0x400000);
    CHECK(open_driver() == 1);
    MCI_GENERIC_PARMS generic = {0};
    CHECK(mciSendCommandA(1, MCI_CLOSE, 0, (DWORD_PTR)&generic) == 0);
}

static void test_pause_resume(void)
{
    posted_count = 0;
    open_driver();
    MCIDEVICEID id = 0;
    CHECK(open_clip(clip_path, &id) == 0);
    configure(id);
    play(id);
    step(150, 150);
    MCI_GENERIC_PARMS pause = {0}, resume = {(DWORD_PTR)((uintptr_t)video_window & 0xffff)};
    CHECK(mciSendCommandA(id, MCI_PAUSE, MCI_WAIT, (DWORD_PTR)&pause) == 0);
    CHECK(posted_count == 1 && notified(0, MCI_NOTIFY_ABORTED, id));
    CHECK(status(id, MCI_STATUS_MODE) == MCI_MODE_PAUSE);
    step(500, 0);
    CHECK(status(id, MCI_STATUS_POSITION) == 1 && screen(10, 10) == grey(1));
    CHECK(mciSendCommandA(id, MCI_RESUME, MCI_NOTIFY, (DWORD_PTR)&resume) == 0);
    CHECK(posted_count == 1);
    step(100, 100);
    CHECK(status(id, MCI_STATUS_POSITION) == 2 && clip_of(last_mixed) == 3);
    step(300, 300);
    CHECK(posted_count == 1);
    step(60, 60);
    CHECK(posted_count == 2 && notified(1, MCI_NOTIFY_SUCCESSFUL, id));
    close_all(id);
}

static void test_stop_and_close_request(void)
{
    posted_count = 0;
    open_driver();
    MCIDEVICEID id = 0;
    CHECK(open_clip(clip_path, &id) == 0);
    configure(id);
    play(id);
    step(150, 150);
    MCI_GENERIC_PARMS generic = {0};
    CHECK(mciSendCommandA(id, MCI_STOP, MCI_WAIT, (DWORD_PTR)&generic) == 0);
    CHECK(posted_count == 1 && notified(0, MCI_NOTIFY_ABORTED, id));
    step(1000, 100);
    CHECK(posted_count == 1 && status(id, MCI_STATUS_POSITION) == 1);

    play(id);
    step(100, 100);
    close_pending = true;
    step(10, 10);
    close_pending = false;
    CHECK(posted_count == 2 && notified(1, MCI_NOTIFY_ABORTED, id));
    CHECK(status(id, MCI_STATUS_MODE) == MCI_MODE_STOP);
    close_all(id);
    CHECK(posted_count == 2);
}

static void test_audio_off_and_lead(void)
{
    posted_count = 0;
    open_driver();
    MCIDEVICEID id = 0;
    CHECK(open_clip(clip_path, &id) == 0);
    configure(id);
    MCI_SET_PARMS off = {0, 0, MCI_SET_AUDIO_ALL};
    CHECK(mciSendCommandA(id, MCI_SET, MCI_SET_AUDIO | MCI_SET_OFF, (DWORD_PTR)&off) == 0);
    play(id);
    step(150, 150);
    CHECK(last_mixed == 0.0f && status(id, MCI_STATUS_POSITION) == 1);
    CHECK(mciSendCommandA(id, MCI_SET, MCI_SET_AUDIO | MCI_SET_ON, (DWORD_PTR)&off) == 0);
    step(10, 10);
    CHECK(clip_of(last_mixed) == 2);
    step(10, 90);
    CHECK(status(id, MCI_STATUS_POSITION) == 2 && screen(10, 10) == grey(2));
    step(10, 0);
    CHECK(status(id, MCI_STATUS_POSITION) == 2);
    step(60, 60);
    CHECK(status(id, MCI_STATUS_POSITION) == 3);

    video_visible = false;
    step(1, 0);
    CHECK(screen(10, 10) == 0x400000);
    video_visible = true;
    step(1, 0);
    CHECK(screen(10, 10) == grey(3));
    close_all(id);
}

static float master_volume_sample(int volume)
{
    open_driver();
    MCIDEVICEID id = 0;
    CHECK(open_clip(clip_path, &id) == 0);
    configure(id);
    movie_volume = volume;
    play(id);
    step(10, 10);
    float sample = last_mixed;
    close_all(id);
    return sample;
}

static void test_master_volume(void)
{
    float full = master_volume_sample(0);
    CHECK(clip_of(full) == 1);
    float ten = master_volume_sample(-1938);
    CHECK(ten > full * 0.100f && ten < full * 0.115f);
    CHECK(master_volume_sample(-10000) == 0.0f);

    open_driver();
    MCIDEVICEID id = 0;
    CHECK(open_clip(clip_path, &id) == 0);
    configure(id);
    movie_volume = 0;
    MCI_SET_PARMS off = {0, 0, MCI_SET_AUDIO_ALL};
    CHECK(mciSendCommandA(id, MCI_SET, MCI_SET_AUDIO | MCI_SET_OFF, (DWORD_PTR)&off) == 0);
    play(id);
    step(10, 10);
    CHECK(last_mixed == 0.0f);
    movie_volume = -1938;
    CHECK(mciSendCommandA(id, MCI_SET, MCI_SET_AUDIO | MCI_SET_ON, (DWORD_PTR)&off) == 0);
    step(10, 10);
    CHECK(last_mixed > 0.0f && last_mixed < full * 0.115f);
    movie_volume = 0;
    close_all(id);
}

static void test_damaged_files(void)
{
    posted_count = 0;
    open_driver();
    MCIDEVICEID id = 0;
    CHECK(open_clip(cut_path, &id) == 0);
    configure(id);
    CHECK(status(id, MCI_STATUS_LENGTH) == 4);
    play(id);
    step(390, 390);
    CHECK(posted_count == 0);
    step(20, 20);
    CHECK(posted_count == 1 && notified(0, MCI_NOTIFY_SUCCESSFUL, id));
    close_all(id);

    posted_count = 0;
    open_driver();
    CHECK(open_clip(broken_path, &id) == 0);
    configure(id);
    play(id);
    step(250, 250);
    CHECK(status(id, MCI_STATUS_POSITION) == 2 && screen(10, 10) == grey(1));
    step(100, 100);
    CHECK(screen(10, 10) == grey(3));
    step(260, 260);
    CHECK(posted_count == 1 && notified(0, MCI_NOTIFY_SUCCESSFUL, id));
    close_all(id);

    open_driver();
    CHECK(open_clip(junk_path, &id) == MCIERR_INVALID_FILE);
    char missing[MAX_PATH];
    snprintf(missing, sizeof missing, "%s/missing.avi", directory);
    CHECK(open_clip(missing, &id) == MCIERR_FILE_NOT_FOUND);
    char text[MAX_PATH];
    snprintf(text, sizeof text, "%s/clip.txt", directory);
    CHECK(open_clip(text, &id) == MCIERR_EXTENSION_NOT_FOUND);
    CHECK(open_driver() == 1);
    MCI_GENERIC_PARMS generic = {0};
    CHECK(mciSendCommandA(1, MCI_CLOSE, 0, (DWORD_PTR)&generic) == 0);
    CHECK(mciSendCommandA(1, MCI_CLOSE, 0, (DWORD_PTR)&generic) == MCIERR_INVALID_DEVICE_ID);
    CHECK(mciGetDeviceIDA("avivideo") == 0);

    posted_count = 0;
    open_driver();
    CHECK(open_clip(clip_path, &id) == 0);
    configure(id);
    MCI_PLAY_PARMS stray = {0x1234, 0, 0};
    CHECK(mciSendCommandA(id, MCI_PLAY, MCI_NOTIFY, (DWORD_PTR)&stray) == 0);
    step(700, 700);
    CHECK(posted_count == 0 && status(id, MCI_STATUS_MODE) == MCI_MODE_STOP);
    MCI_PLAY_PARMS waiting = {0, 0, 0};
    CHECK(mciSendCommandA(id, MCI_PLAY, MCI_WAIT, (DWORD_PTR)&waiting) == MCIERR_UNSUPPORTED_FUNCTION);
    close_all(id);
}

static void test_mp4_playback(const char *fixture)
{
    posted_count = 0;
    open_driver();
    MCIDEVICEID id = 0;
    CHECK(open_clip(fixture, &id) == 0 && id == 2);
    MCI_DGV_RECT_PARMS source = {0}, destination = {0, {0, 4, 32, 24}};
    CHECK(mciSendCommandA(id, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD_PTR)&source) == 0);
    CHECK(source.rc.right == 64 && source.rc.bottom == 48);
    MCI_DGV_WINDOW_PARMSA window = {0, video_window, SW_SHOWNORMAL, NULL};
    CHECK(mciSendCommandA(id, MCI_WINDOW, MCI_DGV_WINDOW_HWND | MCI_DGV_WINDOW_STATE, (DWORD_PTR)&window) == 0);
    CHECK(mciSendCommandA(id, MCI_PUT, MCI_DGV_PUT_DESTINATION | MCI_DGV_RECT, (DWORD_PTR)&destination) == 0);
    CHECK(status(id, MCI_STATUS_LENGTH) == 6);
    MCI_DGV_SET_PARMS time = {0};
    time.dwTimeFormat = MCI_FORMAT_MILLISECONDS;
    CHECK(mciSendCommandA(id, MCI_SET, MCI_SET_TIME_FORMAT, (DWORD_PTR)&time) == 0);
    CHECK(status(id, MCI_STATUS_LENGTH) == 600);
    time.dwTimeFormat = MCI_FORMAT_FRAMES;
    CHECK(mciSendCommandA(id, MCI_SET, MCI_SET_TIME_FORMAT, (DWORD_PTR)&time) == 0);
    play(id);
    monotonic_decode = true;
    uint32_t first = screen(10, 10) & 255;
    step(150, 150);
    CHECK(status(id, MCI_STATUS_POSITION) == 1 && (screen(10, 10) & 255) > first + 20);
    if (checking_jessie) CHECK(last_mixed == 0); /* Both channels are HQ silence, not the AAC tone. */
    MCI_GENERIC_PARMS pause = {0}, resume = {(DWORD_PTR)((uintptr_t)video_window & 0xffff)};
    CHECK(mciSendCommandA(id, MCI_PAUSE, MCI_WAIT, (DWORD_PTR)&pause) == 0);
    CHECK(posted_count == 1 && notified(0, MCI_NOTIFY_ABORTED, id));
    uint32_t held = screen(10, 10);
    step(500, 0);
    CHECK(status(id, MCI_STATUS_POSITION) == 1 && screen(10, 10) == held);
    CHECK(mciSendCommandA(id, MCI_RESUME, MCI_NOTIFY, (DWORD_PTR)&resume) == 0);
    step(100, 100);
    CHECK(status(id, MCI_STATUS_POSITION) == 2 && (screen(10, 10) & 255) > first + 50);
    step(300, 300);
    CHECK(status(id, MCI_STATUS_POSITION) == 5);
    step(50, 50); /* Completing within the last frame must not rewind its decoder. */
    monotonic_decode = false;
    CHECK(posted_count == 2 && notified(1, MCI_NOTIFY_SUCCESSFUL, id));
    CHECK(status(id, MCI_STATUS_POSITION) == 6 && status(id, MCI_STATUS_MODE) == MCI_MODE_STOP);
    MCI_SET_PARMS mute = {0, 0, MCI_SET_AUDIO_ALL};
    CHECK(mciSendCommandA(id, MCI_SET, MCI_SET_AUDIO | MCI_SET_OFF, (DWORD_PTR)&mute) == 0);
    play(id);
    CHECK((screen(10, 10) & 255) == first);
    step(150, 150);
    CHECK(last_mixed == 0 && status(id, MCI_STATUS_POSITION) == 1);
    MCI_SEEK_PARMS seek = {0, 0};
    CHECK(mciSendCommandA(id, MCI_SEEK, MCI_SEEK_TO_START, (DWORD_PTR)&seek) == 0);
    CHECK(posted_count == 3 && notified(2, MCI_NOTIFY_ABORTED, id));
    CHECK(status(id, MCI_STATUS_POSITION) == 0 && (screen(10, 10) & 255) == first);
    CHECK(mciSendCommandA(id, MCI_SET, MCI_SET_AUDIO | MCI_SET_ON, (DWORD_PTR)&mute) == 0);
    MCI_PLAY_PARMS range = {(DWORD_PTR)((uintptr_t)video_window & 0xffff), 2, 4};
    CHECK(mciSendCommandA(id, MCI_PLAY, MCI_NOTIFY | MCI_FROM | MCI_TO, (DWORD_PTR)&range) == 0);
    step(210, 210);
    CHECK(posted_count == 4 && notified(3, MCI_NOTIFY_SUCCESSFUL, id));
    CHECK(status(id, MCI_STATUS_POSITION) == 4);
    range.dwFrom = 7;
    CHECK(mciSendCommandA(id, MCI_PLAY, MCI_FROM, (DWORD_PTR)&range) == MCIERR_OUTOFRANGE);
    CHECK(mciSendCommandA(id, MCI_SEEK, MCI_SEEK_TO_START, (DWORD_PTR)&seek) == 0);
    play(id);
    monotonic_decode = true;
    step(250, 250);
    step(100, 0);
    uint32_t ahead = screen(10, 10);
    step(10, 10); /* Audio corrects the video clock backward, not a seek. */
    CHECK(status(id, MCI_STATUS_POSITION) == 3 && screen(10, 10) == ahead);
    monotonic_decode = false;
    close_pending = true;
    step(1, 0);
    close_pending = false;
    CHECK(posted_count == 5 && notified(4, MCI_NOTIFY_ABORTED, id));
    close_all(id);
}

static void test_mp4(const char *fixture, const char *wide_fixture)
{
    test_mp4_playback(fixture);
    MCIDEVICEID id = 0;
    MCI_DGV_RECT_PARMS source = {0}, destination = {0};
    MCI_DGV_WINDOW_PARMSA window = {0, video_window, SW_SHOWNORMAL, NULL};
    char assets[MAX_PATH], path[MAX_PATH], avi[MAX_PATH], mp4[MAX_PATH], up[MAX_PATH], settings[MAX_PATH];
    snprintf(assets, sizeof assets, "%s/assets", directory); SDL_CreateDirectory(assets);
    snprintf(path, sizeof path, "%s/assets/VIDEO", directory); SDL_CreateDirectory(path);
    snprintf(path, sizeof path, "%s/assets/VIDEO_UP", directory); SDL_CreateDirectory(path);
    snprintf(path, sizeof path, "%s/assets/VIDEO/RAT", directory); SDL_CreateDirectory(path);
    snprintf(avi, sizeof avi, "%s/assets/VIDEO/CLIP.AVI", directory);
    snprintf(mp4, sizeof mp4, "%s/assets/VIDEO/CLIP.mp4", directory);
    snprintf(up, sizeof up, "%s/assets/VIDEO_UP/CLIP.mp4", directory);
    snprintf(settings, sizeof settings, "%s/assets/settings.ini", directory);
    remove(settings); remove(up);
    CHECK(CopyFileA(clip_path, avi, FALSE));
    CHECK(CopyFileA(fixture, mp4, FALSE));
    snprintf(path, sizeof path, "%s/assets/VIDEO_UP/OTHER.mp4", directory);
    CHECK(CopyFileA(fixture, path, FALSE)); /* Upscaled videos exist, but not this clip. */
    CHECK(rr_settings_open(settings, &g_shim.settings) == RR_OK);
    CHECK(rr95_seed_registry_defaults(g_shim.settings, assets) == RR_OK);
    CHECK(rr95_videos_startup(g_shim.settings, assets));
    CHECK(rr95_videos_select(3));
    open_driver(); CHECK(open_clip(avi, &id) == 0);
    CHECK(mciSendCommandA(id, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD_PTR)&source) == 0);
    CHECK(source.rc.right == 64 && source.rc.bottom == 48); /* Missing upscale uses hi-res. */
    close_all(id);
    write_file(up, (const uint8_t *)"not a video", 11);
    open_driver(); CHECK(open_clip(avi, &id) == 0);
    CHECK(mciSendCommandA(id, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD_PTR)&source) == 0 && source.rc.right == 64);
    close_all(id);
    write_file(mp4, (const uint8_t *)"not a video", 11);
    open_driver(); CHECK(open_clip(avi, &id) == 0);
    CHECK(mciSendCommandA(id, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD_PTR)&source) == 0 && source.rc.right == 16);
    close_all(id);
    snprintf(avi, sizeof avi, "%s/assets/VIDEO/RAT/BANZAI.AVI", directory);
    CHECK(CopyFileA(clip_path, avi, FALSE));
    open_driver(); CHECK(open_clip(avi, &id) == 0);
    CHECK(mciSendCommandA(id, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD_PTR)&source) == 0 && source.rc.right == 16);
    close_all(id);
    snprintf(mp4, sizeof mp4, "%s/assets/VIDEO/LOSE5.mp4", directory);
    snprintf(avi, sizeof avi, "%s/assets/VIDEO/LOSE5.AVI", directory);
    CHECK(CopyFileA(wide_fixture, mp4, FALSE));
    CHECK(rr95_videos_select(2));
    open_driver(); CHECK(open_clip(avi, &id) == 0);
    CHECK(mciSendCommandA(id, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD_PTR)&source) == 0);
    CHECK(source.rc.left == 231 && source.rc.right == 1458 && source.rc.bottom == 1080);
    uint32_t width, height;
    CHECK(shim_mci_display_aspect(id, &width, &height) && width == 1458 && height == 1080);
    CHECK(rr95_videos_destination(id, &destination.rc) && destination.rc.left == 0 && destination.rc.top == 3);
    SetRect(&destination.rc, 0, 0, 60, 44);
    CHECK(mciSendCommandA(id, MCI_WINDOW, MCI_DGV_WINDOW_HWND | MCI_DGV_WINDOW_STATE, (DWORD_PTR)&window) == 0);
    CHECK(mciSendCommandA(id, MCI_PUT, MCI_DGV_PUT_DESTINATION | MCI_DGV_RECT, (DWORD_PTR)&destination) == 0);
    play(id);
    CHECK((screen(3, 20) & 255) > 10 && (screen(60, 20) & 255) > 10); /* No baked-in bars remain. */
    close_all(id);
    CHECK(rr_settings_close(g_shim.settings) == RR_OK);
    g_shim.settings = NULL;
}

static void test_jessie_audio(const char *fixture)
{
    char root[MAX_PATH], path[MAX_PATH], avi[MAX_PATH], settings[MAX_PATH];
    snprintf(root, sizeof root, "%s/jessie", directory); SDL_CreateDirectory(root);
    snprintf(path, sizeof path, "%s/jessie/VIDEO", directory); SDL_CreateDirectory(path);
    snprintf(path, sizeof path, "%s/jessie/VIDEO_UP", directory); SDL_CreateDirectory(path);
    snprintf(path, sizeof path, "%s/jessie/VIDEO/JESSIE.mp4", directory);
    CHECK(CopyFileA(fixture, path, FALSE));
    snprintf(path, sizeof path, "%s/jessie/VIDEO_UP/JESSIE.mp4", directory);
    CHECK(CopyFileA(fixture, path, FALSE));
    snprintf(avi, sizeof avi, "%s/jessie/VIDEO/JESSIE.AVI", directory);
    CHECK(CopyFileA(clip_path, avi, FALSE));
    snprintf(settings, sizeof settings, "%s/jessie/settings.ini", directory);
    remove(settings);
    CHECK(rr_settings_open(settings, &g_shim.settings) == RR_OK);
    CHECK(rr95_seed_registry_defaults(g_shim.settings, root) == RR_OK);
    CHECK(rr95_videos_startup(g_shim.settings, root));
    CHECK(rr95_jessie_audio_startup(g_shim.settings) && rr95_jessie_audio_enabled());
    uint8_t mp3[30 * 417];
    size_t length = test_mp3(mp3, 30, 0, 0, 0), rrm_bytes = 0;
    uint8_t *rrm = NULL;
    char error[160];
    CHECK(rr_rrm_encode(mp3, length, 123, &rrm, &rrm_bytes, error, sizeof error));
    snprintf(hq_path, sizeof hq_path, "%s/jessie/P_JESSIE.rrm", directory);
    write_file(hq_path, rrm, rrm_bytes);
    hq_enabled = checking_jessie = true;
    for (int quality = 2; quality <= 3; ++quality) {
        CHECK(rr95_videos_select(quality));
        int before = hq_opens;
        test_mp4_playback(avi);
        CHECK(hq_opens == before + 1);
    }
    checking_jessie = false;
    posted_count = 0;
    open_driver();
    MCIDEVICEID id = 0;
    CHECK(open_clip(avi, &id) == 0);
    play(id);
    step(150, 150);
    CHECK(last_mixed == 0 && status(id, MCI_STATUS_POSITION) == 1);
    fail_hq_decode = true;
    step(10, 10);
    fail_hq_decode = false;
    uint64_t until = GetTickCount64() + 10000;
    bool audio_done = false, audio_failed = false;
    size_t ready = rr_mp4_audio_ready(last_clip, &audio_done, &audio_failed);
    while (ready < 300 * 48 * 4 && !audio_done && GetTickCount64() < until) {
        Sleep(1);
        ready = rr_mp4_audio_ready(last_clip, &audio_done, &audio_failed);
    }
    CHECK(ready >= 300 * 48 * 4 && !audio_failed);
    step(100, 100);
    CHECK(status(id, MCI_STATUS_POSITION) == 2 && last_mixed != 0 && posted_count == 0);
    step(350, 350);
    CHECK(posted_count == 1 && notified(0, MCI_NOTIFY_SUCCESSFUL, id));
    close_all(id);
    posted_count = 0;
    open_driver();
    CHECK(open_clip(avi, &id) == 0);
    MCI_PLAY_PARMS range = {(DWORD_PTR)((uintptr_t)video_window & 0xffff), 4, 6};
    fail_hq_decode = true;
    CHECK(mciSendCommandA(id, MCI_PLAY, MCI_NOTIFY | MCI_FROM | MCI_TO, (DWORD_PTR)&range) == 0);
    fail_hq_decode = false;
    step(10, 10);
    CHECK(status(id, MCI_STATUS_POSITION) == 4 && last_mixed != 0);
    step(200, 200);
    CHECK(posted_count == 1 && notified(0, MCI_NOTIFY_SUCCESSFUL, id));
    close_all(id);
    CHECK(rr_feature_flag_save(g_shim.settings, "RR95JessieVideoHQAudio", false));
    CHECK(rr95_jessie_audio_startup(g_shim.settings));
    int before = hq_opens;
    test_mp4_playback(avi);
    CHECK(hq_opens == before);
    CHECK(rr_feature_flag_save(g_shim.settings, "RR95JessieVideoHQAudio", true));
    CHECK(rr95_jessie_audio_startup(g_shim.settings));
    hq_enabled = false;
    test_mp4_playback(avi);
    CHECK(hq_opens == before);
    hq_enabled = true;
    rrm[rrm_bytes - 1] ^= 1; /* Complete CRC validation rejects a damaged tail. */
    write_file(hq_path, rrm, rrm_bytes);
    free(rrm);
    test_mp4_playback(avi);
    CHECK(hq_opens == ++before);
    remove(hq_path);
    test_mp4_playback(avi);
    CHECK(hq_opens == ++before);
    CHECK(rr95_videos_select(1));
    open_driver();
    id = 0;
    CHECK(open_clip(avi, &id) == 0);
    MCI_DGV_RECT_PARMS source = {0};
    CHECK(mciSendCommandA(id, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD_PTR)&source) == 0 && source.rc.right == 16);
    CHECK(hq_opens == before);
    close_all(id);
    hq_enabled = false;
    rr95_jessie_audio_shutdown();
    CHECK(rr_settings_close(g_shim.settings) == RR_OK);
    g_shim.settings = NULL;
}

static void test_showroom(const char *fixture, const char *wide_fixture)
{
    char root[MAX_PATH], path[MAX_PATH], avi[MAX_PATH], restored[MAX_PATH], up[MAX_PATH], settings[MAX_PATH];
    snprintf(root, sizeof root, "%s/showroom", directory);
    CHECK(SDL_CreateDirectory(root));
    const char *folders[] = {"VIDEO", "VIDEO/RAT", "rr95data", "rr95data/VIDEOS", "rr95data/VIDEOS/SHOWROOM",
                           "rr95data/VIDEOS/SHOWROOM/RAT", "rr95data/VIDEOS/SHOWROOM_UP", "rr95data/VIDEOS/SHOWROOM_UP/RAT"};
    for (unsigned i = 0; i < sizeof folders / sizeof *folders; ++i) {
        snprintf(path, sizeof path, "%s/showroom/%s", directory, folders[i]); CHECK(SDL_CreateDirectory(path));
    }
    snprintf(avi, sizeof avi, "%s/showroom/VIDEO/RAT/BANZAI.AVI", directory);
    snprintf(restored, sizeof restored, "%s/showroom/rr95data/VIDEOS/SHOWROOM/RAT/BANZAI.mp4", directory);
    snprintf(up, sizeof up, "%s/showroom/rr95data/VIDEOS/SHOWROOM_UP/RAT/BANZAI.mp4", directory);
    snprintf(settings, sizeof settings, "%s/showroom/settings.ini", directory);
    CHECK(CopyFileA(clip_path, avi, FALSE));
    CHECK(CopyFileA(fixture, restored, FALSE));
    CHECK(CopyFileA(wide_fixture, up, FALSE));
    remove(settings);
    CHECK(rr_settings_open(settings, &g_shim.settings) == RR_OK);
    CHECK(rr95_seed_registry_defaults(g_shim.settings, root) == RR_OK);
    CHECK(rr95_showroom_startup(g_shim.settings, root, root));
    CHECK(rr95_videos_startup(g_shim.settings, root) && rr95_videos_select(0));
    strcpy(g_shim.data_directory, root);
    CHECK(rr95_showroom_play("Rat/Banzai") && !rr95_showroom_play("Intro") && !g_dwVideoMode);
    const int widths[] = {1920, 64, 64, 16};
    for (int i = 0; i < 4; ++i) {
        if (i == 1) write_file(up, (const uint8_t *)"not a video", 11);
        if (i == 2) CHECK(DeleteFileA(up));
        if (i == 3) write_file(restored, (const uint8_t *)"not a video", 11);
        open_driver();
        MCIDEVICEID id = 0;
        CHECK(open_clip(avi, &id) == 0 && shim_mci_showroom(id));
        MCI_DGV_RECT_PARMS source = {0}, destination = {0};
        CHECK(mciSendCommandA(id, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD_PTR)&source) == 0);
        CHECK(source.rc.right == widths[i]);
        CHECK(rr95_videos_destination(id, &destination.rc));
        CHECK(destination.rc.top == 20 && destination.rc.bottom == 344);
        CHECK(destination.rc.right <= 640 && destination.rc.left >= 0);
        close_all(id);
    }
    CHECK(CopyFileA(fixture, restored, FALSE));
    CHECK(CopyFileA(wide_fixture, up, FALSE));
    rr95_showroom_scan();
    for (int choice = 0; choice < 3; ++choice) {
        CHECK(rr95_showroom_select(choice));
        open_driver();
        MCIDEVICEID id = 0;
        CHECK(open_clip(avi, &id) == 0);
        MCI_DGV_RECT_PARMS source = {0};
        CHECK(mciSendCommandA(id, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD_PTR)&source) == 0);
        CHECK(source.rc.right == (choice == 0 ? 16 : choice == 1 ? 64 : 1920));
        close_all(id);
    }
    CHECK(DeleteFileA(avi));
    open_driver();
    MCIDEVICEID id = 0;
    CHECK(open_clip(avi, &id) == 0 && shim_mci_showroom(id));
    close_all(id);
    CHECK(rr_feature_flag_save(g_shim.settings, "RR95ShowroomVideos", false));
    CHECK(rr95_showroom_startup(g_shim.settings, root, root) && !rr95_showroom_play("Rat/Banzai"));
    open_driver();
    CHECK(open_clip(avi, &id) != 0);
    shim_mci_shutdown();
    CHECK(rr_settings_close(g_shim.settings) == RR_OK);
    g_shim.settings = NULL;
    *g_shim.data_directory = 0;
}

static void test_retail_clip(const char *requested)
{
    char root[MAX_PATH], settings[MAX_PATH];
    snprintf(root, sizeof root, "%s", requested);
    char *name = strrchr(root, '/');
    if (!name) name = strrchr(root, '\\');
    CHECK(name != NULL);
    if (!name) return;
    *name = 0;
    name = strrchr(root, '/');
    if (!name) name = strrchr(root, '\\');
    CHECK(name != NULL);
    if (!name) return;
    *name = 0;
    snprintf(settings, sizeof settings, "%s/retail-clip.ini", directory);
    CHECK(rr_settings_open(settings, &g_shim.settings) == RR_OK);
    CHECK(rr95_seed_registry_defaults(g_shim.settings, root) == RR_OK);
    CHECK(rr95_videos_startup(g_shim.settings, root) && rr95_videos_select(2));
    CHECK(platform_api.window_set_size(g_shim.window, 800, 600) == RR_OK);
    RRRenderMode mode = {640, 480, RR_PIXEL_XRGB8888};
    CHECK(g_shim.renderer_api->set_mode(g_shim.renderer, &mode) == RR_OK);
    CHECK(g_shim.renderer_api->set_integer_scaling(g_shim.renderer, false) == RR_OK);
    open_driver();
    MCIDEVICEID id = 0;
    CHECK(open_clip(requested, &id) == 0);
    MCI_DGV_WINDOW_PARMSA window = {0, video_window, SW_SHOWNORMAL, NULL};
    CHECK(mciSendCommandA(id, MCI_WINDOW, MCI_DGV_WINDOW_HWND | MCI_DGV_WINDOW_STATE, (DWORD_PTR)&window) == 0);
    MCI_DGV_RECT_PARMS source = {0}, destination = {0};
    CHECK(mciSendCommandA(id, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD_PTR)&source) == 0);
    CHECK(source.rc.left == 231 && source.rc.right == 1458 && source.rc.bottom == 1080);
    CHECK(rr95_videos_destination(id, &destination.rc));
    destination.rc.left -= 2; destination.rc.top -= 2; /* Fake window origin. */
    CHECK(mciSendCommandA(id, MCI_PUT, MCI_DGV_PUT_DESTINATION | MCI_DGV_RECT, (DWORD_PTR)&destination) == 0);
    play(id);
    for (int i = 0; i < 30; ++i) step(100, 100);
    printf("Retail LOSE5 source crop: %ld,%ld %ldx%ld; rendered at 800x600.\n",
           (long)source.rc.left, (long)source.rc.top, (long)source.rc.right, (long)source.rc.bottom);
    close_all(id);
    CHECK(rr_settings_close(g_shim.settings) == RR_OK);
    g_shim.settings = NULL;
}

int main(int argc, char **argv)
{
    directory = argc > 1 ? argv[1] : ".";
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    SDL_CreateDirectory(directory);
    platform_api = *rr_platform_sdl3();
    platform_api.ticks_ms = fake_ticks;
    g_shim.platform_api = &platform_api;
    g_shim.renderer_api = rr_renderer_sdl3();
    RRPlatformDesc desc = {"data"};
    if (platform_api.initialize(&desc, &g_shim.platform) != RR_OK) {
        fprintf(stderr, "offscreen SDL3 platform failed to start\n");
        return 1;
    }
    RRWindowDesc window_desc = {"rr95 MCI test", 64, 48, 0};
    CHECK(platform_api.window_create(g_shim.platform, &window_desc, &g_shim.window) == RR_OK);
    RRRenderMode mode = {64, 48, RR_PIXEL_XRGB8888};
    CHECK(g_shim.renderer_api->initialize(g_shim.window, &mode, &g_shim.renderer) == RR_OK);
    if (!g_shim.renderer) {
        return 1;
    }
    RRSurfaceDesc surface = {64, 48, RR_PIXEL_XRGB8888};
    CHECK(g_shim.renderer_api->surface_create(g_shim.renderer, &surface, &primary) == RR_OK);
    CHECK(g_shim.renderer_api->surface_fill(primary, NULL, 0x400000) == RR_OK);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, directory, 100000) == RR_OK);
    mixer = rr_mixer_create(RATE, NULL);
    build_clips();

    test_game_sequence();
    test_pause_resume();
    test_stop_and_close_request();
    test_audio_off_and_lead();
    test_master_volume();
    test_damaged_files();
    if (argc > 3) {
        test_mp4(argv[2], argv[3]);
        test_jessie_audio(argv[2]);
        test_showroom(argv[2], argv[3]);
    }
    if (argc > 4) test_retail_clip(argv[4]);

    shim_mci_shutdown();
    rr_mixer_destroy(mixer);
    g_shim.renderer_api->shutdown(g_shim.renderer);
    platform_api.window_destroy(g_shim.window);
    platform_api.shutdown(g_shim.platform);
    if (failures) {
        fprintf(stderr, "%d MCI check(s) failed\n", failures);
        return 1;
    }
    puts("MCI open, window, play, notify, pause, stop, close and damaged clip checks passed.");
    return 0;
}
