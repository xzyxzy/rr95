#include "jessie_video_audio.h"
#include "anniversary_videos.h"
#include "hq_music.h"
#include "../audio/mp3.h"
#include "../settings/feature_flags.h"
#include "../shim/shim.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

/* Both anniversary tracks are the same 30 fps master played at 30000/1001.
 * Correlation against the HQ song places its start 810 ms into that timeline. */
enum { DELAY_US = 810000, BLOCK_FRAMES = 2048, MAX_PCM = 128 * 1024 * 1024 };
static bool enabled;

struct RRJessieAudio {
    RRMP3Stream *stream;
    RRSoundFormat format;
    uint32_t frames, delay;
    uint8_t *pcm;
    HANDLE thread, primed;
    atomic_bool cancel, done, failed;
    atomic_uint ready;
};

bool rr95_jessie_audio_startup(RRSettings *settings)
{
    enabled = false;
    return rr_feature_flag_load_default(settings, "RR95JessieVideoHQAudio", true, &enabled);
}

void rr95_jessie_audio_shutdown(void) { enabled = false; }
bool rr95_jessie_audio_enabled(void) { return enabled; }

void rr95_jessie_audio_close(RRJessieAudio *audio)
{
    if (!audio) return;
    atomic_store(&audio->cancel, true);
    if (audio->thread) {
        WaitForSingleObject(audio->thread, INFINITE);
        CloseHandle(audio->thread);
    }
    if (audio->primed) CloseHandle(audio->primed);
    rr_mp3_stream_close(audio->stream);
    free(audio);
}

RRJessieAudio *rr95_jessie_audio_open(const char *path, uint64_t duration_us,
                                     RRSoundFormat *format, size_t *bytes)
{
    if (!enabled || !rr95_videos_enabled() || !rr95_hq_music_enabled() || !path || !duration_us ||
        duration_us > 3600000000ull || !format || !bytes)
        return NULL;
    const char *name = path;
    for (const char *p = path; *p; ++p) if (*p == '/' || *p == '\\') name = p + 1;
    if (_stricmp(name, "JESSIE.mp4")) return NULL;
    RRMP3Stream *stream = rr95_hq_music_open("P_JESSIE");
    if (!stream) return NULL;
    RRSoundFormat source = rr_mp3_stream_format(stream);
    uint64_t frames = duration_us / 1000000u * source.rate +
                      (duration_us % 1000000u * source.rate + 999999u) / 1000000u;
    uint32_t delay = (uint32_t)((uint64_t)DELAY_US * source.rate / 1000000u);
    uint32_t source_frames = rr_mp3_stream_frames(stream);
    uint64_t needed = frames > delay ? (frames - delay - 1) * 1000u / 1001u + 2 : 0;
    if (source.channels != 2 || source.bits != 16 || !source.rate || !frames || frames > MAX_PCM / 4 ||
        needed > source_frames || source_frames - needed > (uint64_t)source.rate * 3) {
        shim_log("Jessie video: HQ track length or format does not fit; using the embedded audio");
        rr_mp3_stream_close(stream);
        return NULL;
    }
    RRJessieAudio *audio = calloc(1, sizeof *audio);
    if (!audio) { rr_mp3_stream_close(stream); return NULL; }
    audio->stream = stream;
    audio->format = source;
    audio->frames = (uint32_t)frames;
    audio->delay = delay;
    *format = source;
    *bytes = (size_t)frames * 4;
    return audio;
}

typedef struct Samples {
    int16_t pcm[BLOCK_FRAMES * 2];
    uint32_t at, count;
} Samples;

static bool sample(RRJessieAudio *audio, Samples *samples, int16_t out[2])
{
    if (samples->at == samples->count) {
        samples->count = rr_mp3_stream_read(audio->stream, samples->pcm, BLOCK_FRAMES);
        samples->at = 0;
        if (!samples->count || rr_mp3_stream_failed(audio->stream)) return false;
    }
    memcpy(out, samples->pcm + samples->at++ * 2, 4);
    return true;
}

static DWORD WINAPI decode(LPVOID parameter)
{
    RRJessieAudio *audio = parameter;
    Samples samples = {0};
    int16_t current[2] = {0}, next[2] = {0}, output[BLOCK_FRAMES * 2];
    uint32_t source_at = 0;
    bool have_samples = false;
    for (uint32_t frame = 0; frame < audio->frames && !atomic_load(&audio->cancel);) {
        uint32_t count = audio->frames - frame;
        if (count > BLOCK_FRAMES) count = BLOCK_FRAMES;
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t position = frame + i;
            if (position < audio->delay) {
                output[i * 2] = output[i * 2 + 1] = 0;
                continue;
            }
            if (!have_samples) {
                if (!sample(audio, &samples, current) || !sample(audio, &samples, next)) goto failed;
                have_samples = true;
            }
            uint64_t phase = (uint64_t)(position - audio->delay) * 1000u;
            uint32_t source = (uint32_t)(phase / 1001u), fraction = (uint32_t)(phase % 1001u);
            while (source_at < source) {
                memcpy(current, next, sizeof current);
                if (!sample(audio, &samples, next)) goto failed;
                ++source_at;
            }
            for (unsigned channel = 0; channel < 2; ++channel)
                output[i * 2 + channel] = (int16_t)((current[channel] * (int32_t)(1001 - fraction) +
                                                    next[channel] * (int32_t)fraction) / 1001);
        }
        memcpy(audio->pcm + (size_t)frame * 4, output, (size_t)count * 4);
        frame += count;
        atomic_store(&audio->ready, frame * 4);
        if (frame >= audio->delay + BLOCK_FRAMES) SetEvent(audio->primed);
    }
    goto done;
failed:
    atomic_store(&audio->failed, true);
done:
    atomic_store(&audio->done, true);
    SetEvent(audio->primed);
    return 0;
}

bool rr95_jessie_audio_stream(RRJessieAudio *audio, uint8_t *pcm)
{
    if (!audio || !pcm || audio->thread) return false;
    audio->pcm = pcm;
    audio->primed = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!audio->primed) return false;
    audio->thread = CreateThread(NULL, 0, decode, audio, 0, NULL);
    return audio->thread && WaitForSingleObject(audio->primed, 10000) == WAIT_OBJECT_0 &&
           !atomic_load(&audio->failed);
}

size_t rr95_jessie_audio_ready(const RRJessieAudio *audio, bool *done, bool *failed)
{
    if (done) *done = audio && atomic_load(&audio->done);
    if (failed) *failed = audio && atomic_load(&audio->failed);
    return audio ? atomic_load(&audio->ready) : 0;
}

bool rr95_jessie_audio_wait(RRJessieAudio *audio, uint64_t at_us)
{
    if (!audio || !audio->thread) return false;
    uint64_t frame = at_us / 1000000u * audio->format.rate +
                     at_us % 1000000u * audio->format.rate / 1000000u;
    uint64_t wanted = frame + BLOCK_FRAMES;
    if (wanted > audio->frames) wanted = audio->frames;
    uint64_t until = GetTickCount64() + 10000;
    while (atomic_load(&audio->ready) < wanted * 4 && !atomic_load(&audio->done)) {
        if (GetTickCount64() >= until) return false;
        WaitForSingleObject(audio->thread, 1);
    }
    return !atomic_load(&audio->failed) && atomic_load(&audio->ready) >= wanted * 4;
}
