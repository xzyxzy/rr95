#include "skip_music_silence.h"
#include "../settings/feature_flags.h"
#include "../common/byte_order.h"

#include <windows.h>
#include <string.h>

enum { BLOCK = 4096, QUIET_PEAK = 32, MIN_MS = 80, KEEP_MS = 15 };
static bool enabled;
static SRWLOCK cache_lock = SRWLOCK_INIT;
static struct { uint64_t id; uint32_t frames; RRMusicSpan span; } cache[32];
static unsigned next_slot;

bool rr95_music_silence_startup(RRSettings *settings)
{
    return rr_feature_flag_load_default(settings, "RR95SkipMusicSilence", true, &enabled);
}

bool rr95_music_silence_enabled(void) { return enabled; }

static bool audible(const uint8_t *pcm, RRSoundFormat f)
{
    for (unsigned c = 0; c < f.channels; ++c) {
        int sample = f.bits == 8 ? (pcm[c] - 128) * 256 : (int16_t)rr_le16(pcm + 2 * c);
        if (sample < -QUIET_PEAK || sample > QUIET_PEAK) return true;
    }
    return false;
}

bool rr95_music_silence_measure(RRSoundFormat f, uint32_t frames, RRMusicRead read, void *user, RRMusicSpan *span)
{
    *span = (RRMusicSpan){0, frames};
    if (!enabled || !frames) return true;
    if ((f.bits != 8 && f.bits != 16) || (f.channels != 1 && f.channels != 2) || !f.rate || f.rate > 96000) return false;
    int16_t buffer[2 * BLOCK];
    uint32_t stride = f.channels * (f.bits / 8u), first = frames, end = 0;
    for (uint32_t at = 0; at < frames && first == frames;) {
        uint32_t n = frames - at < BLOCK ? frames - at : BLOCK;
        if (!read(user, at, n, buffer)) return false;
        for (uint32_t i = 0; i < n; ++i) if (audible((const uint8_t *)buffer + i * stride, f)) {
            first = at + i;
            break;
        }
        at += n;
    }
    if (first == frames) return true; /* A silent track is not a zero-duration playlist loop. */

    /* Read each tail window forwards for MP3 decoder continuity. Only expand backwards
     * if everything up to the known end was quiet. Interior pauses never shorten a song. */
    uint32_t window = 4 * f.rate;
    for (uint32_t limit = frames; !end;) {
        uint32_t start = limit - first > window ? limit - window : first;
        for (uint32_t at = start; at < limit;) {
            uint32_t n = limit - at < BLOCK ? limit - at : BLOCK;
            if (!read(user, at, n, buffer)) return false;
            for (uint32_t i = n; i; --i) if (audible((const uint8_t *)buffer + (i - 1) * stride, f)) {
                end = at + i;
                break;
            }
            at += n;
        }
        if (start == first) break;
        limit = start;
        if (window <= UINT32_MAX / 2) window *= 2;
    }
    if (!end) return false;
    uint32_t minimum = (f.rate * MIN_MS + 999) / 1000, keep = (f.rate * KEEP_MS + 999) / 1000;
    if (first >= minimum) span->first = first - keep;
    if (frames - end >= minimum) span->end = end + keep;
    return true;
}

typedef struct Memory { const uint8_t *data; size_t stride; } Memory;
static bool read_memory(void *user, uint32_t at, uint32_t n, void *out)
{
    Memory *m = user;
    memcpy(out, m->data + at * m->stride, n * m->stride);
    return true;
}

RRMusicSpan rr95_music_silence_pcm(RRSoundFormat format, uint32_t frames, const uint8_t *pcm)
{
    Memory m = {pcm, format.channels * (format.bits / 8u)};
    RRMusicSpan span;
    rr95_music_silence_measure(format, frames, read_memory, &m, &span);
    return span;
}

static bool read_mp3(void *stream, uint32_t at, uint32_t n, void *pcm)
{
    return rr_mp3_stream_seek(stream, at) && rr_mp3_stream_read(stream, pcm, n) == n && !rr_mp3_stream_failed(stream);
}

static bool cached(RRMP3Stream *stream)
{
    if (!enabled) return true;
    uint64_t id = rr_mp3_stream_content_id(stream);
    uint32_t frames = rr_mp3_stream_frames(stream);
    RRMusicSpan span = {0};
    AcquireSRWLockShared(&cache_lock);
    for (unsigned i = 0; i < sizeof cache / sizeof *cache; ++i) if (cache[i].id == id && cache[i].frames == frames) {
        span = cache[i].span;
        break;
    }
    ReleaseSRWLockShared(&cache_lock);
    return span.end && rr_mp3_stream_slice(stream, span.first, span.end);
}

bool rr95_music_silence_prepare(RRMP3Stream *stream)
{
    if (cached(stream)) return true;
    uint64_t id = rr_mp3_stream_content_id(stream);
    uint32_t frames = rr_mp3_stream_frames(stream);
    RRSoundFormat format = rr_mp3_stream_format(stream);
    RRMusicSpan span;
    if ((frames > format.rate * 8 && !rr_mp3_stream_index(stream)) ||
        !rr95_music_silence_measure(format, frames, read_mp3, stream, &span))
        return rr_mp3_stream_slice(stream, 0, frames);
    if (!rr_mp3_stream_slice(stream, span.first, span.end)) return false;
    AcquireSRWLockExclusive(&cache_lock);
    unsigned slot = next_slot++ % (sizeof cache / sizeof *cache);
    cache[slot].id = id;
    cache[slot].frames = frames;
    cache[slot].span = span;
    ReleaseSRWLockExclusive(&cache_lock);
    return true;
}
