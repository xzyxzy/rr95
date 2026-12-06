#include "mp3.h"
#include "rrm.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "../../third_party/dr_mp3/dr_mp3.h"

enum { MAX_PCM_BYTES = 128 * 1024 * 1024, WAVE_HEADER_BYTES = 44 };

static bool format_valid(const drmp3 *decoder)
{
    return (decoder->channels == 1 || decoder->channels == 2) &&
           decoder->sampleRate >= 8000 && decoder->sampleRate <= 96000;
}

bool rr_mp3_probe(const uint8_t *data, size_t bytes, RRSoundFormat *format)
{
    if (!data || !bytes || bytes > RR_RRM_MAX_BYTES) return false;
    drmp3 *decoder = calloc(1, sizeof *decoder);
    if (!decoder) return false;
    bool opened = drmp3_init_memory(decoder, data, bytes, NULL);
    int16_t samples[2];
    bool valid = opened && format_valid(decoder) && drmp3_read_pcm_frames_s16(decoder, 1, samples) == 1;
    if (valid && format) *format = (RRSoundFormat){decoder->sampleRate, (uint16_t)decoder->channels, 16};
    if (opened) drmp3_uninit(decoder);
    free(decoder);
    return valid;
}

static void write_le(uint8_t *p, uint32_t value, unsigned bytes)
{
    for (unsigned i = 0; i < bytes; ++i) p[i] = (uint8_t)(value >> (i * 8));
}

bool rr_mp3_wave(const uint8_t *data, size_t bytes, uint8_t **wave, uint32_t *wave_bytes,
                  char *error, size_t error_size)
{
    if (!wave || !wave_bytes) return false;
    *wave = NULL;
    *wave_bytes = 0;
    const char *problem = "invalid or unsupported MP3";
    drmp3 *decoder = NULL;
    uint8_t *output = NULL;
    bool opened = false, success = false;
    if (!data || !bytes || bytes > RR_RRM_MAX_BYTES) goto done;
    decoder = calloc(1, sizeof *decoder);
    if (!decoder) { problem = "out of memory"; goto done; }
    opened = drmp3_init_memory(decoder, data, bytes, NULL);
    if (!opened || !format_valid(decoder)) goto done;
    uint32_t rate = decoder->sampleRate, channels = decoder->channels, block = channels * 2;
    uint64_t frames = drmp3_get_pcm_frame_count(decoder);
    if (!frames || frames > MAX_PCM_BYTES / block) { problem = "MP3 decoded size exceeds 128 MiB or is empty"; goto done; }
    uint32_t pcm_bytes = (uint32_t)frames * block;
    output = malloc(WAVE_HEADER_BYTES + pcm_bytes);
    if (!output) { problem = "out of memory"; goto done; }
    if (!drmp3_seek_to_pcm_frame(decoder, 0) ||
        drmp3_read_pcm_frames_s16(decoder, frames, (int16_t *)(output + WAVE_HEADER_BYTES)) != frames ||
        decoder->channels != channels || decoder->sampleRate != rate) goto done;
    memcpy(output, "RIFF", 4);
    write_le(output + 4, 36 + pcm_bytes, 4);
    memcpy(output + 8, "WAVEfmt ", 8);
    write_le(output + 16, 16, 4);
    write_le(output + 20, 1, 2);
    write_le(output + 22, channels, 2);
    write_le(output + 24, rate, 4);
    write_le(output + 28, rate * block, 4);
    write_le(output + 32, block, 2);
    write_le(output + 34, 16, 2);
    memcpy(output + 36, "data", 4);
    write_le(output + 40, pcm_bytes, 4);
    *wave = output;
    *wave_bytes = WAVE_HEADER_BYTES + pcm_bytes;
    output = NULL;
    success = true;
done:
    if (opened) drmp3_uninit(decoder);
    free(decoder);
    free(output);
    if (!success && error && error_size) snprintf(error, error_size, "%s", problem);
    return success;
}

struct RRMP3Stream {
    drmp3 decoder;
    RRRRMStream *input;
    RRSoundFormat format;
    uint32_t frames, first_frame, pcm_position, wave_position;
    drmp3_seek_point seek_points[64];
    uint8_t header[WAVE_HEADER_BYTES];
    int16_t cache[2048];
    size_t cache_at, cache_bytes, allocated, peak, budget;
    unsigned skip;
    bool opened, failed, allocation_failed, seek_pending, probing;
};

typedef union MP3Allocation {
    max_align_t alignment;
    size_t bytes;
} MP3Allocation;

static void *stream_malloc(size_t bytes, void *user)
{
    RRMP3Stream *stream = user;
    if (bytes > RR_MP3_STREAM_MEMORY_LIMIT - sizeof *stream - stream->allocated) {
        stream->allocation_failed = true;
        return NULL;
    }
    MP3Allocation *allocation = malloc(sizeof *allocation + bytes);
    if (!allocation) { stream->allocation_failed = true; return NULL; }
    allocation->bytes = bytes;
    stream->allocated += bytes;
    if (stream->allocated > stream->peak) stream->peak = stream->allocated;
    return allocation + 1;
}

static void stream_free(void *data, void *user)
{
    if (data) {
        MP3Allocation *allocation = (MP3Allocation *)data - 1;
        ((RRMP3Stream *)user)->allocated -= allocation->bytes;
        free(allocation);
    }
}

static void *stream_realloc(void *data, size_t bytes, void *user)
{
    if (!data) return stream_malloc(bytes, user);
    MP3Allocation *allocation = (MP3Allocation *)data - 1;
    RRMP3Stream *stream = user;
    size_t old = allocation->bytes;
    if (bytes > RR_MP3_STREAM_MEMORY_LIMIT - sizeof *stream - (stream->allocated - old)) {
        stream->allocation_failed = true;
        return NULL;
    }
    MP3Allocation *next = realloc(allocation, sizeof *next + bytes);
    if (!next) { stream->allocation_failed = true; return NULL; }
    next->bytes = bytes;
    stream->allocated = stream->allocated - old + bytes;
    if (stream->allocated > stream->peak) stream->peak = stream->allocated;
    return next + 1;
}

static size_t stream_read(void *user, void *out, size_t bytes)
{
    RRMP3Stream *stream = user;
    if (stream->probing && bytes > stream->budget) bytes = stream->budget;
    size_t read = rr_rrm_stream_read(stream->input, out, bytes);
    if (stream->probing) stream->budget -= read;
    return read;
}

static drmp3_bool32 stream_seek(void *user, int offset, drmp3_seek_origin origin)
{
    int base = origin == DRMP3_SEEK_SET ? SEEK_SET : origin == DRMP3_SEEK_CUR ? SEEK_CUR : SEEK_END;
    return rr_rrm_stream_seek(((RRMP3Stream *)user)->input, offset, base);
}

static drmp3_bool32 stream_tell(void *user, drmp3_int64 *position)
{
    *position = rr_rrm_stream_tell(((RRMP3Stream *)user)->input);
    return DRMP3_TRUE;
}

static RRMP3Stream* stream_init(const char* path, bool probe, bool plain, char* error, size_t error_size)
{
    RRMP3Stream *stream = calloc(1, sizeof *stream);
    const char *problem = "out of memory";
    if (!stream) goto failed;
    stream->probing = probe;
    stream->budget = RR_MP3_PROBE_BYTES;
    stream->input = plain ? rr_rrm_stream_open_plain(path, error, error_size) : rr_rrm_stream_open(path, error, error_size);
    if (!stream->input) { rr_mp3_stream_close(stream); return NULL; }
    if (!probe && !plain && !rr_rrm_stream_validate(stream->input, error, error_size)) {
        rr_mp3_stream_close(stream);
        return NULL;
    }
    drmp3_allocation_callbacks allocations = {stream, stream_malloc, stream_realloc, stream_free};
    stream->opened = drmp3_init(&stream->decoder, stream_read, stream_seek, stream_tell, NULL, stream, &allocations);
    problem = stream->allocation_failed ? "out of memory" : rr_rrm_stream_failed(stream->input) ?
        "plain/rrm: input marked failed during decode" : "invalid or unsupported MP3";
    if (!stream->opened || !format_valid(&stream->decoder) || rr_rrm_stream_failed(stream->input)) goto failed;
    stream->format = (RRSoundFormat){stream->decoder.sampleRate, (uint16_t)stream->decoder.channels, 16};
    return stream;
failed:
    if (error && error_size) snprintf(error, error_size, "%s", problem);
    rr_mp3_stream_close(stream);
    return NULL;
}

static bool probe_file(const char* path, bool plain, RRSoundFormat* format, uint64_t* bytes_read, char* error, size_t error_size)
{
    if (bytes_read) *bytes_read = 0;
    RRMP3Stream* stream = stream_init(path, true, plain, error, error_size);
    if (!stream) return false;
    int16_t samples[2];
    bool valid = drmp3_read_pcm_frames_s16(&stream->decoder, 1, samples) == 1 &&
                 !rr_rrm_stream_failed(stream->input) && format_valid(&stream->decoder) &&
                 stream->decoder.channels == stream->format.channels && stream->decoder.sampleRate == stream->format.rate;
    if (valid && format) *format = stream->format;
    if (bytes_read) *bytes_read = rr_rrm_stream_bytes_read(stream->input);
    if (!valid && error && error_size) snprintf(error, error_size, "%s",
        rr_rrm_stream_failed(stream->input) ? "cannot read track" : "invalid or unsupported MP3");
    rr_mp3_stream_close(stream);
    return valid;
}

bool rr_mp3_probe_file(const char* path, RRSoundFormat* format, uint64_t* bytes_read,
    char* error, size_t error_size)
{
    return probe_file(path, false, format, bytes_read, error, error_size);
}

bool rr_mp3_probe_file_plain(const char* path, RRSoundFormat* format, uint64_t* bytes_read,
    char* error, size_t error_size)
{
    return probe_file(path, true, format, bytes_read, error, error_size);
}

static RRMP3Stream* stream_open(const char* path, bool plain, uint64_t known_frames, char* error, size_t error_size)
{
    RRMP3Stream* stream = stream_init(path, false, plain, error, error_size);
    if (!stream) return NULL;
    uint64_t frames = known_frames ? known_frames : drmp3_get_pcm_frame_count(&stream->decoder);
    uint32_t block = stream->format.channels * 2u;
    if (!frames || frames > (INT_MAX - WAVE_HEADER_BYTES) / block || rr_rrm_stream_failed(stream->input) ||
        !drmp3_seek_to_pcm_frame(&stream->decoder, 0)) {
        if (error && error_size) snprintf(error, error_size, "MP3 is empty, unreadable or exceeds the WinMM length limit");
        rr_mp3_stream_close(stream);
        return NULL;
    }
    stream->frames = (uint32_t)frames;
    uint32_t pcm_bytes = stream->frames * block;
    memcpy(stream->header, "RIFF", 4);
    write_le(stream->header + 4, 36 + pcm_bytes, 4);
    memcpy(stream->header + 8, "WAVEfmt ", 8);
    write_le(stream->header + 16, 16, 4);
    write_le(stream->header + 20, 1, 2);
    write_le(stream->header + 22, stream->format.channels, 2);
    write_le(stream->header + 24, stream->format.rate, 4);
    write_le(stream->header + 28, stream->format.rate * block, 4);
    write_le(stream->header + 32, block, 2);
    write_le(stream->header + 34, 16, 2);
    memcpy(stream->header + 36, "data", 4);
    write_le(stream->header + 40, pcm_bytes, 4);
    return stream;
}

RRMP3Stream* rr_mp3_stream_open(const char* path, char* error, size_t error_size)
{
    return stream_open(path, false, 0, error, error_size);
}

RRMP3Stream* rr_mp3_stream_open_plain(const char* path, uint64_t known_frames, char* error, size_t error_size)
{
    return stream_open(path, true, known_frames, error, error_size);
}

void rr_mp3_stream_close(RRMP3Stream *stream)
{
    if (!stream) return;
    if (stream->opened) drmp3_uninit(&stream->decoder);
    rr_rrm_stream_close(stream->input);
    free(stream);
}

RRSoundFormat rr_mp3_stream_format(const RRMP3Stream *stream) { return stream ? stream->format : (RRSoundFormat){0}; }
uint32_t rr_mp3_stream_frames(const RRMP3Stream *stream) { return stream ? stream->frames : 0; }
bool rr_mp3_stream_failed(const RRMP3Stream *stream) { return !stream || stream->failed || rr_rrm_stream_failed(stream->input); }
uint64_t rr_mp3_stream_bytes_read(const RRMP3Stream *stream) { return stream ? rr_rrm_stream_bytes_read(stream->input) : 0; }
size_t rr_mp3_stream_memory(const RRMP3Stream *stream) { return stream ? sizeof *stream + stream->peak : 0; }
uint32_t rr_mp3_stream_wave_bytes(const RRMP3Stream *stream) { return stream ? WAVE_HEADER_BYTES + stream->frames * stream->format.channels * 2u : 0; }

uint64_t rr_mp3_stream_content_id(const RRMP3Stream *stream) { return stream ? rr_rrm_stream_content_id(stream->input) : 0; }

bool rr_mp3_stream_index(RRMP3Stream *stream)
{
    if (rr_mp3_stream_failed(stream)) return false;
    drmp3_uint32 count = sizeof stream->seek_points / sizeof *stream->seek_points;
    if (!drmp3_calculate_seek_points(&stream->decoder, &count, stream->seek_points)) {
        if (!drmp3_seek_to_pcm_frame(&stream->decoder, stream->first_frame + stream->pcm_position)) stream->failed = true;
        return false;
    }
    return drmp3_bind_seek_table(&stream->decoder, count, stream->seek_points);
}

bool rr_mp3_stream_seek(RRMP3Stream *stream, uint32_t frame)
{
    if (rr_mp3_stream_failed(stream) || frame > stream->frames) return false;
    if (frame != stream->pcm_position && !drmp3_seek_to_pcm_frame(&stream->decoder, stream->first_frame + frame)) return false;
    stream->pcm_position = frame;
    return true;
}

bool rr_mp3_stream_slice(RRMP3Stream *stream, uint32_t first, uint32_t end)
{
    if (!stream || first >= end || end > stream->frames || !rr_mp3_stream_seek(stream, first)) return false;
    stream->first_frame += first;
    stream->frames = end - first;
    stream->pcm_position = stream->wave_position = 0;
    stream->cache_at = stream->cache_bytes = stream->skip = 0;
    stream->seek_pending = false;
    uint32_t bytes = stream->frames * stream->format.channels * 2u;
    write_le(stream->header + 4, 36 + bytes, 4);
    write_le(stream->header + 40, bytes, 4);
    return true;
}

uint32_t rr_mp3_stream_read(RRMP3Stream *stream, int16_t *out, uint32_t frames)
{
    if (rr_mp3_stream_failed(stream) || !out) return 0;
    if (frames > stream->frames - stream->pcm_position) frames = stream->frames - stream->pcm_position;
    uint32_t read = (uint32_t)drmp3_read_pcm_frames_s16(&stream->decoder, frames, out);
    stream->pcm_position += read;
    if (read != frames || stream->decoder.channels != stream->format.channels || stream->decoder.sampleRate != stream->format.rate)
        stream->failed = true;
    return read;
}

bool rr_mp3_stream_wave_seek(RRMP3Stream *stream, uint32_t position)
{
    if (!stream || position > rr_mp3_stream_wave_bytes(stream)) return false;
    if (position == stream->wave_position) return !rr_mp3_stream_failed(stream);
    stream->cache_at = stream->cache_bytes = 0;
    stream->wave_position = position;
    stream->seek_pending = true;
    return !rr_mp3_stream_failed(stream);
}

size_t rr_mp3_stream_wave_read(RRMP3Stream *stream, void *out, size_t bytes)
{
    if (rr_mp3_stream_failed(stream) || !out) return 0;
    uint32_t remaining = rr_mp3_stream_wave_bytes(stream) - stream->wave_position;
    if (bytes > remaining) bytes = remaining;
    uint8_t *data = out;
    size_t done = 0;
    if (stream->wave_position < WAVE_HEADER_BYTES) {
        size_t take = WAVE_HEADER_BYTES - stream->wave_position;
        if (take > bytes) take = bytes;
        memcpy(data, stream->header + stream->wave_position, take);
        stream->wave_position += (uint32_t)take;
        done += take;
    }
    while (done < bytes) {
        if (stream->seek_pending) {
            uint32_t pcm_byte = stream->wave_position - WAVE_HEADER_BYTES;
            uint32_t block = stream->format.channels * 2u;
            if (!rr_mp3_stream_seek(stream, pcm_byte / block)) { stream->failed = true; break; }
            stream->skip = pcm_byte % block;
            stream->seek_pending = false;
        }
        if (stream->cache_at == stream->cache_bytes) {
            uint32_t read = rr_mp3_stream_read(stream, stream->cache, (uint32_t)(sizeof stream->cache / (stream->format.channels * 2u)));
            if (!read || rr_mp3_stream_failed(stream)) break;
            stream->cache_bytes = read * stream->format.channels * 2u;
            stream->cache_at = stream->skip;
            stream->skip = 0;
        }
        size_t take = stream->cache_bytes - stream->cache_at;
        if (take > bytes - done) take = bytes - done;
        memcpy(data + done, (uint8_t *)stream->cache + stream->cache_at, take);
        stream->cache_at += take;
        stream->wave_position += (uint32_t)take;
        done += take;
    }
    return done;
}
