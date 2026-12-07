#include "../src/features/jessie_video_audio.h"
#include "../src/features/hq_music.h"
#include "../src/audio/mp3.h"
#include "../src/settings/feature_flags.h"
#include <windows.h>
#include <direct.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, live, opens;
static bool anniversary = true, hq = true, present = true, slow;
static uint32_t track_frames = 32000, fail_at = UINT32_MAX;
static RRSoundFormat track_format = {8000, 2, 16};
static atomic_uint read_frames;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

struct RRMP3Stream {
    RRSoundFormat format;
    uint32_t frames, position, fail_at;
    bool failed, slow;
};

void shim_log(const char *format, ...) { (void)format; }
bool rr95_videos_enabled(void) { return anniversary; }
bool rr95_hq_music_enabled(void) { return hq; }
RRMP3Stream *rr95_hq_music_open(const char *song)
{
    CHECK(!strcmp(song, "P_JESSIE"));
    ++opens;
    if (!present) return NULL;
    RRMP3Stream *stream = calloc(1, sizeof *stream);
    if (stream) {
        *stream = (RRMP3Stream){track_format, track_frames, 0, fail_at, false, slow};
        ++live;
    }
    return stream;
}
void rr_mp3_stream_close(RRMP3Stream *stream) { if (stream) { --live; free(stream); } }
RRSoundFormat rr_mp3_stream_format(const RRMP3Stream *stream) { return stream->format; }
uint32_t rr_mp3_stream_frames(const RRMP3Stream *stream) { return stream->frames; }
bool rr_mp3_stream_failed(const RRMP3Stream *stream) { return stream->failed; }
static int16_t source_sample(uint32_t frame, unsigned channel)
{
    return (int16_t)((int)(frame * (channel ? 53 : 37) % 20000) - 10000);
}
uint32_t rr_mp3_stream_read(RRMP3Stream *stream, int16_t *out, uint32_t frames)
{
    if (stream->slow) Sleep(1);
    if (stream->position >= stream->fail_at) { stream->failed = true; return 0; }
    if (frames > stream->frames - stream->position) frames = stream->frames - stream->position;
    if (frames > stream->fail_at - stream->position) frames = stream->fail_at - stream->position;
    for (uint32_t i = 0; i < frames; ++i)
        for (unsigned channel = 0; channel < 2; ++channel)
            out[i * 2 + channel] = source_sample(stream->position + i, channel);
    stream->position += frames;
    atomic_fetch_add(&read_frames, frames);
    return frames;
}

static RRJessieAudio *open_audio(const char *path, uint64_t duration, size_t *bytes)
{
    RRSoundFormat format;
    return rr95_jessie_audio_open(path, duration, &format, bytes);
}

static void test_gates(RRSettings *settings)
{
    size_t bytes = 0;
    CHECK(rr95_jessie_audio_startup(settings) && rr95_jessie_audio_enabled());
    CHECK(!open_audio("DUEL.mp4", 4000000, &bytes));
    CHECK(!open_audio("JESSIE.avi", 4000000, &bytes));
    CHECK(!open_audio("NOT_JESSIE.mp4", 4000000, &bytes));
    CHECK(!open_audio(NULL, 4000000, &bytes));
    CHECK(!open_audio("JESSIE.mp4", 0, &bytes));
    CHECK(opens == 0);
    hq = false; CHECK(!open_audio("JESSIE.mp4", 4000000, &bytes)); hq = true;
    anniversary = false; CHECK(!open_audio("JESSIE.mp4", 4000000, &bytes)); anniversary = true;
    CHECK(opens == 0);
    present = false; CHECK(!open_audio("JESSIE.mp4", 4000000, &bytes)); present = true;
    track_format.channels = 1; CHECK(!open_audio("JESSIE.mp4", 4000000, &bytes)); track_format.channels = 2;
    track_frames = 8000; CHECK(!open_audio("JESSIE.mp4", 4000000, &bytes));
    track_frames = 80000; CHECK(!open_audio("JESSIE.mp4", 4000000, &bytes)); track_frames = 32000;
    CHECK(!open_audio("JESSIE.mp4", 3600000000ull, &bytes));
    CHECK(live == 0);
    CHECK(rr_feature_flag_save(settings, "RR95JessieVideoHQAudio", false));
    CHECK(rr95_jessie_audio_startup(settings) && !rr95_jessie_audio_enabled());
    int before = opens;
    CHECK(!open_audio("JESSIE.mp4", 4000000, &bytes) && opens == before);
    CHECK(rr_feature_flag_save(settings, "RR95JessieVideoHQAudio", true));
    CHECK(rr95_jessie_audio_startup(settings));
}

static void test_timeline(void)
{
    RRSoundFormat format;
    size_t bytes = 0;
    RRJessieAudio *audio = rr95_jessie_audio_open("C:\\game\\VIDEO_UP\\jessie.MP4", 4000000, &format, &bytes);
    CHECK(audio && bytes == 32000 * 4 && format.rate == 8000 && format.channels == 2 && format.bits == 16);
    if (!audio) return;
    uint8_t *pcm = malloc(bytes + 16);
    memset(pcm, 0x5a, bytes + 16);
    CHECK(!rr95_jessie_audio_stream(audio, NULL));
    CHECK(rr95_jessie_audio_stream(audio, pcm));
    CHECK(!rr95_jessie_audio_stream(audio, pcm));
    CHECK(rr95_jessie_audio_wait(audio, 4000000));
    bool done = false, failed = true;
    CHECK(rr95_jessie_audio_ready(audio, &done, &failed) == bytes && !failed);
    int16_t *samples = (int16_t *)pcm;
    for (uint32_t i = 0; i < 32000; ++i) {
        for (unsigned channel = 0; channel < 2; ++channel) {
            int16_t expected = 0;
            if (i >= 6480) {
                uint64_t phase = (uint64_t)(i - 6480) * 1000;
                uint32_t source = (uint32_t)(phase / 1001), fraction = (uint32_t)(phase % 1001);
                expected = (int16_t)((source_sample(source, channel) * (int32_t)(1001 - fraction) +
                                     source_sample(source + 1, channel) * (int32_t)fraction) / 1001);
            }
            CHECK(samples[i * 2 + channel] == expected);
        }
    }
    for (size_t i = 0; i < 16; ++i) CHECK(pcm[bytes + i] == 0x5a);
    CHECK(rr95_jessie_audio_wait(audio, 0)); /* Replaying/seeking never rewrites the timeline. */
    CHECK(rr95_jessie_audio_wait(audio, 2000000));
    rr95_jessie_audio_close(audio);
    free(pcm);
    CHECK(live == 0);
}

static void test_failure_and_cancel(void)
{
    size_t bytes = 0;
    fail_at = 9000;
    RRJessieAudio *audio = open_audio("JESSIE.mp4", 4000000, &bytes);
    CHECK(audio != NULL);
    uint8_t *pcm = calloc(1, bytes);
    rr95_jessie_audio_stream(audio, pcm);
    CHECK(!rr95_jessie_audio_wait(audio, 4000000));
    bool failed = false;
    rr95_jessie_audio_ready(audio, NULL, &failed);
    CHECK(failed);
    rr95_jessie_audio_close(audio);
    free(pcm);
    CHECK(live == 0);
    fail_at = UINT32_MAX;

    track_frames = 1600000; slow = true; atomic_store(&read_frames, 0);
    audio = open_audio("JESSIE.mp4", 200000000, &bytes);
    CHECK(audio != NULL);
    pcm = calloc(1, bytes);
    CHECK(rr95_jessie_audio_stream(audio, pcm));
    uint64_t before = GetTickCount64();
    rr95_jessie_audio_close(audio);
    CHECK(GetTickCount64() - before < 1000 && atomic_load(&read_frames) < track_frames);
    free(pcm);
    track_frames = 32000; slow = false;
    CHECK(live == 0);
    rr95_jessie_audio_close(NULL);
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    _mkdir(argv[1]);
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s/flags.ini", argv[1]);
    remove(path);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    test_gates(settings);
    test_timeline();
    test_failure_and_cancel();
    CHECK(rr_feature_flag_save(settings, "RR95JessieVideoHQAudio", false));
    CHECK(rr_settings_close(settings) == RR_OK);
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    CHECK(rr95_jessie_audio_startup(settings) && !rr95_jessie_audio_enabled());
    CHECK(rr_settings_close(settings) == RR_OK);
    rr95_jessie_audio_shutdown();
    CHECK(!rr95_jessie_audio_enabled());
    if (failures) return 1;
    puts("Jessie HQ video settings, gating, stereo timeline, failure and cancellation checks passed.");
    return 0;
}
